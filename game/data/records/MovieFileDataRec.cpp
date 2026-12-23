#include "game/data/records/MovieFileDataRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

MovieFileDataRec::MovieFileDataRec() = default;

MovieFileDataRec::~MovieFileDataRec() = default;

const char* MovieFileDataRec::GetFilename() {
    return "DBFilesClient\\MovieFileData.dbc";
}

bool MovieFileDataRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_resolution)) {
        return false;
    }

    return true;
}
