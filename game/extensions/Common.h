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

    // No taint, and none can rise, since a value read or a closure entered only taints while a native scope is counted.
    // Alone it is for a call into the client that handles the taint itself; anything that pushes uses Aside.
    inline Taint TaintSetAside() {
        Taint found = TaintNow();
        TaintSet({ nullptr, 0, 0 });
        return found;
    }

    // The code of the client, for pushes and writes: the taint is set aside and, in the same time, no finalizer runs,
    // since the collector is stopped. What is pushed is clean, and no script of an addon runs without its taint.
    // Uses nest. `L` is the script context, or null when there is none.
    struct Aside {
        Taint taint;
        uintptr_t threshold;
        lua_State* L;
        int depth;
    };

    Aside AsideBegin(lua_State* L);
    void AsideEnd(const Aside& aside);
    // True while a taint is set aside.
    bool AsideActive();
    // After a call that may have run a script, which may have started the collector again: stops it again while a
    // taint is set aside.
    void AsideKeep();
    // Runs fn(user) between AsideBegin and AsideEnd. A script error that crosses it is caught, all is put back as
    // found, and the error goes on its way.
    void RunAside(void (*fn)(void* user), void* user);
    // Calls a function of the DLL for Lua, on the state Lua gave. On a coroutine a script error that crosses the call
    // is caught, all is put back as found at the call, and the error goes on its way.
    int CallHost(lua_State* L, ext_lua_fn fn, void* user);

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
