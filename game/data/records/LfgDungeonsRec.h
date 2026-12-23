#ifndef WOW_SOURCE_DB_REC_LFGDUNGEONSREC_H
#define WOW_SOURCE_DB_REC_LFGDUNGEONSREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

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

    LfgDungeonsRec();
    ~LfgDungeonsRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 49;
    }

    static int32_t GetRowSize() {
        return 196;
    }

    static bool NeedIDAssigned() {
        return false;
    }

    int32_t GetID() const {
        return this->m_id;
    }

    void SetID(int32_t id) {
        STORM_ASSERT(0);
    }
};

#endif
