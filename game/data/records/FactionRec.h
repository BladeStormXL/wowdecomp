#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Race/class reputation entries of a Faction.dbc record.
constexpr int32_t NUM_FACTION_REPUTATION_ENTRIES = 4;

class FactionRec {
    public:
    int32_t m_ID;
    int32_t m_reputationIndex;
    int32_t m_reputationRaceMask [NUM_FACTION_REPUTATION_ENTRIES];
    int32_t m_reputationClassMask [NUM_FACTION_REPUTATION_ENTRIES];
    int32_t m_reputationBase [NUM_FACTION_REPUTATION_ENTRIES];
    int32_t m_reputationFlags [NUM_FACTION_REPUTATION_ENTRIES]; // FACTION_FLAGS
    int32_t m_parentFactionID;
    float m_parentFactionMod [2];
    int32_t m_parentFactionCap [2];
    const char* m_name_lang;
    const char* m_description;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\Faction.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&FactionRec::m_ID),
            &FactionRec::m_reputationIndex,
            &FactionRec::m_reputationRaceMask,
            &FactionRec::m_reputationClassMask,
            &FactionRec::m_reputationBase,
            &FactionRec::m_reputationFlags,
            &FactionRec::m_parentFactionID,
            &FactionRec::m_parentFactionMod,
            &FactionRec::m_parentFactionCap,
            Formats::Localised(&FactionRec::m_name_lang),
            Formats::Localised(&FactionRec::m_description));
    }
};
