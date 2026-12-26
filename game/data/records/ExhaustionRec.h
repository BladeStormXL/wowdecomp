#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Exhaustion.dbc record IDs, also the PLAYER_BYTES_2 rest state; named after
// each record's m_name (3 and 4 are both "XXXTired").
enum EXHAUSTION_ID : int32_t {
    EXHAUSTION_RESTED          = 1,
    EXHAUSTION_NORMAL          = 2,
    EXHAUSTION_TIRED           = 3,
    EXHAUSTION_TIRED_4         = 4,
    EXHAUSTION_EXHAUSTED       = 5,
    EXHAUSTION_REFER_A_FRIEND  = 6,
    NUM_EXHAUSTION_STATES      = 7,
};

class ExhaustionRec {
    public:
    int32_t m_id;
    int32_t m_xp;
    float m_factor;
    float m_outdoorHours;
    float m_innHours;
    const char* m_name;
    float m_threshold;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\Exhaustion.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&ExhaustionRec::m_id),
            &ExhaustionRec::m_xp,
            &ExhaustionRec::m_factor,
            &ExhaustionRec::m_outdoorHours,
            &ExhaustionRec::m_innHours,
            Formats::Localised(&ExhaustionRec::m_name),
            &ExhaustionRec::m_threshold);
    }
};
