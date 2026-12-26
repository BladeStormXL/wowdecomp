#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Map.dbc flags tested by the client.
enum MAP_FLAGS : int32_t {
    MAP_FLAG_NONE               = 0x00000000,
    // The instance difficulty can change while inside (GetInstanceInfo isDynamic).
    MAP_FLAG_DYNAMIC_DIFFICULTY = 0x00000100,
};

// Map.dbc instance types supported by the 3.3.5 client.
// Other raw values retain their value; UI token lookups fall back to "none".
enum MAP_INSTANCE_TYPE : int32_t {
    MAP_INSTANCE_TYPE_NOT_INSTANCED      = 0,
    MAP_INSTANCE_TYPE_PARTY_DUNGEON      = 1,
    MAP_INSTANCE_TYPE_RAID_DUNGEON       = 2,
    MAP_INSTANCE_TYPE_PVP_BATTLEFIELD    = 3,
    MAP_INSTANCE_TYPE_ARENA_BATTLEFIELD  = 4,
};

// Map.dbc rows the client tests directly, named after m_Directory. Maps below
// MAP_EXPANSION01 (Outland) are the original game's.
enum MAP_ID : int32_t {
    MAP_PVP_ZONE01       = 30,  // Alterac Valley
    MAP_PVP_ZONE03       = 489, // Warsong Gulch
    MAP_PVP_ZONE04       = 529, // Arathi Basin
    MAP_EXPANSION01      = 530, // Outland
    MAP_HELLFIRE_RAMPART = 543, // Hellfire Citadel: Ramparts
    MAP_NETHERSTORM_BG   = 566, // Eye of the Storm
    MAP_NORTHREND        = 571,
    MAP_UTGARDE_PINNACLE = 575,
    MAP_NORTHREND_BG     = 607, // Strand of the Ancients
    MAP_ISLE_OF_CONQUEST = 628,
};

class MapRec {
    public:
    int32_t m_ID;
    const char* m_Directory;
    MAP_INSTANCE_TYPE m_instanceType;
    int32_t m_flags; // MAP_FLAGS
    int32_t m_PVP;
    const char* m_MapName_lang;
    int32_t m_areaTableID;
    const char* m_mapDescription0;
    const char* m_mapDescription1;
    int32_t m_loadingScreenID;
    float m_minimapIconScale;
    int32_t m_corpseMapID;
    float m_corpse [2];
    int32_t m_timeOfDayOverride;
    int32_t m_expansionID;
    int32_t m_raidOffset;
    int32_t m_maxPlayers;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\Map.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&MapRec::m_ID),
            &MapRec::m_Directory,
            &MapRec::m_instanceType,
            &MapRec::m_flags,
            &MapRec::m_PVP,
            Formats::Localised(&MapRec::m_MapName_lang),
            &MapRec::m_areaTableID,
            Formats::Localised(&MapRec::m_mapDescription0),
            Formats::Localised(&MapRec::m_mapDescription1),
            &MapRec::m_loadingScreenID,
            &MapRec::m_minimapIconScale,
            &MapRec::m_corpseMapID,
            &MapRec::m_corpse,
            &MapRec::m_timeOfDayOverride,
            &MapRec::m_expansionID,
            &MapRec::m_raidOffset,
            &MapRec::m_maxPlayers);
    }
};
