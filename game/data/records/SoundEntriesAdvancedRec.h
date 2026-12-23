#ifndef WOW_SOURCE_DB_REC_SOUNDENTRIESADVANCEDREC_H
#define WOW_SOURCE_DB_REC_SOUNDENTRIESADVANCEDREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;
enum SI2_SOUND_USAGE : int32_t;
enum SI2_SOUND_GROUP : int32_t;

class SoundEntriesAdvancedRec {
    public:
    int32_t m_id;
    int32_t m_soundEntryID;
    float m_innerRadius2d;
    int32_t m_timeA;
    int32_t m_timeB;
    int32_t m_timeC;
    int32_t m_timeD;
    int32_t m_randomOffsetRange;
    SI2_SOUND_USAGE m_usage;
    int32_t m_timeIntervalMin;
    int32_t m_timeIntervalMax;
    SI2_SOUND_GROUP m_volumeSliderCategory;
    float m_duckToSfx;
    float m_duckToMusic;
    float m_duckToAmbience;
    float m_innerRadiusOfInfluence;
    float m_outerRadiusOfInfluence;
    int32_t m_timeToDuck;
    int32_t m_timeToUnduck;
    float m_insideAngle;
    float m_outsideAngle;
    float m_outsideVolume;
    float m_outerRadius2d;
    const char* m_name;

    SoundEntriesAdvancedRec();
    ~SoundEntriesAdvancedRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 24;
    }

    static int32_t GetRowSize() {
        return 96;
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
