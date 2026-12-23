#ifndef WOW_SOURCE_DB_REC_TALENTREC_H
#define WOW_SOURCE_DB_REC_TALENTREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

// Inferred names: array lengths of TalentRec::m_spellRank and m_prereqTalent/m_prereqRank.
constexpr int32_t MAX_TALENT_RANKS = 9;
constexpr int32_t MAX_TALENT_PREREQS = 3;

// Talent.dbc flags tested by the client.
enum TALENT_FLAGS : int32_t {
    TALENT_FLAG_NONE        = 0x00000000,
    // GetTalentInfo isExceptional.
    TALENT_FLAG_EXCEPTIONAL = 0x00000001,
};

class TalentRec {
    public:
    int32_t m_id;
    int32_t m_tabID;
    int32_t m_tierID;
    int32_t m_columnIndex;
    int32_t m_spellRank [MAX_TALENT_RANKS];
    int32_t m_prereqTalent [MAX_TALENT_PREREQS];
    int32_t m_prereqRank [MAX_TALENT_PREREQS];
    int32_t m_flags; // TALENT_FLAGS
    int32_t m_requiredSpellID;
    int32_t m_categoryMask [2];

    TalentRec();
    ~TalentRec();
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
