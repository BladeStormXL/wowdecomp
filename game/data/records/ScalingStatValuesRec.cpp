#include "game/data/records/ScalingStatValuesRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

ScalingStatValuesRec::ScalingStatValuesRec() = default;

ScalingStatValuesRec::~ScalingStatValuesRec() = default;

const char* ScalingStatValuesRec::GetFilename() {
    return "DBFilesClient\\ScalingStatValues.dbc";
}

bool ScalingStatValuesRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_charlevel)
        | !SFileReadTyped(file, &this->m_shoulderBudget)
        | !SFileReadTyped(file, &this->m_trinketBudget)
        | !SFileReadTyped(file, &this->m_weaponBudget1h)
        | !SFileReadTyped(file, &this->m_rangedBudget)
        | !SFileReadTyped(file, &this->m_clothShoulderArmor)
        | !SFileReadTyped(file, &this->m_leatherShoulderArmor)
        | !SFileReadTyped(file, &this->m_mailShoulderArmor)
        | !SFileReadTyped(file, &this->m_plateShoulderArmor)
        | !SFileReadTyped(file, &this->m_weaponDps1h)
        | !SFileReadTyped(file, &this->m_weaponDps2h)
        | !SFileReadTyped(file, &this->m_spellcasterDps1h)
        | !SFileReadTyped(file, &this->m_spellcasterDps2h)
        | !SFileReadTyped(file, &this->m_rangedDps)
        | !SFileReadTyped(file, &this->m_wandDps)
        | !SFileReadTyped(file, &this->m_spellPower)
        | !SFileReadTyped(file, &this->m_primaryBudget)
        | !SFileReadTyped(file, &this->m_tertiaryBudget)
        | !SFileReadTyped(file, &this->m_clothCloakArmor)
        | !SFileReadTyped(file, &this->m_clothChestArmor)
        | !SFileReadTyped(file, &this->m_leatherChestArmor)
        | !SFileReadTyped(file, &this->m_mailChestArmor)
        | !SFileReadTyped(file, &this->m_plateChestArmor)) {
        return false;
    }

    return true;
}
