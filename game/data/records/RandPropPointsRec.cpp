#include "game/data/records/RandPropPointsRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

RandPropPointsRec::RandPropPointsRec() = default;

RandPropPointsRec::~RandPropPointsRec() = default;

const char* RandPropPointsRec::GetFilename() {
    return "DBFilesClient\\RandPropPoints.dbc";
}

bool RandPropPointsRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_epic)
        | !SFileReadTyped(file, &this->m_superior)
        | !SFileReadTyped(file, &this->m_good)) {
        return false;
    }

    return true;
}
