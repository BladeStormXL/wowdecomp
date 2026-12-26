#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// NPC item displays of a CreatureDisplayInfoExtra.dbc record.
constexpr int32_t NUM_CREATURE_DISPLAY_EXTRA_ITEMS = 11;

class CreatureDisplayInfoExtraRec {
    public:
    enum EXTRA_FLAGS : int32_t {
        HAS_BAKED_TEXTURE = 0x1, // for players
    };

    int32_t m_ID;
    int32_t m_DisplayRaceID;
    int32_t m_DisplaySexID;
    int32_t m_SkinID;
    int32_t m_FaceID;
    int32_t m_HairStyleID;
    int32_t m_HairColorID;
    int32_t m_FacialHairID;
    int32_t m_NPCItemDisplay [NUM_CREATURE_DISPLAY_EXTRA_ITEMS];
    int32_t m_flags;
    const char* m_BakeName;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\CreatureDisplayInfoExtra.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&CreatureDisplayInfoExtraRec::m_ID),
            &CreatureDisplayInfoExtraRec::m_DisplayRaceID,
            &CreatureDisplayInfoExtraRec::m_DisplaySexID,
            &CreatureDisplayInfoExtraRec::m_SkinID,
            &CreatureDisplayInfoExtraRec::m_FaceID,
            &CreatureDisplayInfoExtraRec::m_HairStyleID,
            &CreatureDisplayInfoExtraRec::m_HairColorID,
            &CreatureDisplayInfoExtraRec::m_FacialHairID,
            &CreatureDisplayInfoExtraRec::m_NPCItemDisplay,
            &CreatureDisplayInfoExtraRec::m_flags,
            &CreatureDisplayInfoExtraRec::m_BakeName);
    }
};
