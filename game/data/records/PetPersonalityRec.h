#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// PetPersonality.dbc record IDs the client selects directly, named from their m_name.
enum PET_PERSONALITY_ID : int32_t {
    PET_PERSONALITY_ID_STANDARD = 1, // "Personality: Standard"
};

class PetPersonalityRec {
    public:
    int32_t m_id;
    const char* m_name;
    int32_t m_happinessThreshold [3];
    float m_happinessDamage [3];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\PetPersonality.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&PetPersonalityRec::m_id),
            Formats::Localised(&PetPersonalityRec::m_name),
            &PetPersonalityRec::m_happinessThreshold,
            &PetPersonalityRec::m_happinessDamage);
    }
};
