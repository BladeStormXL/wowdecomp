#include "game/data/records/TerrainTypeSoundsRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

TerrainTypeSoundsRec::TerrainTypeSoundsRec() {
}

TerrainTypeSoundsRec::~TerrainTypeSoundsRec() {
}

const char* TerrainTypeSoundsRec::GetFilename() {
    return "DBFilesClient\\TerrainTypeSounds.dbc";
}

bool TerrainTypeSoundsRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_ID)) {
        return false;
    }

    return true;
}
