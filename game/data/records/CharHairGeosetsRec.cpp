#include "game/data/records/CharHairGeosetsRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

CharHairGeosetsRec::CharHairGeosetsRec() = default;

CharHairGeosetsRec::~CharHairGeosetsRec() = default;

const char* CharHairGeosetsRec::GetFilename() {
    return "DBFilesClient\\CharHairGeosets.dbc";
}

bool CharHairGeosetsRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &this->m_raceID)
        | !SFileReadTyped(file, &this->m_sexID)
        | !SFileReadTyped(file, &this->m_VariationID)
        | !SFileReadTyped(file, &this->m_GeosetID)
        | !SFileReadTyped(file, &this->m_Showscalp)) {
        return false;
    }

    return true;
}
