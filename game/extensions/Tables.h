#ifndef GAME_EXTENSIONS_TABLES_H
#define GAME_EXTENSIONS_TABLES_H

#include <cstdint>
#include "game/extensions/ext_tables.h"

/**
 * The tables of ext_tables.h, and the few places of the client that tell them something. Each place is one test of a
 * global that stays zero as long as the extension host DLL asked for nothing.
 */
namespace ExtensionTables {
    /** Gives the tables to the extension host; before the DLL is loaded, on the main thread. */
    void Publish();
}

#endif
