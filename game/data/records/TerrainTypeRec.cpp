#include "game/data/records/TerrainTypeRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

TerrainTypeRec::TerrainTypeRec() = default;

TerrainTypeRec::~TerrainTypeRec() = default;

const char* TerrainTypeRec::GetFilename() {
    return "DBFilesClient\\TerrainType.dbc";
}

bool TerrainTypeRec::Read(SFileImpl* file, const char* stringBuffer) {
    uint32_t tempTerrainDescIndices[1];

    if (!SFileReadTyped(file, &this->m_TerrainID)
        | !SFileReadTyped(file, &tempTerrainDescIndices[0])
        | !SFileReadTyped(file, &this->m_FootstepSprayRun)
        | !SFileReadTyped(file, &this->m_FootstepSprayWalk)
        | !SFileReadTyped(file, &this->m_SoundID)
        | !SFileReadTyped(file, &this->m_flags)) {
        return false;
    }

    if (stringBuffer) {
        this->m_TerrainDesc = &stringBuffer[tempTerrainDescIndices[0]];
    } else {
        this->m_TerrainDesc = "";
    }

    return true;
}
