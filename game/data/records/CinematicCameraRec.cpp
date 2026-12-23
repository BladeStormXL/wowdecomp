#include "game/data/records/CinematicCameraRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

CinematicCameraRec::CinematicCameraRec() = default;

CinematicCameraRec::~CinematicCameraRec() = default;

const char* CinematicCameraRec::GetFilename() {
    return "DBFilesClient\\CinematicCamera.dbc";
}

bool CinematicCameraRec::Read(SFileImpl* file, const char* stringBuffer) {
    uint32_t tempmodelIndices[1];

    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &tempmodelIndices[0])
        | !SFileReadTyped(file, &this->m_soundID)
        | !SFileReadTyped(file, &this->m_origin[0])
        | !SFileReadTyped(file, &this->m_origin[1])
        | !SFileReadTyped(file, &this->m_origin[2])
        | !SFileReadTyped(file, &this->m_originFacing)) {
        return false;
    }

    if (stringBuffer) {
        this->m_model = &stringBuffer[tempmodelIndices[0]];
    } else {
        this->m_model = "";
    }

    return true;
}
