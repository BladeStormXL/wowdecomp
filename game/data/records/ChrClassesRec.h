#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class ChrClassesRec {
    public:
    enum CLASS_FLAGS : int32_t {
        USE_LOINCLOTH = 0x1,
        IS_PLAYER_CLASS = 0x2,
        DISPLAY_PET = 0x4, // ranged damage ui related too ?
        HAS_RELIC_SLOT = 0x8,
        CAN_WEAR_MAIL = 0x10,
        CAN_WEAR_PLATE = 0x20,
        BIND_STARTING_AREA = 0x40,

    };

    enum CLASS_FLAG_BITS : int32_t {
        HAS_RELIC_SLOT_BIT_INDEX = 3,
    };

    int32_t m_ID;
    int32_t m_DamageBonusStat;
    int32_t m_DisplayPower;
    const char* m_petNameToken;
    const char* m_name_lang;
    const char* m_nameFemale;
    const char* m_nameMale;
    const char* m_filename;
    int32_t m_spellClassSet;
    int32_t m_flags;
    int32_t m_cinematicSequenceID;
    int32_t m_requiredExpansion;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\ChrClasses.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&ChrClassesRec::m_ID),
            &ChrClassesRec::m_DamageBonusStat,
            &ChrClassesRec::m_DisplayPower,
            &ChrClassesRec::m_petNameToken,
            Formats::Localised(&ChrClassesRec::m_name_lang),
            Formats::Localised(&ChrClassesRec::m_nameFemale),
            Formats::Localised(&ChrClassesRec::m_nameMale),
            &ChrClassesRec::m_filename,
            &ChrClassesRec::m_spellClassSet,
            &ChrClassesRec::m_flags,
            &ChrClassesRec::m_cinematicSequenceID,
            &ChrClassesRec::m_requiredExpansion);
    }
};
