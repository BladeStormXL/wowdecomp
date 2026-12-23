#include "game/data/records/MovieRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

MovieRec::MovieRec() = default;

MovieRec::~MovieRec() = default;

const char* MovieRec::GetFilename() {
    return "DBFilesClient\\Movie.dbc";
}

bool MovieRec::Read(SFileImpl* file, const char* stringBuffer) {
    uint32_t tempfilenameIndices[1];

    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &tempfilenameIndices[0])
        | !SFileReadTyped(file, &this->m_volume)) {
        return false;
    }

    if (stringBuffer) {
        this->m_filename = &stringBuffer[tempfilenameIndices[0]];
    } else {
        this->m_filename = "";
    }

    return true;
}
