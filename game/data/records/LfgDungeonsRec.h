#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// 3.3.5 LFGDungeons.dbc flags. Only these bits are tested by the client.
enum LFG_DUNGEON_FLAGS : int32_t {
    LFG_DUNGEON_FLAG_NONE       = 0x00000000,
    // LFG_DUNGEON_FLAG_CROSS_REALM = 0x00000001,
    // Offered as a specific dungeon choice in the dungeon finder list.
    LFG_DUNGEON_FLAG_LFD_LISTED = 0x00000002,
    // Seasonal holiday dungeon; queued like a random dungeon and reported to Lua as isHoliday.
    LFG_DUNGEON_FLAG_HOLIDAY    = 0x00000004,
};

class LfgDungeonsRec {
    public:
    int32_t m_id;
    const char* m_name;
    int32_t m_minLevel;
    int32_t m_maxLevel;
    int32_t m_targetLevel;
    int32_t m_targetLevelMin;
    int32_t m_targetLevelMax;
    int32_t m_mapID;
    int32_t m_difficulty;
    int32_t m_flags; // LFG_DUNGEON_FLAGS
    int32_t m_typeID;
    int32_t m_faction;
    const char* m_textureFilename;
    int32_t m_expansionLevel;
    int32_t m_orderIndex;
    int32_t m_groupID;
    const char* m_description;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\LfgDungeons.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&LfgDungeonsRec::m_id),
            Formats::Localised(&LfgDungeonsRec::m_name),
            &LfgDungeonsRec::m_minLevel,
            &LfgDungeonsRec::m_maxLevel,
            &LfgDungeonsRec::m_targetLevel,
            &LfgDungeonsRec::m_targetLevelMin,
            &LfgDungeonsRec::m_targetLevelMax,
            &LfgDungeonsRec::m_mapID,
            &LfgDungeonsRec::m_difficulty,
            &LfgDungeonsRec::m_flags,
            &LfgDungeonsRec::m_typeID,
            &LfgDungeonsRec::m_faction,
            &LfgDungeonsRec::m_textureFilename,
            &LfgDungeonsRec::m_expansionLevel,
            &LfgDungeonsRec::m_orderIndex,
            &LfgDungeonsRec::m_groupID,
            Formats::Localised(&LfgDungeonsRec::m_description));
    }
};
