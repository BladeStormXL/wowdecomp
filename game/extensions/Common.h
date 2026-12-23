#ifndef GAME_EXTENSIONS_COMMON_H
#define GAME_EXTENSIONS_COMMON_H

// Inner header of the tables.

#include <cstdint>
#include "game/extensions/Tables.h"
#include "third-party/lua-5.1/src/lua.h"

namespace ExtensionTables {
    // True on the main thread while the tables serve: every function of a table that belongs to the main thread tests
    // it first, and does nothing once the client closes.
    bool OnMainThread();
    // True while the tables serve, for the functions any thread may call.
    bool Serving();
    // The client closes, or the DLL goes: the tables answer nothing from here on.
    void StopServing();

    // The taint of the code that runs, as the three globals of the Lua of the client hold it.
    struct Taint {
        const char* tainted;
        int expected;
        int closure;
    };

    inline Taint TaintNow() {
        return { lua_tainted, lua_taintexpected, lua_taintedclosure };
    }

    inline void TaintSet(const Taint& taint) {
        lua_tainted = taint.tainted;
        lua_taintexpected = taint.expected;
        lua_taintedclosure = taint.closure;
    }

    // The code of the client: no taint, and none can rise, since a value read or a closure entered only taints while
    // a native scope is counted. What is pushed then is clean even when a finalizer of an addon runs in between.
    inline Taint TaintSetAside() {
        Taint found = TaintNow();
        TaintSet({ nullptr, 0, 0 });
        return found;
    }

    // Raises `message` as a script error with the position of the nearest script on the call stack. Does not return.
    int RaiseAtScript(lua_State* L, const char* message);

    extern const ext_lua_api g_lua;
    extern const ext_interface_api g_interface;
    extern const ext_net_api g_net;
    extern const ext_files_api g_files;

    // What each table drops when the DLL goes.
    void InterfacePublish();
    void InterfaceForget();
    void NetForget();
    void FilesForget();
}

#endif
