#ifndef WOW_SOURCE_DB_REC_ENVIRONMENTALDAMAGEREC_H
#define WOW_SOURCE_DB_REC_ENVIRONMENTALDAMAGEREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class EnvironmentalDamageRec {
    public:
    int32_t m_id;
    int32_t m_enumID;
    int32_t m_visualkitID;

    EnvironmentalDamageRec();
    ~EnvironmentalDamageRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 3;
    }

    static int32_t GetRowSize() {
        return 12;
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
