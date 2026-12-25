#include "game/extensions/Common.h"
#include "engine/ui/script/FrameScript.h"
#include "game/ecs/Ecs.h"
#include "third-party/lua-5.1/src/lgc.h"
#include "third-party/lua-5.1/src/lstate.h"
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

    // One name a DLL registered: a global, or the entry of a global table when it is written "Table.Name".
    struct Function : HostFunction {
        size_t dot = std::string::npos; // the place of the dot in the name
        bool refused = false;           // the log was told, in this context, that the global is not a table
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
        HostFunction* function = static_cast<HostFunction*>(lua_touserdata(L, lua_upvalueindex(1)));

        // Most functions of the tables allocate with the collector stopped. A script that does nothing but call them
        // would never give it a turn: it has one here, before anything of the DLL runs, and a finalizer that raises is
        // an error of that script, as in any function of the client that allocates.
        luaC_checkGC(L);

        if (!function->fn || static_cast<double>(function->generation) != lua_tonumber(L, lua_upvalueindex(2))) {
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

    void PushHostFunction(lua_State* L, const HostFunction& function) {
        lua_pushlightuserdata(L, const_cast<HostFunction*>(&function));
        lua_pushnumber(L, static_cast<double>(function.generation));
        lua_pushcclosure(L, Dispatch, 2);
    }

    // Pushes the table that holds the function, then its key there. Read raw: no metatable has a say. False, with one
    // value pushed, when the global is not a table; one that is absent is made when `make` is set.
    static bool PushPlace(lua_State* L, const Function& function, bool make) {
        const char* name = function.name.c_str();

        if (function.dot == std::string::npos) {
            lua_pushvalue(L, LUA_GLOBALSINDEX);
            lua_pushstring(L, name);
            return true;
        }

        lua_pushlstring(L, name, function.dot);
        lua_rawget(L, LUA_GLOBALSINDEX);

        if (make && lua_type(L, -1) == LUA_TNIL) {
            lua_settop(L, -2);
            lua_createtable(L, 0, 1);
            lua_pushlstring(L, name, function.dot);
            lua_pushvalue(L, -2);
            lua_rawset(L, LUA_GLOBALSINDEX);
        }

        if (lua_type(L, -1) != LUA_TTABLE) {
            return false;
        }

        lua_pushstring(L, name + function.dot + 1);
        return true;
    }

    enum class Written { NoMemory, NoTable, Done };

    struct PlaceWork {
        const Function* function;
        Written written;
        bool ours;
    };

    static void OursBody(lua_State* L, void* user) {
        PlaceWork* work = static_cast<PlaceWork*>(user);

        if (!lua_checkstack(L, 6) || !PushPlace(L, *work->function, false)) {
            return;
        }

        lua_rawget(L, -2);

        if (lua_tocfunction(L, -1) == Dispatch) {
            lua_getupvalue(L, -1, 1);
            work->ours = lua_touserdata(L, -1) == work->function;
        }
    }

    static void WriteBody(lua_State* L, void* user) {
        PlaceWork* work = static_cast<PlaceWork*>(user);

        if (!lua_checkstack(L, 6)) {
            return;
        }

        if (!PushPlace(L, *work->function, work->function->fn != nullptr)) {
            work->written = Written::NoTable;
            return;
        }

        if (work->function->fn) {
            PushHostFunction(L, *work->function);
        } else {
            lua_pushnil(L);
        }

        lua_rawset(L, -3);
        work->written = Written::Done;
    }

    // Runs one of the two as the code of the client: what is made and written is clean, a value of an addon that is
    // read taints nothing, and no finalizer runs.
    static PlaceWork AtPlace(lua_State* L, const Function& function, void (*body)(lua_State* L, void* user)) {
        PlaceWork work = { &function, Written::NoMemory, false };
        Taint found = TaintSetAside();
        int top = lua_gettop(L);
        Guarded(L, body, &work);
        lua_settop(L, top);
        TaintSet(found);
        return work;
    }

    static void WriteAll(lua_State* L) {
        for (Function* function : s_order) {
            if (!function->fn) {
                continue;
            }

            bool refused = AtPlace(L, *function, WriteBody).written == Written::NoTable;

            if (refused && !function->refused) {
                std::string line = "interface: " + function->name + " is not written: the global " + function->name.substr(0, function->dot) + " is not a table";
                Ecs::ExtensionHostLog(EXT_LOG_ERROR, line.c_str());
            }

            function->refused = refused;
        }
    }

    static void ContextMade(lua_State* L) {
        for (Function* function : s_order) {
            function->refused = false;
        }

        WriteAll(L);
    }

    static int ApiRegisterFunction(const char* name, ext_lua_fn fn, void* user) {
        if (!OnMainThread() || !name || !*name) {
            return 0;
        }

        std::string text = name;
        size_t dot = text.find('.');

        // One dot at most, with a text on each side.
        if (dot != std::string::npos && (dot == 0 || dot + 1 == text.size() || text.find('.', dot + 1) != std::string::npos)) {
            return 0;
        }

        auto found = s_functions.find(text);

        if (found == s_functions.end()) {
            if (!fn) {
                return 0;
            }

            auto function = std::make_unique<Function>();
            function->name = text;
            function->dot = dot;
            s_order.push_back(function.get());
            found = s_functions.emplace(text, std::move(function)).first;
        }

        Function& function = *found->second;

        if (!fn && !function.fn) {
            return 0;
        }

        lua_State* L = FrameScript_GetContext();
        // A removal leaves a global that a script has since put something else into.
        bool write = L && (fn || AtPlace(L, function, OursBody).ours);
        HostFunction before = function;

        function.fn = fn;
        function.user = user;
        function.generation++;

        if (write && AtPlace(L, function, WriteBody).written != Written::Done && fn) {
            // Nothing was written: what a script holds under this name goes on as before.
            function.fn = before.fn;
            function.user = before.user;
            function.generation = before.generation;
            return 0;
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
        ObjectsContextClosed();
        XmlContextClosed();
    }

    void InterfacePublish() {
        FrameScript_SetContextCallback(ContextMade);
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
