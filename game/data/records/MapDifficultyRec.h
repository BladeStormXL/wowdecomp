#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Shared zero-based MapDifficulty/SpellDifficulty IDs; dungeon and raid aliases differ.
// Wrath labels: TrinityCore 3.3.5, src/server/shared/DataStores/DBCEnums.h.
// The native dungeon UI accepts normal/heroic; the raid UI accepts IDs 0..3.
enum MAP_DIFFICULTY : int32_t {
    MAP_DIFFICULTY_DEFAULT = 0,
    DUNGEON_DIFFICULTY_NORMAL = 0,
    DUNGEON_DIFFICULTY_HEROIC = 1,
    RAID_DIFFICULTY_10MAN_NORMAL = 0,
    RAID_DIFFICULTY_25MAN_NORMAL = 1,
    RAID_DIFFICULTY_10MAN_HEROIC = 2,
    RAID_DIFFICULTY_25MAN_HEROIC = 3,
};

constexpr int32_t NUM_MAP_DIFFICULTIES = 4;
constexpr int32_t MAX_MAP_DIFFICULTY_ID = NUM_MAP_DIFFICULTIES - 1;
// Dynamic raid difficulty retains the size bit and adds the heroic offset.
constexpr int32_t RAID_DIFFICULTY_SIZE_MASK = 0x1;
constexpr int32_t RAID_DIFFICULTY_HEROIC_OFFSET = 2;

class MapDifficultyRec {
    public:
    int32_t m_id;
    int32_t m_mapID;
    int32_t m_difficulty; // MAP_DIFFICULTY
    const char* m_message;
    int32_t m_raidDuration;
    int32_t m_maxPlayers;
    const char* m_difficultystring;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\MapDifficulty.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&MapDifficultyRec::m_id),
            &MapDifficultyRec::m_mapID,
            &MapDifficultyRec::m_difficulty,
            Formats::Localised(&MapDifficultyRec::m_message),
            &MapDifficultyRec::m_raidDuration,
            &MapDifficultyRec::m_maxPlayers,
            &MapDifficultyRec::m_difficultystring);
    }
};
