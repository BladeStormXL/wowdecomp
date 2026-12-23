#include "game/data/records/TalentRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

TalentRec::TalentRec() = default;

TalentRec::~TalentRec() = default;

const char* TalentRec::GetFilename() {
    return "DBFilesClient\\Talent.dbc";
}

bool TalentRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_tabID)
        | !SFileReadTyped(file, &this->m_tierID)
        | !SFileReadTyped(file, &this->m_columnIndex)
        | !SFileReadTyped(file, &this->m_spellRank)
        | !SFileReadTyped(file, &this->m_prereqTalent)
        | !SFileReadTyped(file, &this->m_prereqRank)
        | !SFileReadTyped(file, &this->m_flags)
        | !SFileReadTyped(file, &this->m_requiredSpellID)
        | !SFileReadTyped(file, &this->m_categoryMask)) {
        return false;
    }

    return true;
}
