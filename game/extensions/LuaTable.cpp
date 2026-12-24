#include "game/extensions/Common.h"
#include "engine/ui/script/FrameScript.h"
#include "game/ecs/Ecs.h"
#include "third-party/lua-5.1/src/ldebug.h"
#include "third-party/lua-5.1/src/ldo.h"
#include "third-party/lua-5.1/src/lstate.h"
#include <atomic>
#include <windows.h>

// The table "lua": the Lua of the client as it is, a protected call that may carry a function of the DLL, and the
// taint.
//
// A script error is a long jump. It runs no destructor on its way, so the functions here that may be jumped over (the
// dispatchers and all that calls into the DLL under a protected call) keep no object with a destructor.

namespace ExtensionTables {
    static DWORD s_mainThread;
    static std::atomic<bool> s_serving;

    bool OnMainThread() {
        return GetCurrentThreadId() == s_mainThread && s_serving.load(std::memory_order_relaxed);
    }

    bool Serving() {
        return s_serving.load();
    }

    void StopServing() {
        s_serving.store(false);
    }

    int RaiseAtScript(lua_State* L, const char* message) {
        lua_Debug frame;

        // The functions of C in between (dispatcher, protected call) have no line: the script is the first that has.
        for (int level = 1; lua_getstack(L, level, &frame); level++) {
            lua_getinfo(L, "Sl", &frame);

            if (frame.currentline > 0) {
                lua_pushfstring(L, "%s:%d: %s", frame.short_src, frame.currentline, message);
                return lua_error(L);
            }
        }

        lua_pushstring(L, message);
        return lua_error(L);
    }

    // ---- The taint set aside

    // How many uses of Aside are open.
    static int s_asideDepth;
    // The coroutine a function of the DLL was called on, when it is not the script context itself.
    static lua_State* s_coroutine;

    static void StopCollector(lua_State* L) {
        G(L)->GCthreshold = MAX_LUMEM;
    }

    Aside AsideBegin(lua_State* L) {
        Aside aside = { TaintNow(), L ? static_cast<uintptr_t>(G(L)->GCthreshold) : 0, L, s_asideDepth };
        TaintSet({ nullptr, 0, 0 });
        s_asideDepth++;

        if (L) {
            StopCollector(L);
        }

        return aside;
    }

    void AsideEnd(const Aside& aside) {
        s_asideDepth = aside.depth;
        TaintSet(aside.taint);

        // A context destroyed in between took its collector with it.
        if (aside.L && aside.L == FrameScript_GetContext()) {
            G(aside.L)->GCthreshold = static_cast<lu_mem>(aside.threshold);
        }
    }

    bool AsideActive() {
        return s_asideDepth > 0;
    }

    void AsideKeep() {
        if (s_asideDepth > 0) {
            if (lua_State* L = FrameScript_GetContext()) {
                StopCollector(L);
            }
        }
    }

    // What things were at a call, to put them back when a script error crosses it.
    static Aside AsideNow(lua_State* L) {
        return { TaintNow(), L ? static_cast<uintptr_t>(G(L)->GCthreshold) : 0, L, s_asideDepth };
    }

    struct Caught {
        lua_State* other;
        Pfunc fn;
        void* user;
        int status;
    };

    static void CatchOther(lua_State*, void* user) {
        Caught* caught = static_cast<Caught*>(user);
        caught->status = luaD_rawrunprotected(caught->other, caught->fn, caught->user);
    }

    // Runs fn with the script errors raised on `L` or on `other` caught here. Answers the status, zero without an
    // error, and the state the error was raised on. It makes no frame of Lua: the stack is the one of the caller.
    static int Catch(lua_State* L, lua_State* other, Pfunc fn, void* user, lua_State** raised) {
        *raised = L;

        if (!other || other == L) {
            return luaD_rawrunprotected(L, fn, user);
        }

        Caught caught = { other, fn, user, 0 };
        lua_longjmp* handler = other->errorJmp;
        int status = luaD_rawrunprotected(L, CatchOther, &caught);

        if (status) {
            // The jump passed over the handler of the other state.
            other->errorJmp = handler;
            return status;
        }

        *raised = other;
        return caught.status;
    }

    struct AsideCall {
        void (*fn)(void* user);
        void* user;
    };

    static void AsideBody(lua_State*, void* user) {
        AsideCall* call = static_cast<AsideCall*>(user);
        call->fn(call->user);
    }

