#include "game/data/records/WeaponImpactSoundsRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

WeaponImpactSoundsRec::WeaponImpactSoundsRec() = default;

WeaponImpactSoundsRec::~WeaponImpactSoundsRec() = default;

const char* WeaponImpactSoundsRec::GetFilename() {
    return "DBFilesClient\\WeaponImpactSounds.dbc";
}

bool WeaponImpactSoundsRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &this->m_WeaponSubClassID)
        | !SFileReadTyped(file, &this->m_ParrySoundType)
        | !SFileReadTyped(file, &this->m_impactSoundID)
        | !SFileReadTyped(file, &this->m_critImpactSoundID)) {
        return false;
    }

    return true;
}
