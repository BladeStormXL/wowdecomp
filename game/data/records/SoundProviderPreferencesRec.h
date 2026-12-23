#ifndef WOW_SOURCE_DB_REC_SOUNDPROVIDERPREFERENCESREC_H
#define WOW_SOURCE_DB_REC_SOUNDPROVIDERPREFERENCESREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"
#include "game/sound/Types.h"

class SFileImpl;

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

    SoundProviderPreferencesRec();
    ~SoundProviderPreferencesRec();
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
        return this->m_ID;
    }

    void SetID(int32_t id) {
        STORM_ASSERT(0);
    }
};

#endif