    void RunAside(void (*fn)(void* user), void* user) {
        lua_State* L = FrameScript_GetContext();
        Aside aside = AsideBegin(L);

        if (!L) {
            fn(user);
            AsideEnd(aside);
            return;
        }

        // The error handler of a script is called where an error is raised, before the jump. While the taint is set
        // aside none is in place: the one of the script is called below, once all is as found.
        lua_State* coroutine = s_coroutine && s_coroutine != L ? s_coroutine : nullptr;
        ptrdiff_t handler = L->errfunc;
        ptrdiff_t coroutineHandler = coroutine ? coroutine->errfunc : 0;
        L->errfunc = 0;

        if (coroutine) {
            coroutine->errfunc = 0;
        }

        AsideCall call = { fn, user };
        lua_State* raised = nullptr;
        int status = Catch(L, coroutine, AsideBody, &call, &raised);
        L->errfunc = handler;

        if (coroutine) {
            coroutine->errfunc = coroutineHandler;
        }

        AsideEnd(aside);

        if (status == LUA_ERRRUN) {
            // Calls the handler of the script, when there is one, with the error value on top; then jumps.
            luaG_errormsg(raised);
        } else if (status) {
            luaD_throw(raised, status);
        }
    }

    struct HostCall {
        lua_State* L;
        ext_lua_fn fn;
        void* user;
        int results;
    };

    static void HostBody(lua_State*, void* user) {
        HostCall* call = static_cast<HostCall*>(user);
        call->results = call->fn(call->L, call->user);
    }

    int CallHost(lua_State* L, ext_lua_fn fn, void* user) {
        lua_State* context = FrameScript_GetContext();

        if (L == context) {
            return fn(L, user);
        }

        // On a coroutine the DLL holds two states it can raise an error on: this one and the context.
        Aside found = AsideNow(context);
        lua_State* outer = s_coroutine;
        HostCall call = { L, fn, user, 0 };
        lua_State* raised = nullptr;
        s_coroutine = L;
        int status = Catch(L, context, HostBody, &call, &raised);
        s_coroutine = outer;

        if (status) {
            AsideEnd(found);
            luaD_throw(raised, status);
        }

        return call.results;
    }

    static lua_State* State(void* state) {
        return OnMainThread() ? static_cast<lua_State*>(state) : nullptr;
    }

    // ---- lua.h

    static void* ApiState() {
        return OnMainThread() ? FrameScript_GetContext() : nullptr;
    }

    static int ApiTop(void* state) {
        lua_State* L = State(state);
        return L ? lua_gettop(L) : 0;
    }

    static void ApiSetTop(void* state, int index) {
        if (lua_State* L = State(state)) {
            lua_settop(L, index);
        }
    }

    static int ApiCheckStack(void* state, int extra) {
        lua_State* L = State(state);
        return L ? lua_checkstack(L, extra) : 0;
    }

    static int ApiType(void* state, int index) {
        lua_State* L = State(state);
        return L ? lua_type(L, index) : LUA_TNONE;
    }

    static int ApiToBoolean(void* state, int index) {
        lua_State* L = State(state);
        return L ? lua_toboolean(L, index) : 0;
    }

    static double ApiToNumber(void* state, int index) {
        lua_State* L = State(state);
        return L ? lua_tonumber(L, index) : 0.0;
    }

    static const char* ApiToLString(void* state, int index, size_t* length) {
        lua_State* L = State(state);

        if (!L) {
            if (length) {
                *length = 0;
            }

            return nullptr;
        }

        return lua_tolstring(L, index, length);
    }

    static int ApiNext(void* state, int index) {
        lua_State* L = State(state);
        return L ? lua_next(L, index) : 0;
    }

    static void ApiRawGetI(void* state, int index, int n) {
        if (lua_State* L = State(state)) {
            lua_rawgeti(L, index, n);
        }
    }

    static void ApiRawSet(void* state, int index) {
        if (lua_State* L = State(state)) {
            lua_rawset(L, index);
        }
    }

    static void ApiSetField(void* state, int index, const char* key) {
        if (lua_State* L = State(state)) {
            if (!AsideActive()) {
                lua_setfield(L, index, key);
                return;
            }

            // The table may have a metatable of an addon: its function runs with its own taint, as when any code
            // of the client writes into such a table, and what it tainted does not stay.
            const char* tainted = lua_tainted;
            lua_taintexpected++;
            lua_setfield(L, index, key);
            lua_taintexpected--;
            lua_tainted = tainted;
            AsideKeep();
        }
    }

    static void ApiPushNil(void* state) {
        if (lua_State* L = State(state)) {
            lua_pushnil(L);
        }
    }

    static void ApiPushBoolean(void* state, int value) {
        if (lua_State* L = State(state)) {
            lua_pushboolean(L, value);
        }
    }

    static void ApiPushNumber(void* state, double value) {
        if (lua_State* L = State(state)) {
            lua_pushnumber(L, value);
        }
    }

