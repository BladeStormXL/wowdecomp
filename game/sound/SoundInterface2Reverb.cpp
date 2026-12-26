#include <cstddef>
#include <cstdint>
#include <cstring>
#include "engine/sound/SoundEngine.h"
#include "game/data/dbc/DBClient.h"
#include "game/sound/SoundInterface2.h"

static const char* s_reverbDescription;

static void GetReverbProperties(SoundProviderPreferencesRec* rec, audio::ReverbProperties* properties) {
    if (!properties) {
        return;
    }

    *properties = audio::ReverbProperties();

    if (!rec) {
        s_reverbDescription = nullptr;
        return;
    }

    // The echo, modulation, air absorption and room rolloff numbers of the row are not used by the reverb.
    properties->environment = rec->m_EAXEnvironmentSelection;
    properties->environmentSize = rec->m_EAX2EnvironmentSize;
    properties->environmentDiffusion = rec->m_EAX2EnvironmentDiffusion;
    properties->room = rec->m_EAX2Room;
    properties->roomHF = rec->m_EAX2RoomHF;
    properties->roomLF = rec->m_EAX3RoomLF;
    properties->decayTime = rec->m_EAXDecayTime;
    properties->decayHFRatio = rec->m_EAX2DecayHFRatio;
    properties->decayLFRatio = rec->m_EAX3DecayLFRatio;
    properties->reflections = rec->m_EAX2Reflections;
    properties->reflectionsDelay = rec->m_EAX2ReflectionsDelay;
    properties->reverb = rec->m_EAX2Reverb;
    properties->reverbDelay = rec->m_EAX2ReverbDelay;
    properties->hfReference = rec->m_EAX3HFReference;
    properties->lfReference = rec->m_EAX3LFReference;
    properties->diffusion = 100.0f;
    properties->density = 100.0f;

    s_reverbDescription = rec->m_Description;
}

void SI2::ApplyReverbSettings() {
    if (!SE2::IsReverbEnabled()) {
        return;
    }

    audio::ReverbProperties properties;
    GetReverbProperties(g_soundProviderPreferencesDB.GetRecord(SI2::GetZoneReverb()), &properties);
    SE2::SetReverb(properties);
}

void SI2::UpdateReverb() {
    SI2::ApplyReverbSettings();
}
