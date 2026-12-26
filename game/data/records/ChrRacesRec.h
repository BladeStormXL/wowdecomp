#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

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

    static constexpr const char* STOCK_FILE = "DBFilesClient\\ChrRaces.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&ChrRacesRec::m_ID),
            &ChrRacesRec::m_flags,
            &ChrRacesRec::m_factionID,
            &ChrRacesRec::m_explorationSoundID,
            &ChrRacesRec::m_MaleDisplayId,
            &ChrRacesRec::m_FemaleDisplayId,
            &ChrRacesRec::m_ClientPrefix,
            &ChrRacesRec::m_BaseLanguage,
            &ChrRacesRec::m_creatureType,
            &ChrRacesRec::m_ResSicknessSpellID,
            &ChrRacesRec::m_SplashSoundID,
            &ChrRacesRec::m_clientFileString,
            &ChrRacesRec::m_cinematicSequenceID,
            &ChrRacesRec::m_alliance,
            Formats::Localised(&ChrRacesRec::m_name_lang),
            Formats::Localised(&ChrRacesRec::m_nameFemale),
            Formats::Localised(&ChrRacesRec::m_nameMale),
            &ChrRacesRec::m_facialHairCustomization,
            &ChrRacesRec::m_hairCustomization,
            &ChrRacesRec::m_requiredExpansion);
    }
};
