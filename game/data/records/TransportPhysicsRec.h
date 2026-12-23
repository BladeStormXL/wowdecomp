#ifndef WOW_SOURCE_DB_REC_TRANSPORTPHYSICSREC_H
#define WOW_SOURCE_DB_REC_TRANSPORTPHYSICSREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class TransportPhysicsRec {
    public:
    int32_t m_id;
    float m_waveAmp;
    float m_waveTimeScale;
    float m_rollAmp;
    float m_rollTimeScale;
    float m_pitchAmp;
    float m_pitchTimeScale;
    float m_maxBank;
    float m_maxBankTurnSpeed;
    float m_speedDampThresh;
    float m_speedDamp;

    TransportPhysicsRec();
    ~TransportPhysicsRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 11;
    }

    static int32_t GetRowSize() {
        return 44;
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
