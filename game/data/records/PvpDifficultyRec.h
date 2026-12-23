#ifndef WOW_SOURCE_DB_REC_PVPDIFFICULTYREC_H
#define WOW_SOURCE_DB_REC_PVPDIFFICULTYREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class PvpDifficultyRec {
    public:
    int32_t m_id;
    int32_t m_mapID;
    int32_t m_rangeIndex;
    int32_t m_minLevel;
    int32_t m_maxLevel;
    int32_t m_difficulty;

    PvpDifficultyRec();
    ~PvpDifficultyRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 6;
    }

    static int32_t GetRowSize() {
        return 24;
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
