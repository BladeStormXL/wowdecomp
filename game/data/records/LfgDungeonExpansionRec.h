#ifndef WOW_SOURCE_DB_REC_LFGDUNGEONEXPANSIONREC_H
#define WOW_SOURCE_DB_REC_LFGDUNGEONEXPANSIONREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class LfgDungeonExpansionRec {
    public:
    int32_t m_id;
    int32_t m_lfgID;
    int32_t m_expansionLevel;
    int32_t m_randomID;
    int32_t m_hardLevelMin;
    int32_t m_hardLevelMax;
    int32_t m_targetLevelMin;
    int32_t m_targetLevelMax;

    LfgDungeonExpansionRec();
    ~LfgDungeonExpansionRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 8;
    }

    static int32_t GetRowSize() {
        return 32;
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
