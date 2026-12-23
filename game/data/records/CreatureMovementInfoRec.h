#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class CreatureMovementInfoRec {
    public:
    int32_t m_id;
    float m_smoothFacingChaseRate;

    CreatureMovementInfoRec();
    ~CreatureMovementInfoRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 2;
    }

    static int32_t GetRowSize() {
        return 8;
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
