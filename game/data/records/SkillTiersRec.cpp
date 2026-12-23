#include "game/data/records/SkillTiersRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

SkillTiersRec::SkillTiersRec() = default;

SkillTiersRec::~SkillTiersRec() = default;

const char* SkillTiersRec::GetFilename() {
    return "DBFilesClient\\SkillTiers.dbc";
}

bool SkillTiersRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_cost)
        | !SFileReadTyped(file, &this->m_value)) {
        return false;
    }

    return true;
}
