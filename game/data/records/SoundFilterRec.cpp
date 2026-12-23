#include "game/data/records/SoundFilterRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

SoundFilterRec::SoundFilterRec() = default;

SoundFilterRec::~SoundFilterRec() = default;

const char* SoundFilterRec::GetFilename() {
    return "DBFilesClient\\SoundFilter.dbc";
}

bool SoundFilterRec::Read(SFileImpl* file, const char* stringBuffer) {
    uint32_t tempnameIndices[1];

    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &tempnameIndices[0])) {
        return false;
    }

    if (stringBuffer) {
        this->m_name = &stringBuffer[tempnameIndices[0]];
    } else {
        this->m_name = "";
    }

    return true;
}
