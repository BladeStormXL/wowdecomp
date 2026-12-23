#include "game/data/records/MovieVariationRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

MovieVariationRec::MovieVariationRec() = default;

MovieVariationRec::~MovieVariationRec() = default;

const char* MovieVariationRec::GetFilename() {
    return "DBFilesClient\\MovieVariation.dbc";
}

bool MovieVariationRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_movieID)
        | !SFileReadTyped(file, &this->m_fileDataID)) {
        return false;
    }

    return true;
}
