#include "game/data/records/SpellItemEnchantmentConditionRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

SpellItemEnchantmentConditionRec::SpellItemEnchantmentConditionRec() = default;

SpellItemEnchantmentConditionRec::~SpellItemEnchantmentConditionRec() = default;

const char* SpellItemEnchantmentConditionRec::GetFilename() {
    return "DBFilesClient\\SpellItemEnchantmentCondition.dbc";
}

bool SpellItemEnchantmentConditionRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_ltOperandType)
        | !SFileReadTyped(file, &this->m_ltOperand)
        | !SFileReadTyped(file, &this->m_operator)
        | !SFileReadTyped(file, &this->m_rtOperandType)
        | !SFileReadTyped(file, &this->m_rtOperand)
        | !SFileReadTyped(file, &this->m_logic)) {
        return false;
    }

    return true;
}
