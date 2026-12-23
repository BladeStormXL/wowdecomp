#include "game/data/records/SoundFilterElemRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

SoundFilterElemRec::SoundFilterElemRec() = default;

SoundFilterElemRec::~SoundFilterElemRec() = default;

const char* SoundFilterElemRec::GetFilename() {
    return "DBFilesClient\\SoundFilterElem.dbc";
}

bool SoundFilterElemRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_soundFilterID)
        | !SFileReadTyped(file, &this->m_orderIndex)
        | !SFileReadTyped(file, &this->m_filterType)
        | !SFileReadTyped(file, &this->m_params)) {
        return false;
    }

    return true;
}
