#ifndef WOW_SOURCE_DB_REC_SPELLRANGEREC_H
#define WOW_SOURCE_DB_REC_SPELLRANGEREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

enum SPELL_RANGE_FLAGS : int32_t {
    SPELL_RANGE_FLAG_MELEE = 0x1,
    SPELL_RANGE_FLAG_RANGED = 0x2,
};

class SpellRangeRec {
    public:
    int32_t m_ID;
    float m_rangeMin [2];
    float m_rangeMax [2];
    int32_t m_flags;
    const char* m_displayName_lang;
    const char* m_displayNameShort_lang;

    SpellRangeRec();
    ~SpellRangeRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 40;
    }

    static int32_t GetRowSize() {
        return 160;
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
