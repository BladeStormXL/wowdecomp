#ifndef WOW_SOURCE_DB_REC_EXHAUSTIONREC_H
#define WOW_SOURCE_DB_REC_EXHAUSTIONREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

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

    ExhaustionRec();
    ~ExhaustionRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 23;
    }

    static int32_t GetRowSize() {
        return 92;
    }

    static bool NeedIDAssigned() {
        return false;
    }

    int32_t GetID() const {
        return this->m_id;
    }

    void SetID(int32_t id) {
        STORM_ASSERT(0);
    }
};

#endif
