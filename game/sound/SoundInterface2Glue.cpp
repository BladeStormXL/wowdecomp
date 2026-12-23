#include <cstddef>
#include <cstdint>
#include "engine/event/Event.h"
#include "engine/storm/storm.h"
#include "game/sound/SoundInterface2.h"
#include "game/sound/SoundInterface2Internal.h"

static const float FADEOUT_TIME = 3.0f;

static char s_creditsMusicName[128];

static char s_glueMusicName[128];

static char s_glueAmbienceName[128];

static SI2SoundHandle s_creditsMusic;

static SI2SoundHandle s_glueMusic;

static SI2SoundHandle s_glueAmbience;

void SI2::StopGlueAmbience(float fadeOutTime) {
    if (fadeOutTime < 0.0f) {
        fadeOutTime = -1.0f;
    }

    SI2::StopSound(&s_glueAmbience, 0, fadeOutTime, 1);
}

void SI2::StartGlueAmbience(const char* name, float fadeInTime) {
    if (SI2::IsPlaying(&s_glueAmbience)) {
        SOUNDKITDEF* def = SI2::GetSoundKitDef(SI2::LookupSoundKitId(name));
        SI2SoundUserData* userData = static_cast<SI2SoundUserData*>(s_glueAmbience.m_sound.GetUserData());

        if (def && userData && def->m_id == userData->m_soundKitId) {
            return;
        }
    }

    SI2::StopSound(&s_glueAmbience, 0, FADEOUT_TIME, 1);

    if (!name) {
        return;
    }

    SStrCopy(s_glueAmbienceName, name, sizeof(s_glueAmbienceName));

    SE2SoundKitProperties properties;
    properties.ResetToDefaults();
    properties.m_fadeInTime = fadeInTime;
    properties.m_group = SI2_SOUND_GROUP_AMBIENCE;
    properties.m_loopMode = SE2_LOOP_MODE_LOOPING;
    properties.m_decodeBufferSize = 0;

    SI2::PlaySoundKit(s_glueAmbienceName, nullptr, &s_glueAmbience, &properties);
}

int32_t SI2::GlueMusicUpdate(const void* data, void* param) {
    if (!SI2::IsPlaying(&s_glueMusic)) {
        SE2SoundKitProperties properties;
        properties.ResetToDefaults();
        properties.m_group = SI2_SOUND_GROUP_MUSIC;
        properties.m_decodeBufferSize = 0;

        SI2::PlaySoundKit(s_glueMusicName, nullptr, &s_glueMusic, &properties);
    }

    return 1;
}

void SI2::StopGlueMusic(float fadeOutTime) {
    EventUnregister(EVENT_ID_POLL, SI2::GlueMusicUpdate);
    s_glueMusicName[0] = '\0';

    if (fadeOutTime < 0.0f) {
        fadeOutTime = -1.0f;
    }

    SI2::StopSound(&s_glueMusic, 0, fadeOutTime, 1);
}

int32_t SI2::CreditsMusicUpdate(const void* data, void* param) {
    if (!SI2::IsPlaying(&s_creditsMusic)) {
        SE2SoundKitProperties properties;
        properties.ResetToDefaults();
        properties.m_group = SI2_SOUND_GROUP_MUSIC;
        properties.m_selectMode = SE2_FILE_SELECT_SEQUENTIAL;

        SI2::PlaySoundKit(s_creditsMusicName, nullptr, &s_creditsMusic, &properties);
    }

    return 1;
}

void SI2::StopCreditsMusic() {
    EventUnregister(EVENT_ID_POLL, SI2::CreditsMusicUpdate);
    SI2::StopSound(&s_creditsMusic, 0, FADEOUT_TIME, 1);
}

void SI2::StartGlueMusic(const char* name) {
    if (SI2::IsPlaying(&s_glueMusic)) {
        SOUNDKITDEF* def = SI2::GetSoundKitDef(SI2::LookupSoundKitId(name));
        SI2SoundUserData* userData = static_cast<SI2SoundUserData*>(s_glueMusic.m_sound.GetUserData());

        if (def && userData && def->m_id == userData->m_soundKitId) {
            return;
        }
    }

    EventUnregister(EVENT_ID_POLL, SI2::CreditsMusicUpdate);
    SI2::StopSound(&s_creditsMusic, 0, FADEOUT_TIME, 1);

    if (!name || !SStrCmpI(name, s_glueMusicName, STORM_MAX_STR)) {
        return;
    }

    SI2::StopGlueMusic(-1.0f);
    SStrCopy(s_glueMusicName, name, sizeof(s_glueMusicName));

    SE2SoundKitProperties properties;
    properties.ResetToDefaults();
    properties.m_group = SI2_SOUND_GROUP_MUSIC;
    properties.m_decodeBufferSize = 0;

    SI2::PlaySoundKit(s_glueMusicName, nullptr, &s_glueMusic, &properties);
    EventRegister(EVENT_ID_POLL, SI2::GlueMusicUpdate);
}

void SI2::StartCreditsMusic(const char* name) {
    EventUnregister(EVENT_ID_POLL, SI2::CreditsMusicUpdate);
    SI2::StopSound(&s_creditsMusic, 0, FADEOUT_TIME, 1);
    EventUnregister(EVENT_ID_POLL, SI2::GlueMusicUpdate);
    s_glueMusicName[0] = '\0';
    SI2::StopSound(&s_glueMusic, 0, FADEOUT_TIME, 1);

    if (!name) {
        return;
    }

    SStrCopy(s_creditsMusicName, name, sizeof(s_creditsMusicName));
    SI2::ResetSoundKitVariants(s_creditsMusicName);

    SE2SoundKitProperties properties;
    properties.ResetToDefaults();
    properties.m_group = SI2_SOUND_GROUP_MUSIC;
    properties.m_selectMode = SE2_FILE_SELECT_SEQUENTIAL;

    SI2::PlaySoundKit(s_creditsMusicName, nullptr, &s_creditsMusic, &properties);
    EventRegister(EVENT_ID_POLL, SI2::CreditsMusicUpdate);
}
