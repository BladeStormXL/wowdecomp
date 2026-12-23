#include "game/data/records/WorldMapContinentRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

WorldMapContinentRec::WorldMapContinentRec() = default;

WorldMapContinentRec::~WorldMapContinentRec() = default;

const char* WorldMapContinentRec::GetFilename() {
    return "DBFilesClient\\WorldMapContinent.dbc";
}

bool WorldMapContinentRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &this->m_mapID)
        | !SFileReadTyped(file, &this->m_leftBoundary)
        | !SFileReadTyped(file, &this->m_rightBoundary)
        | !SFileReadTyped(file, &this->m_topBoundary)
        | !SFileReadTyped(file, &this->m_bottomBoundary)
        | !SFileReadTyped(file, &this->m_continentOffset[0])
        | !SFileReadTyped(file, &this->m_continentOffset[1])
        | !SFileReadTyped(file, &this->m_scale)
        | !SFileReadTyped(file, &this->m_taxiMin[0])
        | !SFileReadTyped(file, &this->m_taxiMin[1])
        | !SFileReadTyped(file, &this->m_taxiMax[0])
        | !SFileReadTyped(file, &this->m_taxiMax[1])
        | !SFileReadTyped(file, &this->m_worldMapID)) {
        return false;
    }

    return true;
}