    static void ApiPushLString(void* state, const char* bytes, size_t length) {
        if (lua_State* L = State(state)) {
            lua_pushlstring(L, bytes ? bytes : "", bytes ? length : 0);
        }
    }

    static void ApiCreateTable(void* state, int array, int records) {
        if (lua_State* L = State(state)) {
            lua_createtable(L, array, records);
        }
    }

    // ---- Errors and the protected call

    static void ApiError(void* state, const char* message) {
        if (lua_State* L = State(state)) {
            RaiseAtScript(L, message ? message : "error");
        }
    }

    // What the protected call hands to its function of C, by address: it lives in the frame of ApiProtect.
    struct Protected {
        ext_lua_fn fn;
        void* user;
    };

    // The function Lua calls: one of the client, so that the check of function pointers of the client lets it through.
    static int ProtectedCall(lua_State* L) {
        Protected* call = static_cast<Protected*>(lua_touserdata(L, -1));
        lua_settop(L, -2);

        int results = CallHost(L, call->fn, call->user);

        if (results < 0) {
            if (lua_gettop(L) == 0) {
                lua_pushstring(L, "error without a value");
            }

            return lua_error(L);
        }

        if (results > lua_gettop(L)) {
            return RaiseAtScript(L, "a function of the extension host answered more results than its stack holds");
        }

        return results;
    }

    static int s_protectedCallKey;

    // The closure of ProtectedCall of this context, made once: a protected call allocates nothing.
    static void PushProtectedCall(lua_State* L) {
        lua_pushlightuserdata(L, &s_protectedCallKey);
        lua_rawget(L, LUA_REGISTRYINDEX);

        if (lua_type(L, -1) == LUA_TFUNCTION) {
            return;
        }

        lua_settop(L, -2);
        Aside aside = AsideBegin(L == FrameScript_GetContext() ? L : nullptr);
        lua_pushlightuserdata(L, &s_protectedCallKey);
        lua_pushcclosure(L, ProtectedCall, 0);
        lua_rawset(L, LUA_REGISTRYINDEX);
        AsideEnd(aside);
        lua_pushlightuserdata(L, &s_protectedCallKey);
        lua_rawget(L, LUA_REGISTRYINDEX);
    }

    static int ApiProtect(void* state, int args, ext_lua_fn fn, void* user) {
        lua_State* L = State(state);

        if (!L) {
            return -1;
        }

        if (!lua_checkstack(L, 3)) {
            return -1;
        }

        if (!fn || args < 0 || args > lua_gettop(L)) {
            lua_pushstring(L, !fn ? "protect: no function" : "protect: the stack does not hold that many arguments");
            return -1;
        }

        Taint found = TaintNow();
        int base = lua_gettop(L) - args;
        Protected call = { fn, user };

        PushProtectedCall(L);
        lua_insert(L, base + 1);
        lua_pushlightuserdata(L, &call);

        int status = lua_pcall(L, args + 1, LUA_MULTRET, 0);

        TaintSet(found);
        AsideKeep();
        return status ? -1 : lua_gettop(L) - base;
    }

    static int ApiIsSecure(void* state) {
        return State(state) && !lua_tainted;
    }

    static void ApiAsOwn(void (*fn)(void* user), void* user) {
        if (!fn || !OnMainThread()) {
            return;
        }

        RunAside(fn, user);
    }

    const ext_lua_api g_lua = {
        sizeof(ext_lua_api),
        EXT_LUA_VERSION,
        ApiState,
        ApiTop,
        ApiSetTop,
        ApiCheckStack,
        ApiType,
        ApiToBoolean,
        ApiToNumber,
        ApiToLString,
        ApiNext,
        ApiRawGetI,
        ApiRawSet,
        ApiSetField,
        ApiPushNil,
        ApiPushBoolean,
        ApiPushNumber,
        ApiPushLString,
        ApiCreateTable,
        ApiError,
        ApiProtect,
        ApiIsSecure,
        ApiAsOwn,
    };

    void Publish() {
        s_mainThread = GetCurrentThreadId();
        s_serving.store(true);
        InterfacePublish();
        Ecs::ExtensionHostPublish("lua", EXT_LUA_VERSION, &g_lua, StopServing);
        Ecs::ExtensionHostPublish("interface", EXT_INTERFACE_VERSION, &g_interface, InterfaceForget);
        Ecs::ExtensionHostPublish("net", EXT_NET_VERSION, &g_net, NetForget);
        Ecs::ExtensionHostPublish("files", EXT_FILES_VERSION, &g_files, FilesForget);
        Ecs::ExtensionHostPublish("progress", EXT_PROGRESS_VERSION, &g_progress, ProgressForget);
        Ecs::ExtensionHostPublish("shaders", EXT_SHADERS_VERSION, &g_shaders, ShadersForget);
    }
}
