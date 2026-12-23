#ifndef WOW_SOURCE_SOUNDINTERFACE_SOUNDINTERFACE2INTERNAL_H
#define WOW_SOURCE_SOUNDINTERFACE_SOUNDINTERFACE2INTERNAL_H

#include <cstddef>
#include <cstdint>
#include "engine/sound/SoundEngine.h"
#include "engine/storm/stpl.h"

enum SE2_FILE_SELECT_MODE : int32_t;

class SoundEntriesAdvancedRec;

class SOUNDKITDEF {
    public:
    const char* m_name;
    char* m_files[10];
    float m_minDistance;
    float m_distanceCutoff;
    float m_volume;
    int32_t m_id;
    uint32_t m_flags; // SOUND_ENTRY_FLAGS
    int32_t m_numFiles;
    int32_t m_lastIndex;
    int32_t m_frequencies[10];
    int32_t m_weights[10];
    SESoundGroup m_pInitialSoundGroup;
    SESoundGroup m_pSoundGroup;
    int32_t m_pendingIndex;
    int32_t m_downloadPending;
    int32_t m_advancedId;
    SoundEntriesAdvancedRec* m_advanced;

    SOUNDKITDEF();
    ~SOUNDKITDEF();
    void ResetWeights();
    const char* SelectFile(SE2_FILE_SELECT_MODE mode, int32_t* index, int32_t fileIndex, int32_t priority);
};

struct SOUNDKITLOOKUP : public TSHashObject<SOUNDKITLOOKUP, HASHKEY_STRI> {
    int32_t m_soundKitId;
};

struct ZONESOUNDOVERRIDELOOKUP : public TSHashObject<ZONESOUNDOVERRIDELOOKUP, HASHKEY_STRI> {
    int32_t m_zoneIntroMusicId;
    int32_t m_zoneMusicId;
    int32_t m_soundAmbienceId;
    int32_t m_soundProviderPreferencesId;
};

class WorldStateZoneSoundOverride {
    public:
    int32_t m_areaId;
    int32_t m_wmoAreaId;
    int32_t m_worldStateId;
    int32_t m_worldStateValue;
    int32_t m_zoneIntroMusicId;
    int32_t m_zoneMusicId;
    int32_t m_soundAmbienceId;
    int32_t m_soundProviderPreferencesId;
};

#endif
