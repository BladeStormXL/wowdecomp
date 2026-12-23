#include "game/data/records/SummonPropertiesRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

SummonPropertiesRec::SummonPropertiesRec() = default;

SummonPropertiesRec::~SummonPropertiesRec() = default;

const char* SummonPropertiesRec::GetFilename() {
    return "DBFilesClient\\SummonProperties.dbc";
}

bool SummonPropertiesRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_control)
        | !SFileReadTyped(file, &this->m_faction)
        | !SFileReadTyped(file, &this->m_title)
        | !SFileReadTyped(file, &this->m_slot)
        | !SFileReadTyped(file, &this->m_flags)) {
        return false;
    }

    return true;
}
