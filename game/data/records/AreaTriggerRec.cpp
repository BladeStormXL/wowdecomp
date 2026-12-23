#include "game/data/records/AreaTriggerRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

AreaTriggerRec::AreaTriggerRec() = default;

AreaTriggerRec::~AreaTriggerRec() = default;

const char* AreaTriggerRec::GetFilename() {
    return "DBFilesClient\\AreaTrigger.dbc";
}

bool AreaTriggerRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &this->m_ContinentID)
        | !SFileReadTyped(file, &this->m_pos[0])
        | !SFileReadTyped(file, &this->m_pos[1])
        | !SFileReadTyped(file, &this->m_pos[2])
        | !SFileReadTyped(file, &this->m_radius)
        | !SFileReadTyped(file, &this->m_boxLength)
        | !SFileReadTyped(file, &this->m_boxWidth)
        | !SFileReadTyped(file, &this->m_boxHeight)
        | !SFileReadTyped(file, &this->m_boxYaw)) {
        return false;
    }

    return true;
}
