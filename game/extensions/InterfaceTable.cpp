#include "game/extensions/Common.h"
#include "engine/ui/script/FrameScript.h"
#include "game/ecs/Ecs.h"
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

// The table "interface": global functions of the DLL, event names added to those of the client, a notice around each
// load, and scripts run as the code of the client.

namespace ExtensionTables {
    bool g_eventNames;
    bool g_loadWork;

    // One name a DLL registered. It is never freed and never moves: the Lua closures hold its address. A closure also
    // holds the generation it was made for, so that the one of a function since removed or replaced calls nothing.
    struct Function {
        std::string name;
        ext_lua_fn fn = nullptr;
        void* user = nullptr;
        uintptr_t generation = 0;
    };

    static std::unordered_map<std::string, std::unique_ptr<Function>> s_functions;
    static std::vector<Function*> s_order; // in the order of their first registration
    static void (*s_eventNames)(uint32_t where, const char* const** names, uint32_t* count);
    static void (*s_load)(uint32_t where, int after, const char* toc, const char* addon);
    static std::set<std::string> s_addedNames; // the event table keeps pointers into it: nothing is ever removed
    static std::vector<const char*> s_names;

    static void RefreshWork() {
        g_eventNames = s_eventNames != nullptr;
        g_loadWork = s_load != nullptr;

        for (const Function* function : s_order) {
            if (function->fn) {
                g_loadWork = true;
            }
        }
    }

    // ---- Functions

