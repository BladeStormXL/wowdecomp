#ifndef WOW_SOURCE_DB_REC_CHRRACESREC_H
#define WOW_SOURCE_DB_REC_CHRRACESREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class ChrRacesRec {
    public:
    enum RACE_FLAGS : int32_t {
        NON_PLAYABLE = 0x1, // NPCOnly
        BARE_FEET = 0x2, // DoNotComponentFeet
        CAN_MOUNT = 0x4, // CanMount
        HAS_BALD = 0x8, // HasBald
    };

    int32_t m_ID;
    RACE_FLAGS m_flags;
    int32_t m_factionID;
    int32_t m_explorationSoundID;
    int32_t m_MaleDisplayId;
    int32_t m_FemaleDisplayId;
    const char* m_ClientPrefix; // max 230 bytes with the longest head model's ItemDisplayInfo modelName: strcpy into a 260-byte path
    int32_t m_BaseLanguage;
    int32_t m_creatureType;
    int32_t m_ResSicknessSpellID;
    int32_t m_SplashSoundID;
    const char* m_clientFileString;
    int32_t m_cinematicSequenceID;
    int32_t m_alliance;
    const char* m_name_lang;
    const char* m_nameFemale;
    const char* m_nameMale;
    const char* m_facialHairCustomization [2];
    const char* m_hairCustomization;
    int32_t m_requiredExpansion;

    ChrRacesRec();
    ~ChrRacesRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 69;
    }

    static int32_t GetRowSize() {
        return 276;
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
