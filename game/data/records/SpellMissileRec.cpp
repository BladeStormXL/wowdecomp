#include "game/data/records/SpellMissileRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

SpellMissileRec::SpellMissileRec() = default;

SpellMissileRec::~SpellMissileRec() = default;

const char* SpellMissileRec::GetFilename() {
    return "DBFilesClient\\SpellMissile.dbc";
}

bool SpellMissileRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_flags)
        | !SFileReadTyped(file, &this->m_defaultPitchMin)
        | !SFileReadTyped(file, &this->m_defaultPitchMax)
        | !SFileReadTyped(file, &this->m_defaultSpeedMin)
        | !SFileReadTyped(file, &this->m_defaultSpeedMax)
        | !SFileReadTyped(file, &this->m_randomizeFacingMin)
        | !SFileReadTyped(file, &this->m_randomizeFacingMax)
        | !SFileReadTyped(file, &this->m_randomizePitchMin)
        | !SFileReadTyped(file, &this->m_randomizePitchMax)
        | !SFileReadTyped(file, &this->m_randomizeSpeedMin)
        | !SFileReadTyped(file, &this->m_randomizeSpeedMax)
        | !SFileReadTyped(file, &this->m_gravity)
        | !SFileReadTyped(file, &this->m_maxDuration)
        | !SFileReadTyped(file, &this->m_collisionRadius)) {
        return false;
    }

    return true;
}
