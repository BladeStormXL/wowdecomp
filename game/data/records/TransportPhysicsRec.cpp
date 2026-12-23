#include "game/data/records/TransportPhysicsRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

TransportPhysicsRec::TransportPhysicsRec() = default;

TransportPhysicsRec::~TransportPhysicsRec() = default;

const char* TransportPhysicsRec::GetFilename() {
    return "DBFilesClient\\TransportPhysics.dbc";
}

bool TransportPhysicsRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_waveAmp)
        | !SFileReadTyped(file, &this->m_waveTimeScale)
        | !SFileReadTyped(file, &this->m_rollAmp)
        | !SFileReadTyped(file, &this->m_rollTimeScale)
        | !SFileReadTyped(file, &this->m_pitchAmp)
        | !SFileReadTyped(file, &this->m_pitchTimeScale)
        | !SFileReadTyped(file, &this->m_maxBank)
        | !SFileReadTyped(file, &this->m_maxBankTurnSpeed)
        | !SFileReadTyped(file, &this->m_speedDampThresh)
        | !SFileReadTyped(file, &this->m_speedDamp)) {
        return false;
    }

    return true;
}
