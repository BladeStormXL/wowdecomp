#include "game/data/records/LightRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

LightRec::LightRec() = default;

LightRec::~LightRec() = default;

const char* LightRec::GetFilename() {
    return "DBFilesClient\\Light.dbc";
}

bool LightRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_continentID)
        | !SFileReadTyped(file, &this->m_gameCoords[0])
        | !SFileReadTyped(file, &this->m_gameCoords[1])
        | !SFileReadTyped(file, &this->m_gameCoords[2])
        | !SFileReadTyped(file, &this->m_gameFalloff.l)
        | !SFileReadTyped(file, &this->m_gameFalloff.h)
        | !SFileReadTyped(file, &this->m_lightParamsID)) {
        return false;
    }

    return true;
}
