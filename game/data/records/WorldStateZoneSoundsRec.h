#ifndef WOW_SOURCE_DB_REC_WORLDSTATEZONESOUNDSREC_H
#define WOW_SOURCE_DB_REC_WORLDSTATEZONESOUNDSREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class WorldStateZoneSoundsRec {
    public:
    int32_t m_worldStateID;
    int32_t m_worldStateValue;
    int32_t m_areaID;
    int32_t m_wmoareaID;
    int32_t m_zoneIntroMusicID;
    int32_t m_zoneMusicID;
    int32_t m_soundAmbienceID;
    int32_t m_soundProviderPreferencesID;
    int32_t m_generatedID;

    WorldStateZoneSoundsRec();
    ~WorldStateZoneSoundsRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 8;
    }

    static int32_t GetRowSize() {
        return 32;
    }

    static bool NeedIDAssigned() {
        return true;
    }

    int32_t GetID() const {
        return this->m_generatedID;
    }

    void SetID(int32_t id) {
        this->m_generatedID = id;
    }
};

#endif
