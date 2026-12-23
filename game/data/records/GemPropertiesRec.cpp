#include "game/data/records/GemPropertiesRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

GemPropertiesRec::GemPropertiesRec() {
}

GemPropertiesRec::~GemPropertiesRec() {
}

const char* GemPropertiesRec::GetFilename() {
    return "DBFilesClient\\GemProperties.dbc";
}

bool GemPropertiesRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_enchantID)
        | !SFileReadTyped(file, &this->m_maxcountInv)
        | !SFileReadTyped(file, &this->m_maxcountItem)
        | !SFileReadTyped(file, &this->m_type)) {
        return false;
    }

    return true;
}
