#include "game/data/records/SkillLineAbilityRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

SkillLineAbilityRec::SkillLineAbilityRec() = default;

SkillLineAbilityRec::~SkillLineAbilityRec() = default;

const char* SkillLineAbilityRec::GetFilename() {
    return "DBFilesClient\\SkillLineAbility.dbc";
}

bool SkillLineAbilityRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &this->m_skillLine)
        | !SFileReadTyped(file, &this->m_spell)
        | !SFileReadTyped(file, &this->m_raceMask)
        | !SFileReadTyped(file, &this->m_classMask)
        | !SFileReadTyped(file, &this->m_excludeRace)
        | !SFileReadTyped(file, &this->m_excludeClass)
        | !SFileReadTyped(file, &this->m_minSkillLineRank)
        | !SFileReadTyped(file, &this->m_supercededBySpell)
        | !SFileReadTyped(file, &this->m_acquireMethod)
        | !SFileReadTyped(file, &this->m_trivialSkillLineRankHigh)
        | !SFileReadTyped(file, &this->m_trivialSkillLineRankLow)
        | !SFileReadTyped(file, &this->m_characterPoints)) {
        return false;
    }

    return true;
}
