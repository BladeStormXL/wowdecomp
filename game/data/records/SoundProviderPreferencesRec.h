#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"
#include "game/sound/Types.h"

class SoundProviderPreferencesRec {
    public:
    int32_t m_ID;
    const char* m_Description;
    int32_t m_flags;
    SNDROOMTYPE m_EAXEnvironmentSelection;
    float m_EAXDecayTime;
    float m_EAX2EnvironmentSize;
    float m_EAX2EnvironmentDiffusion;
    int32_t m_EAX2Room;
    int32_t m_EAX2RoomHF;
    float m_EAX2DecayHFRatio;
    int32_t m_EAX2Reflections;
    float m_EAX2ReflectionsDelay;
    int32_t m_EAX2Reverb;
    float m_EAX2ReverbDelay;
    float m_EAX2RoomRolloff;
    float m_EAX2AirAbsorption;
    int32_t m_EAX3RoomLF;
    float m_EAX3DecayLFRatio;
    float m_EAX3EchoTime;
    float m_EAX3EchoDepth;
    float m_EAX3ModulationTime;
    float m_EAX3ModulationDepth;
    float m_EAX3HFReference;
    float m_EAX3LFReference;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SoundProviderPreferences.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SoundProviderPreferencesRec::m_ID),
            &SoundProviderPreferencesRec::m_Description,
            &SoundProviderPreferencesRec::m_flags,
            &SoundProviderPreferencesRec::m_EAXEnvironmentSelection,
            &SoundProviderPreferencesRec::m_EAXDecayTime,
            &SoundProviderPreferencesRec::m_EAX2EnvironmentSize,
            &SoundProviderPreferencesRec::m_EAX2EnvironmentDiffusion,
            &SoundProviderPreferencesRec::m_EAX2Room,
            &SoundProviderPreferencesRec::m_EAX2RoomHF,
            &SoundProviderPreferencesRec::m_EAX2DecayHFRatio,
            &SoundProviderPreferencesRec::m_EAX2Reflections,
            &SoundProviderPreferencesRec::m_EAX2ReflectionsDelay,
            &SoundProviderPreferencesRec::m_EAX2Reverb,
            &SoundProviderPreferencesRec::m_EAX2ReverbDelay,
            &SoundProviderPreferencesRec::m_EAX2RoomRolloff,
            &SoundProviderPreferencesRec::m_EAX2AirAbsorption,
            &SoundProviderPreferencesRec::m_EAX3RoomLF,
            &SoundProviderPreferencesRec::m_EAX3DecayLFRatio,
            &SoundProviderPreferencesRec::m_EAX3EchoTime,
            &SoundProviderPreferencesRec::m_EAX3EchoDepth,
            &SoundProviderPreferencesRec::m_EAX3ModulationTime,
            &SoundProviderPreferencesRec::m_EAX3ModulationDepth,
            &SoundProviderPreferencesRec::m_EAX3HFReference,
            &SoundProviderPreferencesRec::m_EAX3LFReference);
    }
};
