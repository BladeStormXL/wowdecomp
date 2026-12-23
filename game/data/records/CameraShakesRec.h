#ifndef WOW_SOURCE_DB_REC_CAMERASHAKESREC_H
#define WOW_SOURCE_DB_REC_CAMERASHAKESREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;
enum CGCameraShakeType : int32_t;
enum CGCameraDir : int32_t;

class CameraShakesRec {
    public:
    int32_t m_ID;
    CGCameraShakeType m_shakeType;
    CGCameraDir m_direction;
    float m_amplitude;
    float m_frequency;
    float m_duration;
    float m_phase;
    float m_coefficient;

    CameraShakesRec();
    ~CameraShakesRec();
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
        return this->m_ID;
    }

    void SetID(int32_t id) {
        STORM_ASSERT(0);
    }
};

#endif
