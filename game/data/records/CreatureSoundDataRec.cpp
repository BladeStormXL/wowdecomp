#include "game/data/records/CreatureSoundDataRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

CreatureSoundDataRec::CreatureSoundDataRec() = default;

CreatureSoundDataRec::~CreatureSoundDataRec() = default;

const char* CreatureSoundDataRec::GetFilename() {
    return "DBFilesClient\\CreatureSoundData.dbc";
}

bool CreatureSoundDataRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &this->m_soundExertionID)
        | !SFileReadTyped(file, &this->m_soundExertionCriticalID)
        | !SFileReadTyped(file, &this->m_soundInjuryID)
        | !SFileReadTyped(file, &this->m_soundInjuryCriticalID)
        | !SFileReadTyped(file, &this->m_soundInjuryCrushingBlowID)
        | !SFileReadTyped(file, &this->m_soundDeathID)
        | !SFileReadTyped(file, &this->m_soundStunID)
        | !SFileReadTyped(file, &this->m_soundStandID)
        | !SFileReadTyped(file, &this->m_soundFootstepID)
        | !SFileReadTyped(file, &this->m_soundAggroID)
        | !SFileReadTyped(file, &this->m_soundWingFlapID)
        | !SFileReadTyped(file, &this->m_soundWingGlideID)
        | !SFileReadTyped(file, &this->m_soundAlertID)
        | !SFileReadTyped(file, &this->m_soundFidget)
        | !SFileReadTyped(file, &this->m_customAttack)
        | !SFileReadTyped(file, &this->m_NPCSoundID)
        | !SFileReadTyped(file, &this->m_loopSoundID)
        | !SFileReadTyped(file, &this->m_creatureImpactType)
        | !SFileReadTyped(file, &this->m_soundJumpStartID)
        | !SFileReadTyped(file, &this->m_soundJumpEndID)
        | !SFileReadTyped(file, &this->m_soundPetAttackID)
        | !SFileReadTyped(file, &this->m_soundPetOrderID)
        | !SFileReadTyped(file, &this->m_soundPetDismissID)
        | !SFileReadTyped(file, &this->m_fidgetDelaySeconds.l)
        | !SFileReadTyped(file, &this->m_fidgetDelaySeconds.h)
        | !SFileReadTyped(file, &this->m_birthSoundID)
        | !SFileReadTyped(file, &this->m_spellCastDirectedSoundID)
        | !SFileReadTyped(file, &this->m_submergeSoundID)
        | !SFileReadTyped(file, &this->m_submergedSoundID)
        | !SFileReadTyped(file, &this->m_creatureSoundDataIdpet)) {
        return false;
    }

    return true;
}
