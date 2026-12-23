#include "game/data/records/GameObjectDisplayInfoRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

GameObjectDisplayInfoRec::GameObjectDisplayInfoRec() = default;

GameObjectDisplayInfoRec::~GameObjectDisplayInfoRec() = default;

const char* GameObjectDisplayInfoRec::GetFilename() {
    return "DBFilesClient\\GameObjectDisplayInfo.dbc";
}

bool GameObjectDisplayInfoRec::Read(SFileImpl* file, const char* stringBuffer) {
    uint32_t tempmodelNameIndices[1];

    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &tempmodelNameIndices[0])
        | !SFileReadTyped(file, &this->m_Sound)
        | !SFileReadTyped(file, &this->m_geoBoxMin[0])
        | !SFileReadTyped(file, &this->m_geoBoxMin[1])
        | !SFileReadTyped(file, &this->m_geoBoxMin[2])
        | !SFileReadTyped(file, &this->m_geoBoxMax[0])
        | !SFileReadTyped(file, &this->m_geoBoxMax[1])
        | !SFileReadTyped(file, &this->m_geoBoxMax[2])
        | !SFileReadTyped(file, &this->m_objectEffectPackageID)) {
        return false;
    }

    if (stringBuffer) {
        this->m_modelName = &stringBuffer[tempmodelNameIndices[0]];
    } else {
        this->m_modelName = "";
    }

    return true;
}
