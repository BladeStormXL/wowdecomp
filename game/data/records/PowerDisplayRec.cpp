#include "game/data/records/PowerDisplayRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

PowerDisplayRec::PowerDisplayRec() = default;

PowerDisplayRec::~PowerDisplayRec() = default;

const char* PowerDisplayRec::GetFilename() {
    return "DBFilesClient\\PowerDisplay.dbc";
}

bool PowerDisplayRec::Read(SFileImpl* file, const char* stringBuffer) {
    uint32_t tempglobalStringBaseTagIndices[1];

    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_actualType)
        | !SFileReadTyped(file, &tempglobalStringBaseTagIndices[0])
        | !SFileReadTyped(file, &this->m_red)
        | !SFileReadTyped(file, &this->m_green)
        | !SFileReadTyped(file, &this->m_blue)) {
        return false;
    }

    if (stringBuffer) {
        this->m_globalStringBaseTag = &stringBuffer[tempglobalStringBaseTagIndices[0]];
    } else {
        this->m_globalStringBaseTag = "";
    }

    return true;
}
