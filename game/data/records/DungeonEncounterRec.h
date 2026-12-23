#ifndef WOW_SOURCE_DB_REC_DUNGEONENCOUNTERREC_H
#define WOW_SOURCE_DB_REC_DUNGEONENCOUNTERREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class DungeonEncounterRec {
    public:
    int32_t m_id;
    int32_t m_mapID;
    int32_t m_difficulty;
    int32_t m_orderIndex;
    int32_t m_bit;
    const char* m_name;
    int32_t m_spellIconID;

    DungeonEncounterRec();
    ~DungeonEncounterRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 23;
    }

    static int32_t GetRowSize() {
        return 92;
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
