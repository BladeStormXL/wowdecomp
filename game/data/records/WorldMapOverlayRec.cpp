#include "game/data/records/WorldMapOverlayRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

WorldMapOverlayRec::WorldMapOverlayRec() = default;

WorldMapOverlayRec::~WorldMapOverlayRec() = default;

const char* WorldMapOverlayRec::GetFilename() {
    return "DBFilesClient\\WorldMapOverlay.dbc";
}

bool WorldMapOverlayRec::Read(SFileImpl* file, const char* stringBuffer) {
    uint32_t temptextureNameIndices[1];

    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_mapAreaID)
        | !SFileReadTyped(file, &this->m_areaID)
        | !SFileReadTyped(file, &this->m_mapPointX)
        | !SFileReadTyped(file, &this->m_mapPointY)
        | !SFileReadTyped(file, &temptextureNameIndices[0])
        | !SFileReadTyped(file, &this->m_textureWidth)
        | !SFileReadTyped(file, &this->m_textureHeight)
        | !SFileReadTyped(file, &this->m_offsetX)
        | !SFileReadTyped(file, &this->m_offsetY)
        | !SFileReadTyped(file, &this->m_hitRectTop)
        | !SFileReadTyped(file, &this->m_hitRectLeft)
        | !SFileReadTyped(file, &this->m_hitRectBottom)
        | !SFileReadTyped(file, &this->m_hitRectRight)) {
        return false;
    }

    if (stringBuffer) {
        this->m_textureName = &stringBuffer[temptextureNameIndices[0]];
    } else {
        this->m_textureName = "";
    }

    return true;
}
