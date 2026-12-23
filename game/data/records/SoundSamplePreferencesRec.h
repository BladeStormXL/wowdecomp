#ifndef WOW_SOURCE_DB_REC_SOUNDSAMPLEPREFERENCESREC_H
#define WOW_SOURCE_DB_REC_SOUNDSAMPLEPREFERENCESREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class SoundSamplePreferencesRec {
    public:
    int32_t m_ID;
    int32_t m_field0603592001;
    int32_t m_field0603592002;
    int32_t m_EAX2SampleRoom;
    int32_t m_field0603592004;
    int32_t m_field0603592005;
    float m_field0603592006;
    int32_t m_field0603592007;
    float m_EAX2SampleOcclusionLFRatio;
    float m_EAX2SampleOcclusionRoomRatio;
    int32_t m_field0603592010;
    float m_EAX1EffectLevel;
    int32_t m_field0603592012;
    float m_field0603592013;
    float m_EAX3SampleExclusion;
    float m_field0603592015;
    int32_t m_field0603592016;

    SoundSamplePreferencesRec();
    ~SoundSamplePreferencesRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 17;
    }

    static int32_t GetRowSize() {
        return 68;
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
