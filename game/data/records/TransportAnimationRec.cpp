#include "game/data/records/TransportAnimationRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

TransportAnimationRec::TransportAnimationRec() = default;

TransportAnimationRec::~TransportAnimationRec() = default;

const char* TransportAnimationRec::GetFilename() {
    return "DBFilesClient\\TransportAnimation.dbc";
}

bool TransportAnimationRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &this->m_TransportID)
        | !SFileReadTyped(file, &this->m_TimeIndex)
        | !SFileReadTyped(file, &this->m_pos[0])
        | !SFileReadTyped(file, &this->m_pos[1])
        | !SFileReadTyped(file, &this->m_pos[2])
        | !SFileReadTyped(file, &this->m_sequenceID)) {
        return false;
    }

    return true;
}
