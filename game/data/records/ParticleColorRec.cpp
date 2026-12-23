#include "game/data/records/ParticleColorRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

ParticleColorRec::ParticleColorRec() = default;

ParticleColorRec::~ParticleColorRec() = default;

const char* ParticleColorRec::GetFilename() {
    return "DBFilesClient\\ParticleColor.dbc";
}

bool ParticleColorRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_start)
        | !SFileReadTyped(file, &this->m_mid)
        | !SFileReadTyped(file, &this->m_end)) {
        return false;
    }

    return true;
}
