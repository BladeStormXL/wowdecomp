#include "game/data/records/SpellEffectCameraShakesRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

SpellEffectCameraShakesRec::SpellEffectCameraShakesRec() = default;

SpellEffectCameraShakesRec::~SpellEffectCameraShakesRec() = default;

const char* SpellEffectCameraShakesRec::GetFilename() {
    return "DBFilesClient\\SpellEffectCameraShakes.dbc";
}

bool SpellEffectCameraShakesRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &this->m_CameraShake)) {
        return false;
    }

    return true;
}
