#include "game/data/records/CameraShakesRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

CameraShakesRec::CameraShakesRec() = default;

CameraShakesRec::~CameraShakesRec() = default;

const char* CameraShakesRec::GetFilename() {
    return "DBFilesClient\\CameraShakes.dbc";
}

bool CameraShakesRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &this->m_shakeType)
        | !SFileReadTyped(file, &this->m_direction)
        | !SFileReadTyped(file, &this->m_amplitude)
        | !SFileReadTyped(file, &this->m_frequency)
        | !SFileReadTyped(file, &this->m_duration)
        | !SFileReadTyped(file, &this->m_phase)
        | !SFileReadTyped(file, &this->m_coefficient)) {
        return false;
    }

    return true;
}
