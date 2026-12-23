#include "game/data/records/SkillCostsDataRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

SkillCostsDataRec::SkillCostsDataRec() = default;

SkillCostsDataRec::~SkillCostsDataRec() = default;

const char* SkillCostsDataRec::GetFilename() {
    return "DBFilesClient\\SkillCostsData.dbc";
}

bool SkillCostsDataRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_skillCostsID)
        | !SFileReadTyped(file, &this->m_cost)) {
        return false;
    }

    return true;
}
