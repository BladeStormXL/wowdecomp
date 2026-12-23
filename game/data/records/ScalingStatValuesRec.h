#ifndef WOW_SOURCE_DB_REC_SCALINGSTATVALUESREC_H
#define WOW_SOURCE_DB_REC_SCALINGSTATVALUESREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class ScalingStatValuesRec {
    public:
    int32_t m_id;
    int32_t m_charlevel;
    int32_t m_shoulderBudget;
    int32_t m_trinketBudget;
    int32_t m_weaponBudget1h;
    int32_t m_rangedBudget;
    int32_t m_clothShoulderArmor;
    int32_t m_leatherShoulderArmor;
    int32_t m_mailShoulderArmor;
    int32_t m_plateShoulderArmor;
    int32_t m_weaponDps1h;
    int32_t m_weaponDps2h;
    int32_t m_spellcasterDps1h;
    int32_t m_spellcasterDps2h;
    int32_t m_rangedDps;
    int32_t m_wandDps;
    int32_t m_spellPower;
    int32_t m_primaryBudget;
    int32_t m_tertiaryBudget;
    int32_t m_clothCloakArmor;
    int32_t m_clothChestArmor;
    int32_t m_leatherChestArmor;
    int32_t m_mailChestArmor;
    int32_t m_plateChestArmor;

    ScalingStatValuesRec();
    ~ScalingStatValuesRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 24;
    }

    static int32_t GetRowSize() {
        return 96;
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
