#ifndef WOW_SOURCE_SOUNDINTERFACE_SOUNDINTERFACE2ADVANCEDKITPROPERTIES_H
#define WOW_SOURCE_SOUNDINTERFACE_SOUNDINTERFACE2ADVANCEDKITPROPERTIES_H

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/storm/stpl.h"
#include "engine/math/C3Vector.h"
#include "engine/math/CRange.h"
#include "game/sound/Types.h"

class SI2SoundHandle;
class SI2AdvancedSound;
class SoundEntriesAdvancedRec;

// Shared indexes for advanced-sound ducking targets and suppressor volumes.
enum SI2_DUCK_CATEGORY : int32_t {
    SI2_DUCK_SFX = 0,
    SI2_DUCK_MUSIC = 1,
    SI2_DUCK_AMBIENCE = 2,
    SI2_DUCK_COUNT = 3
};

class SI2AdvancedSound {
    public:
    TSLink<SI2AdvancedSound> m_link;
    int32_t unused_0008;
    int32_t m_stopped;
    int32_t m_finished;
    SI2SoundHandle* m_pSoundHandle;
    int32_t m_externalObject;
    SoundEntriesAdvancedRec* m_rec;
    int32_t m_soundKitId;
    uint32_t m_soundId;
    C3Vector m_position;
    float m_innerRadius2d;
    float m_outerRadius2d;
    int32_t m_timeA;
    int32_t m_timeB;
    int32_t m_timeC;
    int32_t m_timeD;
    int32_t m_randomOffsetRange;
    int32_t m_randomOffset;
    float m_volume;
    SI2_SOUND_USAGE m_usage;
    int32_t m_nextInterval;
    CiRange m_interval;
    SI2_SOUND_GROUP m_volumeSliderCategory;
    float m_duck[SI2_DUCK_COUNT];
    float m_innerRadiusOfInfluence;
    float m_outerRadiusOfInfluence;
    BOOL m_inRange;
    int32_t m_timeToDuck;
    int32_t m_timeToUnduck;
    float m_insideAngle;
    float m_outsideAngle;
    float m_outsideVolume;
    C3Vector m_orientation;
    int32_t m_quickFade;
    uint32_t m_id;

    SI2AdvancedSound();
    ~SI2AdvancedSound();
    void AddSuppressor();
    SI2_RESULT Play();
    void Stop(int32_t remove, float fadeOutTime);
};

class SuppressorSound : public TSLinkedNode<SuppressorSound> {
    public:
    SI2AdvancedSound* m_sound;
    float m_volume[SI2_DUCK_COUNT];
    float m_distance;
    int32_t m_fadeTime;

    SuppressorSound();
};

struct VSOUND_LOOKUP : public TSHashObject<VSOUND_LOOKUP, HASHKEY_NONE> {
    SI2AdvancedSound* m_sound;

    ~VSOUND_LOOKUP();
};

#endif
