#ifndef WOW_SOURCE_DB_REC_SKILLLINEABILITYREC_H
#define WOW_SOURCE_DB_REC_SKILLLINEABILITYREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class SkillLineAbilityRec {
    public:
    int32_t m_ID;
    int32_t m_skillLine;
    int32_t m_spell;
    int32_t m_raceMask;
    int32_t m_classMask;
    int32_t m_excludeRace;
    int32_t m_excludeClass;
    int32_t m_minSkillLineRank;
    int32_t m_supercededBySpell;
    int32_t m_acquireMethod;
    int32_t m_trivialSkillLineRankHigh;
    int32_t m_trivialSkillLineRankLow;
    int32_t m_characterPoints [2];

    SkillLineAbilityRec();
    ~SkillLineAbilityRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 14;
    }

    static int32_t GetRowSize() {
        return 56;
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