    // What Lua calls for every function of the DLL. A script error jumps over this frame: no destructor here.
    static int Dispatch(lua_State* L) {
        Function* function = static_cast<Function*>(lua_touserdata(L, lua_upvalueindex(1)));
        uintptr_t generation = reinterpret_cast<uintptr_t>(lua_touserdata(L, lua_upvalueindex(2)));

        if (!function->fn || function->generation != generation) {
            lua_pushfstring(L, "the function %s of an extension is no longer there", function->name.c_str());
            return RaiseAtScript(L, lua_tostring(L, -1));
        }

        int results = CallHost(L, function->fn, function->user);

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

    // True when the global of this name is still the closure the client wrote for it.
    static bool IsOurs(lua_State* L, const Function& function) {
        // Reading the global of an addon must not taint the code that removes a function.
        Aside aside = AsideBegin(L);
        lua_pushstring(L, function.name.c_str());
        lua_rawget(L, LUA_GLOBALSINDEX);
        bool ours = lua_tocfunction(L, -1) == Dispatch;

        if (ours) {
            lua_getupvalue(L, -1, 1);
            ours = lua_touserdata(L, -1) == &function;
            lua_settop(L, -2);
        }

        lua_settop(L, -2);
        AsideEnd(aside);
        return ours;
    }

    // Written as the code of the client, and raw: a metatable of the globals has no say.
    static void Write(lua_State* L, const Function& function) {
        if (!lua_checkstack(L, 4)) {
            return;
        }

        Aside aside = AsideBegin(L);
        lua_pushstring(L, function.name.c_str());

        if (function.fn) {
            lua_pushlightuserdata(L, const_cast<Function*>(&function));
            lua_pushlightuserdata(L, reinterpret_cast<void*>(function.generation));
            lua_pushcclosure(L, Dispatch, 2);
        } else {
            lua_pushnil(L);
        }

        lua_rawset(L, LUA_GLOBALSINDEX);
        AsideEnd(aside);
    }

    static void WriteAll(lua_State* L) {
        for (const Function* function : s_order) {
            if (function->fn) {
                Write(L, *function);
            }
        }
    }

    static int ApiRegisterFunction(const char* name, ext_lua_fn fn, void* user) {
        if (!OnMainThread() || !name || !*name) {
            return 0;
        }

        auto found = s_functions.find(name);

        if (found == s_functions.end()) {
            if (!fn) {
                return 0;
            }

            auto function = std::make_unique<Function>();
            function->name = name;
            s_order.push_back(function.get());
            found = s_functions.emplace(name, std::move(function)).first;
        }

        Function& function = *found->second;

        if (!fn && !function.fn) {
            return 0;
        }

        lua_State* L = FrameScript_GetContext();
        // A removal leaves a global that a script has since put something else into.
        bool write = L && (fn || IsOurs(L, function));

        function.fn = fn;
        function.user = user;
        function.generation++;

        if (write) {
            Write(L, function);
        }

        RefreshWork();
        return 1;
    }

    // ---- Events

    static void ApiSetEventNames(void (*fn)(uint32_t where, const char* const** names, uint32_t* count)) {
        if (OnMainThread()) {
            s_eventNames = fn;
            RefreshWork();
        }
    }

    void EventNamesWork(uint32_t where, const char**& names, uint32_t& count) {
        if (!s_eventNames || !OnMainThread()) {
            return;
        }

        const char* const* asked = names;
        uint32_t askedCount = count;
        s_eventNames(where, &asked, &askedCount);

        if (asked == names && askedCount == count) {
            return;
        }

        bool follows = asked && askedCount >= count && askedCount <= 0x10000;

        for (uint32_t i = 0; follows && i < count; i++) {
            follows = asked[i] == names[i];
        }

        if (!follows) {
            Ecs::ExtensionHostLog(EXT_LOG_ERROR, "interface: the event names of the extension host are refused: the names of the client come first, unmoved, and the table only grows");
            return;
        }

        s_names.assign(asked, asked + count);

        for (uint32_t i = count; i < askedCount; i++) {
            const char* name = asked[i];
            s_names.push_back(name && *name ? s_addedNames.emplace(name).first->c_str() : nullptr);
        }

        names = s_names.data();
        count = askedCount;
    }

    static int32_t ApiEventIndex(const char* name, int32_t hint) {
        return OnMainThread() ? FrameScript_GetEventIndex(name, hint) : -1;
    }

    static void ApiSignalEvent(void* state, uint32_t index, int count) {
        lua_State* L = static_cast<lua_State*>(state);

        if (!OnMainThread() || !L || L != FrameScript_GetContext()) {
            return;
        }

        if (index >= FrameScript_GetEventCount() || count < 1 || count > lua_gettop(L)) {
            return;
        }

        FrameScript_SignalEvent(index, L, count);
        AsideKeep();
    }

    // ---- Loads

    static void ApiSetLoad(void (*fn)(uint32_t where, int after, const char* toc, const char* addon)) {
        if (OnMainThread()) {
            s_load = fn;
            RefreshWork();
        }
    }

    struct LoadNotice {
        uint32_t where;
        bool after;
        const char* toc;
        const char* addon;
    };

    static void LoadBody(void* user) {
        LoadNotice* notice = static_cast<LoadNotice*>(user);
        s_load(notice->where, notice->after, notice->toc, notice->addon);
    }

    void InterfaceLoadWork(uint32_t where, bool after, const char* toc, const char* addon) {
        if (!OnMainThread()) {
            return;
        }

        lua_State* L = FrameScript_GetContext();

        // The client has registered its own functions by now: a name it shares with the DLL ends as the one of the DLL.
        if (!after && L && where != EXT_INTERFACE_ADDON) {
            WriteAll(L);
        }

        if (s_load) {
            // The loader passes values to the files by their place on the stack: what the DLL left there goes.
            int top = L ? lua_gettop(L) : 0;
            LoadNotice notice = { where, after, toc, where == EXT_INTERFACE_ADDON ? addon : nullptr };
            RunAside(LoadBody, &notice);

            if (L && L == FrameScript_GetContext()) {
                lua_settop(L, top);
            }
        }
    }

    static void ApiExecute(const char* source, const char* name) {
        if (!OnMainThread() || !source || !FrameScript_GetContext()) {
            return;
        }

        Taint found = TaintSetAside();
        FrameScript_Execute(source, name ? name : "extension", nullptr);
        TaintSet(found);
        AsideKeep();
    }

    void InterfaceForget() {
        StopServing();

        // The closures stay in the scripts that hold them: they find no function and raise a script error.
        for (Function* function : s_order) {
            function->fn = nullptr;
            function->user = nullptr;
            function->generation++;
        }

        s_eventNames = nullptr;
        s_load = nullptr;
        RefreshWork();
    }

    // The context has closed: nothing kept of it is valid in the next one.
    static void ContextClosed() {
        KeptContextClosed();
        WidgetsContextClosed();
    }

    void InterfacePublish() {
        FrameScript_SetContextCallback(WriteAll);
        FrameScript_SetContextClosedCallback(ContextClosed);
    }

    const ext_interface_api g_interface = {
        sizeof(ext_interface_api),
        EXT_INTERFACE_VERSION,
        ApiRegisterFunction,
        ApiSetEventNames,
        ApiEventIndex,
        ApiSignalEvent,
        ApiSetLoad,
        ApiExecute,
    };
}
