#pragma once

#include <cstdint>
#include "game/extensions/ext_tables.h"

/**
 * The tables of ext_tables.h, and the few places of the client that tell them something. Each place is one test of a
 * global that stays zero as long as the extension host DLL asked for nothing.
 */
namespace ExtensionTables {
    /** Gives the tables to the extension host; before the DLL is loaded, on the main thread. */
    void Publish();

    /**
     * The start of a frame, told to the entities and to the extension host. The taint of a script that runs, when a
     * frame starts inside one, is set aside for the call and put back after.
     */
    void BeginFrame();

    // ---- "interface"

    extern bool g_eventNames;
    void EventNamesWork(uint32_t where, const char**& names, uint32_t& count);
    /** Before the event table of the glue or of the game interface is created: the DLL may add names at its end. */
    inline void EventNames(uint32_t where, const char**& names, uint32_t& count) {
        if (g_eventNames) {
            EventNamesWork(where, names, count);
        }
    }

    extern bool g_loadWork;
    void InterfaceLoadWork(uint32_t where, bool after, const char* toc, const char* addon);
    /** Around the files of one table of contents: before the first (`after` false) and after the last. */
    inline void InterfaceLoad(uint32_t where, bool after, const char* toc, const char* addon) {
        if (g_loadWork) {
            InterfaceLoadWork(where, after, toc, addon);
        }
    }

    // ---- "net"

    extern void (*g_characterCreate)();
    /** The client is about to build its request for a new character. */
    inline void CharacterCreate() {
        if (g_characterCreate) {
            g_characterCreate();
        }
    }
}
