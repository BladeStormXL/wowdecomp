#ifndef WOW_SOURCE_DB_REC_SPELLMISSILEMOTIONREC_H
#define WOW_SOURCE_DB_REC_SPELLMISSILEMOTIONREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class SpellMissileMotionRec {
    public:
    int32_t m_id;
    const char* m_name;
    const char* m_scriptBody;
    int32_t m_flags;
    int32_t m_missileCount;

    SpellMissileMotionRec();
    ~SpellMissileMotionRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 5;
    }

    static int32_t GetRowSize() {
        return 20;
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
