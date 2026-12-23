#ifndef WOW_SOURCE_DB_REC_AREATRIGGERREC_H
#define WOW_SOURCE_DB_REC_AREATRIGGERREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class AreaTriggerRec {
    public:
    int32_t m_ID;
    int32_t m_ContinentID;
    float m_pos [3];
    float m_radius;
    float m_boxLength;
    float m_boxWidth;
    float m_boxHeight;
    float m_boxYaw;

    AreaTriggerRec();
    ~AreaTriggerRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 10;
    }

    static int32_t GetRowSize() {
        return 40;
    }

    static bool NeedIDAssigned() {
        return false;
    }

    int32_t GetID() const {
        return this->m_ID;
    }

    void SetID(int32_t id) {
        STORM_ASSERT(0);
    }
};

#endif
