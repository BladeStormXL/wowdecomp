#ifndef WOW_SOURCE_DB_REC_DESTRUCTIBLEMODELDATAREC_H
#define WOW_SOURCE_DB_REC_DESTRUCTIBLEMODELDATAREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class DestructibleModelDataRec {
    public:
    int32_t m_id;
    int32_t m_state0ImpactEffectDoodadSet;
    int32_t m_state0AmbientDoodadSet;
    int32_t m_state1WMO;
    int32_t m_state1DestructionDoodadSet;
    int32_t m_state1ImpactEffectDoodadSet;
    int32_t m_state1AmbientDoodadSet;
    int32_t m_state2WMO;
    int32_t m_state2DestructionDoodadSet;
    int32_t m_state2ImpactEffectDoodadSet;
    int32_t m_state2AmbientDoodadSet;
    int32_t m_state3WMO;
    int32_t m_state3InitDoodadSet;
    int32_t m_state3AmbientDoodadSet;
    int32_t m_ejectDirection;
    int32_t m_repairGroundFx;
    int32_t m_doNotHighlight;
    int32_t m_healEffect;
    int32_t m_healEffectSpeed;

    DestructibleModelDataRec();
    ~DestructibleModelDataRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 19;
    }

    static int32_t GetRowSize() {
        return 76;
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
