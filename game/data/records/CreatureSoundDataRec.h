#ifndef WOW_SOURCE_DB_REC_CREATURESOUNDDATAREC_H
#define WOW_SOURCE_DB_REC_CREATURESOUNDDATAREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"
#include "engine/math/CRange.h"

class SFileImpl;

// Inferred name: custom attack sounds of a CreatureSoundData.dbc record.
constexpr int32_t NUM_CREATURE_SOUND_CUSTOM_ATTACKS = 4;

// Inferred name: fidget sounds of a CreatureSoundData.dbc record.
constexpr int32_t NUM_CREATURE_SOUND_FIDGETS = 5;

class CreatureSoundDataRec {
    public:
    int32_t m_ID;
    int32_t m_soundExertionID;
    int32_t m_soundExertionCriticalID;
    int32_t m_soundInjuryID;
    int32_t m_soundInjuryCriticalID;
    int32_t m_soundInjuryCrushingBlowID;
    int32_t m_soundDeathID;
    int32_t m_soundStunID;
    int32_t m_soundStandID;
    int32_t m_soundFootstepID;
    int32_t m_soundAggroID;
    int32_t m_soundWingFlapID;
    int32_t m_soundWingGlideID;
    int32_t m_soundAlertID;
    int32_t m_soundFidget [NUM_CREATURE_SOUND_FIDGETS];
    int32_t m_customAttack [NUM_CREATURE_SOUND_CUSTOM_ATTACKS];
    int32_t m_NPCSoundID;
    int32_t m_loopSoundID;
    int32_t m_creatureImpactType;
    int32_t m_soundJumpStartID;
    int32_t m_soundJumpEndID;
    int32_t m_soundPetAttackID;
    int32_t m_soundPetOrderID;
    int32_t m_soundPetDismissID;
    CRange m_fidgetDelaySeconds;
    int32_t m_birthSoundID;
    int32_t m_spellCastDirectedSoundID;
    int32_t m_submergeSoundID;
    int32_t m_submergedSoundID;
    int32_t m_creatureSoundDataIdpet;

    CreatureSoundDataRec();
    ~CreatureSoundDataRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 38;
    }

    static int32_t GetRowSize() {
        return 152;
    }

    static bool NeedIDAssigned() {
        return false;
    }

    int32_t GetID() const {
        return this->m_ID;
    }

    void SetID(int32_t id) {
        STORM_ASSERT(0);
    }
};

#endif
