#ifndef WOW_SOURCE_DB_REC_BATTLEMASTERLISTREC_H
#define WOW_SOURCE_DB_REC_BATTLEMASTERLISTREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

// Inferred name: maps of a BattlemasterList.dbc record.
constexpr int32_t NUM_BATTLEMASTER_LIST_MAPS = 8;

// BattlemasterList.dbc IDs the client special-cases.
enum BATTLEMASTER_LIST_ID : int32_t {
    // Random battleground queue: the joined map comes from the queue data (NPC_PVPQUEUE_ANYWHERE).
    BATTLEMASTER_LIST_RANDOM_BATTLEGROUND = 32,
};

class BattlemasterListRec {
    public:
    int32_t m_id;
    int32_t m_mapID [NUM_BATTLEMASTER_LIST_MAPS];
    int32_t m_instanceType;
    int32_t m_groupsAllowed;
    const char* m_name;
    int32_t m_maxGroupSize;
    int32_t m_holidayWorldState;
    int32_t m_minLevel;
    int32_t m_maxLevel;

    BattlemasterListRec();
    ~BattlemasterListRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 32;
    }

    static int32_t GetRowSize() {
        return 128;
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
