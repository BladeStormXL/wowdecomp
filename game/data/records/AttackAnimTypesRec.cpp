#include "game/data/records/AttackAnimTypesRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

AttackAnimTypesRec::AttackAnimTypesRec() = default;

AttackAnimTypesRec::~AttackAnimTypesRec() = default;

const char* AttackAnimTypesRec::GetFilename() {
    return "DBFilesClient\\AttackAnimTypes.dbc";
}

bool AttackAnimTypesRec::Read(SFileImpl* file, const char* stringBuffer) {
    uint32_t tempAnimNameIndices[1];

    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &tempAnimNameIndices[0])) {
        return false;
    }

    if (stringBuffer) {
        this->m_AnimName = &stringBuffer[tempAnimNameIndices[0]];
    } else {
        this->m_AnimName = "";
    }

    return true;
}
