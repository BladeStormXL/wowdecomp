#ifndef WOW_SOURCE_SOUNDINTERFACE_SOUNDINTERFACE2ZONESOUNDS_H
#define WOW_SOURCE_SOUNDINTERFACE_SOUNDINTERFACE2ZONESOUNDS_H

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/storm/stpl.h"
#include "game/sound/SoundInterface2.h"

class SE2SoundKitProperties;

struct SI2ZoneSoundInfo {
    int32_t m_music[NUM_AMBIENCES];
    int32_t m_silenceMin[NUM_AMBIENCES];
    int32_t m_silenceMax[NUM_AMBIENCES];
    int32_t m_ambience[NUM_AMBIENCES];
    int32_t m_reverb;

    SI2ZoneSoundInfo();
    ~SI2ZoneSoundInfo();
};

class SI2ZoneSound {
    private:
    friend class SI2ZoneSoundPair; // (inferred)
    int32_t m_soundKitId;
    SI2::ZONE_SOUND_TYPE m_type;
    SI2SoundHandle m_object;

    public:
    SI2ZoneSound();
};

class SI2ZoneSoundPair {
    private:
    SI2ZoneSound m_sounds[2];
    uint32_t m_current;
    uint32_t m_next;

    public:
    SI2ZoneSoundPair();
    ~SI2ZoneSoundPair();
    SI2::ZONE_SOUND_TYPE GetCurrentType() const;
    int32_t GetPlayingSoundKitId();
    bool IsPlaying();
    void SetFinishedCallback(void (*callback)(SESound*, void*), void* param);
    void Stop(BOOL immediate);
    SI2_RESULT Transition(int32_t soundKitId, SI2::ZONE_SOUND_TYPE type, SE2SoundKitProperties* properties, BOOL immediate, float fadeOutTime);
};

#endif
