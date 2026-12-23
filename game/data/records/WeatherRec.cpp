#include "game/data/records/WeatherRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

WeatherRec::WeatherRec() = default;

WeatherRec::~WeatherRec() = default;

const char* WeatherRec::GetFilename() {
    return "DBFilesClient\\Weather.dbc";
}

bool WeatherRec::Read(SFileImpl* file, const char* stringBuffer) {
    uint32_t tempeffectTextureIndices[1];

    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_ambienceID)
        | !SFileReadTyped(file, &this->m_effectType)
        | !SFileReadTyped(file, &this->m_transitionSkyBox)
        | !SFileReadTyped(file, &this->m_effectColor)
        | !SFileReadTyped(file, &tempeffectTextureIndices[0])) {
        return false;
    }

    if (stringBuffer) {
        this->m_effectTexture = &stringBuffer[tempeffectTextureIndices[0]];
    } else {
        this->m_effectTexture = "";
    }

    return true;
}
