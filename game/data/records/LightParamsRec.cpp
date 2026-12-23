#include "game/data/records/LightParamsRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

LightParamsRec::LightParamsRec() = default;

LightParamsRec::~LightParamsRec() = default;

const char* LightParamsRec::GetFilename() {
    return "DBFilesClient\\LightParams.dbc";
}

bool LightParamsRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_highlightSky)
        | !SFileReadTyped(file, &this->m_lightSkyboxID)
        | !SFileReadTyped(file, &this->m_cloudTypeID)
        | !SFileReadTyped(file, &this->m_glow)
        | !SFileReadTyped(file, &this->m_waterShallowAlpha)
        | !SFileReadTyped(file, &this->m_waterDeepAlpha)
        | !SFileReadTyped(file, &this->m_oceanShallowAlpha)
        | !SFileReadTyped(file, &this->m_oceanDeepAlpha)) {
        return false;
    }

    return true;
}
