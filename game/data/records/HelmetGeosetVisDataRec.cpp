#include "game/data/records/HelmetGeosetVisDataRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

HelmetGeosetVisDataRec::HelmetGeosetVisDataRec() = default;

HelmetGeosetVisDataRec::~HelmetGeosetVisDataRec() = default;

const char* HelmetGeosetVisDataRec::GetFilename() {
    return "DBFilesClient\\HelmetGeosetVisData.dbc";
}

bool HelmetGeosetVisDataRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &this->m_hideGeoset)) {
        return false;
    }

    return true;
}
