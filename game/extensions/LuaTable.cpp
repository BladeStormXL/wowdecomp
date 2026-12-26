#include "game/extensions/Common.h"
#include "engine/ui/script/FrameScript.h"
#include "game/ecs/Ecs.h"
#include "third-party/lua-5.1/src/ldebug.h"
#include "third-party/lua-5.1/src/ldo.h"
#include "third-party/lua-5.1/src/lfunc.h"
#include "third-party/lua-5.1/src/lgc.h"
#include "third-party/lua-5.1/src/lstate.h"
#include "third-party/lua-5.1/src/lstring.h"
#include "third-party/lua-5.1/src/ltable.h"
#include "third-party/lua-5.1/src/lvm.h"
#include <algorithm>
#include <atomic>
#include <vector>
#include <windows.h>

// The table "lua": the Lua of the client as it is, a protected call that may carry a function of the DLL, the taint,
// and the functions of scripts the DLL keeps to call them later.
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

    // The taint an error leaves on code found at `found`, whose own is still in place: a clean one that can be tainted
    // keeps what rose, any other is as found.
    static Taint TaintRisen(Taint found) {
        if (!found.tainted && found.expected) {
            found.tainted = lua_tainted;
        }

        return found;
    }

    // How many uses of Aside are open.
    static int s_asideDepth;
    // How many contexts have closed: the address of a context does not tell it from the one before.
    static uint32_t s_contextsClosed;
    // The coroutine a function of the DLL was called on, when it is not the script context itself.
    static lua_State* s_coroutine;

    XmlCall* g_xmlCall;

    static void StopCollector(lua_State* L) {
        G(L)->GCthreshold = MAX_LUMEM;
    }

    Aside AsideBegin(lua_State* L) {
        Aside aside = { TaintNow(), L ? static_cast<uintptr_t>(G(L)->GCthreshold) : 0, L, s_asideDepth, g_xmlCall };
        TaintSet({ nullptr, 0, 0 });
        s_asideDepth++;

        if (L) {
            StopCollector(L);
        }

        return aside;
    }

    void AsideEnd(const Aside& aside) {
        s_asideDepth = aside.depth;
        g_xmlCall = aside.xmlCall;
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
        return { TaintNow(), L ? static_cast<uintptr_t>(G(L)->GCthreshold) : 0, L, s_asideDepth, g_xmlCall };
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

    // A state that runs, as it was where a call begins that may leave it by an error.
    struct StateFound {
        lua_State* L;
        lua_longjmp* handler;
        ptrdiff_t errfunc;
        ptrdiff_t frame;
        ptrdiff_t top;
        int values;
        unsigned short calls;
        lu_byte hooks;

        explicit StateFound(lua_State* L) : L(L), handler(L->errorJmp), errfunc(L->errfunc), frame(saveci(L, L->ci)), top(savestack(L, L->top)), values(lua_gettop(L)), calls(L->nCcalls), hooks(L->allowhook) {
            L->errfunc = 0;
        }

        // What the protected call of Lua puts back on its own state, here also on one the jump went past.
        void PutBack(bool jumped) const {
            lua_State* L = this->L;

            if (jumped) {
                CallInfo* found = restoreci(L, this->frame);

                for (CallInfo* ci = L->ci - 1; G(L)->profile && ci > found; ci--) {
                    if (isLua(ci)) {
                        clvalue(ci->func)->l.profile->depth--;
                    }
                }

                luaF_close(L, restorestack(L, this->top));
                L->errorJmp = this->handler;
                L->ci = found;
                L->base = found->base;
                L->savedpc = found->savedpc;
                L->top = restorestack(L, this->top);
                L->nCcalls = this->calls;
                L->allowhook = this->hooks;

                if (L->size_ci > LUAI_MAXCALLS && L->ci - L->base_ci + 1 < LUAI_MAXCALLS) {
                    luaD_reallocCI(L, LUAI_MAXCALLS);
                }
            }

            L->errfunc = this->errfunc;
            lua_settop(L, this->values);
        }
    };

    // Those of the calls of CatchEverywhere that run, one call after the other: kept, so that a call allocates nothing.
    static std::vector<StateFound> s_states;

    struct EveryState {
        size_t next;
        void (*fn)(void* user);
        void* user;
        lua_State* raised;
        int status;
    };

    static void CatchNext(lua_State*, void* user) {
        EveryState* every = static_cast<EveryState*>(user);

        if (every->next == s_states.size()) {
            every->fn(every->user);
            return;
        }

        lua_State* L = s_states[every->next++].L;

        if (int status = luaD_rawrunprotected(L, CatchNext, every)) {
            every->raised = L;
            every->status = status;
        }
    }

    bool CatchEverywhere(void (*fn)(void* user), void* user, std::string& text) {
        size_t first = s_states.size();
        EveryState every = { first, fn, user, nullptr, 0 };
        lua_State* coroutine = s_coroutine;

        // Any of them may raise in there: the DLL can hold every state a function of it was called on.
        for (const lua_Protected* call = luaD_protected; call; call = call->outer) {
            if (std::none_of(s_states.begin() + first, s_states.end(), [call](const StateFound& found) { return found.L == call->L; })) {
                s_states.emplace_back(call->L);
            }
        }

        size_t end = s_states.size();
        CatchNext(nullptr, &every);

        if (every.status == LUA_ERRMEM) {
            text = "not enough memory";
        } else if (every.status) {
            const TValue* value = every.raised->top - 1;
            text = ttisstring(value) ? svalue(value) : "an error without a text";
        }

        for (size_t index = first; index < end; index++) {
            s_states[index].PutBack(every.status != 0);
        }

        // Also those of a call inside this one that the jump went past.
        s_states.erase(s_states.begin() + first, s_states.end());
        s_coroutine = coroutine;
        return !every.status;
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
            found.taint = TaintRisen(found.taint);
            AsideEnd(found);
            luaD_throw(raised, status);
        }

        return call.results;
    }

    static lua_State* State(void* state) {
        return OnMainThread() ? static_cast<lua_State*>(state) : nullptr;
    }

    lua_State* OfContext(void* state) {
        lua_State* L = State(state);
        lua_State* context = FrameScript_GetContext();
        return L && context && G(L) == G(context) ? L : nullptr;
    }

    bool StackIndex(lua_State* L, int index) {
        int top = lua_gettop(L);
        return index > 0 ? index <= top : index < 0 && index >= -top;
    }

    const lua_TValue* StackValue(lua_State* L, int index) {
        return index > 0 ? L->base + (index - 1) : L->top + index;
    }

    bool Guarded(lua_State* L, void (*fn)(lua_State* L, void* user), void* user) {
        global_State* g = G(L);
        uint32_t closed = s_contextsClosed;
        lu_mem threshold = g->GCthreshold;
        Taint found = TaintNow();
        ptrdiff_t top = savestack(L, L->top);
        // No step of the collector falls due in `fn`: no finalizer of a script runs in the middle of it, so nothing
        // but the memory running out can raise there.
        g->GCthreshold = MAX_LUMEM;
        // The protected call of Lua itself: an error puts the frames and the count of C calls of `L` back. No error
        // handler is told of it: the one in place may be of an addon, and `fn` may work with the taint set aside.
        int status = luaD_pcall(L, fn, user, top, 0);

        if (closed != s_contextsClosed) {
            // The context closed inside: its collector and its stack went with it.
            return false;
        }

        // The very value found: what `fn` allocated is counted at the next step, the pace is the same.
        g->GCthreshold = threshold;

        if (status) {
            L->top = restorestack(L, top);
            TaintSet(found);
        }

        return status == 0;
    }

    static uint64_t s_numbers;

    uint64_t NewNumber(size_t slot) {
        return slot < (size_t(1) << NUMBER_SLOT_BITS) ? (++s_numbers << NUMBER_SLOT_BITS) | slot : 0;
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

        if (StackIndex(L, index) && ttisnumber(StackValue(L, index))) {
            // The text takes the place of the number and carries the taint of the code. The value keeps the one it had,
            // which the code does not carry where the taint is set aside. It is put back before the collector is
            // looked at, whose finalizers may raise.
            TValue* value = const_cast<TValue*>(StackValue(L, index));
            const char* taint = value->taint;
            luaV_tostring(L, value);

            if (taint) {
                value->taint = taint;
            }

            luaC_checkGC(L);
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

    struct GlobalKey {
        const char* name;
        TString* key;
    };

    static void GlobalKeyBody(lua_State* L, void* user) {
        GlobalKey* global = static_cast<GlobalKey*>(user);
        global->key = luaS_new(L, global->name);
    }

    static int ApiGetGlobal(void* state, const char* name) {
        lua_State* L = OfContext(state);
        GlobalKey global = { name, nullptr };

        if (!L || !name || !Guarded(L, GlobalKeyBody, &global)) {
            return -1;
        }

        // Nothing is allocated between here and the return: the key needs no place on the stack. The copy is a read
        // as any other: a tainted value taints the code, unless the taint is set aside, and carries its own taint.
        setobj2s(L, L->top, luaH_getstr(hvalue(gt(FrameScript_GetContext())), global.key));
        L->top++;
        return ttype(L->top - 1);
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

    static void WrongUseBody(lua_State* L, void* user) {
        lua_pushstring(L, static_cast<const char*>(user));
    }

    static int s_protectedCallKey;

    static void MakeProtectedCall(lua_State* L, void*) {
        lua_pushlightuserdata(L, &s_protectedCallKey);
        lua_pushcclosure(L, ProtectedCall, 0);
        lua_rawset(L, LUA_REGISTRYINDEX);
    }

    // The closure of ProtectedCall of this context, made once: a protected call allocates nothing. False with nothing
    // pushed when the memory runs out.
    static bool PushProtectedCall(lua_State* L) {
        lua_pushlightuserdata(L, &s_protectedCallKey);
        lua_rawget(L, LUA_REGISTRYINDEX);

        if (lua_type(L, -1) == LUA_TFUNCTION) {
            return true;
        }

        lua_settop(L, -2);
        // Made as the code of the client: it serves every caller after this one.
        Taint found = TaintSetAside();
        bool made = Guarded(L, MakeProtectedCall, nullptr);
        TaintSet(found);

        if (!made) {
            return false;
        }

        lua_pushlightuserdata(L, &s_protectedCallKey);
        lua_rawget(L, LUA_REGISTRYINDEX);
        return true;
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
            // The message is pushed with the collector stopped: a wrong use raises nothing.
            const char* message = !fn ? "protect: no function" : "protect: the stack does not hold that many arguments";
            Guarded(L, WrongUseBody, const_cast<char*>(message));
            return -1;
        }

        Taint found = TaintNow();
        int base = lua_gettop(L) - args;
        Protected call = { fn, user };

        if (!PushProtectedCall(L)) {
            // The text Lua gives to this error is made with the context: it takes no memory.
            lua_settop(L, base);
            Guarded(L, WrongUseBody, const_cast<char*>("not enough memory"));
            return -1;
        }

        lua_insert(L, base + 1);
        lua_pushlightuserdata(L, &call);

        int status = lua_pcall(L, args + 1, LUA_MULTRET, 0);

        // As after the protected call of the scripts: what `fn` read that was tainted, error or not, taints the code
        // that called. Where the taint is set aside none can rise, and all goes back as found.
        TaintSet(TaintRisen(found));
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

    // ---- Kept functions

    // A function of a script the DLL keeps: its place in the registry of the context and the taint it was kept with.
    struct Kept {
        uint64_t number; // 0: the slot is free
        int ref;
        const char* taint;
    };

    static std::vector<Kept> s_kept;
    static std::vector<uint32_t> s_keptFree;

    static Kept* FindKept(uint64_t number) {
        uint32_t slot = NumberSlot(number);
        return number && slot < s_kept.size() && s_kept[slot].number == number ? &s_kept[slot] : nullptr;
    }

    struct Keep {
        int index;
        int ref;
        const char* taint;
    };

    static void KeepBody(lua_State* L, void* user) {
        Keep* keep = static_cast<Keep*>(user);

        if (!lua_checkstack(L, 3)) {
            return;
        }

        // The copy is a read as any other: a tainted value taints the code that reads it. While the taint is set aside
        // no read taints the code, and the copy still carries the taint of the value: that one is kept.
        lua_pushvalue(L, keep->index);
        keep->taint = lua_tainted ? lua_tainted : StackValue(L, -1)->taint;
        // What is stored carries no taint of its own: the one kept is set at each call.
        lua_settaint(L, -1, nullptr);
        keep->ref = luaL_ref(L, LUA_REGISTRYINDEX);
    }

    static void UnrefBody(lua_State* L, void* user) {
        if (lua_checkstack(L, 2)) {
            luaL_unref(L, LUA_REGISTRYINDEX, *static_cast<int*>(user));
        }
    }

    // A function, or a table or a userdata whose metatable holds a function under __call. Read in the metatable
    // itself, one hidden from the scripts too: nothing is pushed and no metamethod runs.
    static bool Callable(lua_State* L, int index) {
        const TValue* value = StackValue(L, index);

        if (ttisfunction(value)) {
            return true;
        }

        const Table* meta = ttistable(value) ? hvalue(value)->metatable : ttisuserdata(value) ? uvalue(value)->metatable : nullptr;
        return meta && ttisfunction(luaH_getstr(const_cast<Table*>(meta), G(L)->tmname[TM_CALL]));
    }

    static uint64_t ApiKeepFunction(void* state, int index) {
        lua_State* L = OfContext(state);

        if (!L || !StackIndex(L, index) || !Callable(L, index)) {
            return 0;
        }

        Taint found = TaintNow();
        int top = lua_gettop(L);
        Keep keep = { index, LUA_NOREF, nullptr };
        bool done = Guarded(L, KeepBody, &keep);
        lua_settop(L, top);
        TaintSet(found);

        if (!done || keep.ref == LUA_NOREF) {
            return 0;
        }

        size_t slot = s_kept.size();

        if (!s_keptFree.empty()) {
            slot = s_keptFree.back();
        }

        uint64_t number = NewNumber(slot);

        if (!number) {
            Guarded(L, UnrefBody, &keep.ref);
            lua_settop(L, top);
            return 0;
        }

        if (slot == s_kept.size()) {
            s_kept.push_back({ number, keep.ref, keep.taint });
        } else {
            s_keptFree.pop_back();
            s_kept[slot] = { number, keep.ref, keep.taint };
        }

        return number;
    }

    // What the call hands to its function of C, by address: it lives in the frame of ApiCallFunction.
    struct KeptCall {
        int (*push)(void* state, void* user);
        void* user;
        lu_mem threshold; // of the collector, as the call found it
        bool running;     // the collector was put back for the function
        int forwarded;    // how many values wait under the function Lua calls
    };

    // The function Lua calls, one of the client: the kept function is at 1, the address of the call at 2. The DLL
    // pushes the arguments in here, so that its error is caught with the one of the function.
    static int KeptRun(lua_State* L) {
        KeptCall* call = static_cast<KeptCall*>(lua_touserdata(L, 2));
        lua_settop(L, 1);
        int count = 0;

        if (call->push) {
            count = call->push(L, call->user);

            if (count < 0) {
                if (lua_gettop(L) == 1) {
                    lua_pushstring(L, "error without a value");
                }

                return lua_error(L);
            }

            if (count > lua_gettop(L) - 1) {
                return RaiseAtScript(L, "a function of the extension host answered more arguments than its stack holds");
            }
        }

        int forwarded = call->forwarded;

        if (!lua_checkstack(L, forwarded + 1)) {
            return RaiseAtScript(L, "stack overflow");
        }

        // The function goes under its arguments, the top `count` values.
        lua_pushvalue(L, 1);
        lua_insert(L, -(count + 1));

        // The forwarded values wait just under this function, where the DLL could not see them. They go after what
        // it pushed, each as it is: a plain copy carries the taint of the value and leaves the one of the code,
        // which a move of Lua would not.
        for (int i = 0; i < forwarded; i++) {
            *L->top = *(L->base - 1 - forwarded + i);
            L->top++;
        }

        count += forwarded;
        // The script runs with the collector as it was found: its finalizers run during the call, as in any script.
        G(L)->GCthreshold = call->threshold;
        call->running = true;
        lua_call(L, count, 0);
        return 0;
    }

    static int s_keptRunKey;

    // The closure of KeptRun of this context, made once: a call allocates nothing.
    static void PushKeptRun(lua_State* L) {
        lua_pushlightuserdata(L, &s_keptRunKey);
        lua_rawget(L, LUA_REGISTRYINDEX);

        if (lua_type(L, -1) == LUA_TFUNCTION) {
            return;
        }

        lua_settop(L, -2);
        lua_pushlightuserdata(L, &s_keptRunKey);
        lua_pushcclosure(L, KeptRun, 0);
        lua_rawset(L, LUA_REGISTRYINDEX);
        lua_pushlightuserdata(L, &s_keptRunKey);
        lua_rawget(L, LUA_REGISTRYINDEX);
    }

    struct CallWork {
        int ref;
        Taint taint;
        KeptCall call;
        int status;
        lua_State* from; // the state whose values are forwarded, from the index `first` to its top
        int first;
    };

    static void CallBody(lua_State* L, void* user) {
        CallWork* work = static_cast<CallWork*>(user);

        // The collector is stopped while the call is prepared and while the DLL pushes the arguments: no finalizer
        // runs before the function is called.
        if (!lua_checkstack(L, 6 + work->call.forwarded)) {
            return;
        }

        // Pushed as the code of the client: the error handler of the interface, the closure, the function, the call.
        TaintSet({ nullptr, 0, 0 });
        lua_rawgeti(L, LUA_REGISTRYINDEX, FrameScript_GetErrorHandlerReference());
        int handler = lua_gettop(L);

        // The values to forward are copied now, while the indexes of the caller mean what it sees: `from` may be
        // this very state. Each is a plain copy, with its own taint.
        if (work->call.forwarded) {
            const TValue* source = work->from->base + (work->first - 1);

            for (int i = 0; i < work->call.forwarded; i++) {
                *L->top = source[i];
                L->top++;
            }
        }

        PushKeptRun(L);
        lua_rawgeti(L, LUA_REGISTRYINDEX, work->ref);
        lua_pushlightuserdata(L, &work->call);
        TaintSet(work->taint);
        work->status = lua_pcall(L, 2, 0, handler);
    }

    // Calls a kept value, with the values of `from` from `first` to its top after those the DLL pushes; none when
    // `from` is null.
    static int CallKept(uint64_t kept, int (*push)(void* state, void* user), void* user, lua_State* from, int first) {
        lua_State* L = FrameScript_GetContext();
        const Kept* found = FindKept(kept);

        if (!L || !found) {
            return 0;
        }

        // The slot may be dropped, and the list may move, while the function runs: nothing of it is used after here.
        Taint before = TaintNow();
        int top = lua_gettop(L);
        int forwarded = from && lua_gettop(from) >= first ? lua_gettop(from) - first + 1 : 0;
        // A taint kept is set whatever is in place; none kept leaves what is in place. The taint can rise during
        // the call, as in any script the client runs.
        global_State* g = G(L);
        CallWork work = { found->ref, { found->taint ? found->taint : before.tainted, before.expected + 1, 0 }, { push, user, g->GCthreshold, false, forwarded }, -1, from, first };
        uint32_t closed = s_contextsClosed;
        g->GCthreshold = MAX_LUMEM;
        luaD_pcall(L, CallBody, &work, savestack(L, L->top), L->errfunc);

        if (closed == s_contextsClosed) {
            if (!work.call.running) {
                // The function was not reached: the collector is as found.
                g->GCthreshold = work.call.threshold;
            }

            lua_settop(L, top);
        }

        TaintSet(before);
        AsideKeep();
        return work.status == 0;
    }

    static int ApiCallFunction(uint64_t kept, int (*push)(void* state, void* user), void* user) {
        return OnMainThread() ? CallKept(kept, push, user, nullptr, 1) : 0;
    }

    static int ApiForwardFunction(uint64_t kept, int (*push)(void* state, void* user), void* user, void* from, int first) {
        lua_State* source = OfContext(from);
        return source && first >= 1 ? CallKept(kept, push, user, source, first) : 0;
    }

    static int ApiIsFunction(uint64_t kept, void* state, int index) {
        lua_State* L = OfContext(state);
        // The list belongs to the main thread, which may move it: it is not read from another.
        const Kept* found = L ? FindKept(kept) : nullptr;

        if (!found || !StackIndex(L, index)) {
            return 0;
        }

        // Read in the registry itself: nothing is pushed, so no taint moves.
        return luaO_rawequalObj(luaH_getnum(hvalue(registry(L)), found->ref), StackValue(L, index));
    }

    static void ApiDropFunction(uint64_t kept) {
        if (!OnMainThread()) {
            return;
        }

        Kept* found = FindKept(kept);

        if (!found) {
            return;
        }

        int ref = found->ref;
        found->number = 0;
        s_keptFree.push_back(NumberSlot(kept));

        if (lua_State* L = FrameScript_GetContext()) {
            int top = lua_gettop(L);
            Guarded(L, UnrefBody, &ref);
            lua_settop(L, top);
        }
    }

    static void KeptClear() {
        s_kept.clear();
        s_keptFree.clear();
    }

    // The context they were kept in is gone, and its registry with it.
    void KeptContextClosed() {
        s_contextsClosed++;
        KeptClear();
    }

    // The DLL goes: the context stays, and gets its places in the registry back.
    static void LuaForget() {
        StopServing();

        if (lua_State* L = FrameScript_GetContext()) {
            int top = lua_gettop(L);

            for (Kept& kept : s_kept) {
                if (kept.number) {
                    Guarded(L, UnrefBody, &kept.ref);
                    lua_settop(L, top);
                }
            }
        }

        KeptClear();
    }

    void BeginFrame() {
        Taint found = TaintSetAside();
        Ecs::RunPhase(Ecs::PHASE_BEGIN_FRAME);
        TaintSet(found);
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
        ApiKeepFunction,
        ApiCallFunction,
        ApiDropFunction,
        ApiIsFunction,
        ApiForwardFunction,
        ApiGetGlobal,
    };

    void Publish() {
        s_mainThread = GetCurrentThreadId();
        s_serving.store(true);
        InterfacePublish();
        WidgetsPublish();
        XmlPublish();
        Ecs::ExtensionHostPublish("lua", EXT_LUA_VERSION, &g_lua, LuaForget);
        Ecs::ExtensionHostPublish("interface", EXT_INTERFACE_VERSION, &g_interface, InterfaceForget);
        Ecs::ExtensionHostPublish("net", EXT_NET_VERSION, &g_net, NetForget);
        Ecs::ExtensionHostPublish("files", EXT_FILES_VERSION, &g_files, FilesForget);
        Ecs::ExtensionHostPublish("widgets", EXT_WIDGETS_VERSION, &g_widgets, WidgetsForget);
        Ecs::ExtensionHostPublish("objects", EXT_OBJECTS_VERSION, &g_objects, ObjectsForget);
        Ecs::ExtensionHostPublish("xml", EXT_XML_VERSION, &g_xml, XmlForget);
        Ecs::ExtensionHostPublish("progress", EXT_PROGRESS_VERSION, &g_progress, ProgressForget);
        Ecs::ExtensionHostPublish("shaders", EXT_SHADERS_VERSION, &g_shaders, ShadersForget);
        Ecs::ExtensionHostPublish("looks", EXT_LOOKS_VERSION, &g_looks, LooksForget);
    }
}
