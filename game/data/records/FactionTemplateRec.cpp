#include "game/data/records/FactionTemplateRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

FactionTemplateRec::FactionTemplateRec() = default;

FactionTemplateRec::~FactionTemplateRec() = default;

const char* FactionTemplateRec::GetFilename() {
    return "DBFilesClient\\FactionTemplate.dbc";
}

bool FactionTemplateRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &this->m_faction)
        | !SFileReadTyped(file, &this->m_flags)
        | !SFileReadTyped(file, &this->m_factionGroup)
        | !SFileReadTyped(file, &this->m_friendGroup)
        | !SFileReadTyped(file, &this->m_enemyGroup)
        | !SFileReadTyped(file, &this->m_enemies)
        | !SFileReadTyped(file, &this->m_friend)) {
        return false;
    }

    return true;
}
