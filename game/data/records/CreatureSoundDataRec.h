#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"
#include "engine/math/CRange.h"

// Custom attack sounds of a CreatureSoundData.dbc record.
constexpr int32_t NUM_CREATURE_SOUND_CUSTOM_ATTACKS = 4;

// Fidget sounds of a CreatureSoundData.dbc record.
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

    static constexpr const char* STOCK_FILE = "DBFilesClient\\CreatureSoundData.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&CreatureSoundDataRec::m_ID),
            &CreatureSoundDataRec::m_soundExertionID,
            &CreatureSoundDataRec::m_soundExertionCriticalID,
            &CreatureSoundDataRec::m_soundInjuryID,
            &CreatureSoundDataRec::m_soundInjuryCriticalID,
            &CreatureSoundDataRec::m_soundInjuryCrushingBlowID,
            &CreatureSoundDataRec::m_soundDeathID,
            &CreatureSoundDataRec::m_soundStunID,
            &CreatureSoundDataRec::m_soundStandID,
            &CreatureSoundDataRec::m_soundFootstepID,
            &CreatureSoundDataRec::m_soundAggroID,
            &CreatureSoundDataRec::m_soundWingFlapID,
            &CreatureSoundDataRec::m_soundWingGlideID,
            &CreatureSoundDataRec::m_soundAlertID,
            &CreatureSoundDataRec::m_soundFidget,
            &CreatureSoundDataRec::m_customAttack,
            &CreatureSoundDataRec::m_NPCSoundID,
            &CreatureSoundDataRec::m_loopSoundID,
            &CreatureSoundDataRec::m_creatureImpactType,
            &CreatureSoundDataRec::m_soundJumpStartID,
            &CreatureSoundDataRec::m_soundJumpEndID,
            &CreatureSoundDataRec::m_soundPetAttackID,
            &CreatureSoundDataRec::m_soundPetOrderID,
            &CreatureSoundDataRec::m_soundPetDismissID,
            &CreatureSoundDataRec::m_fidgetDelaySeconds,
            &CreatureSoundDataRec::m_birthSoundID,
            &CreatureSoundDataRec::m_spellCastDirectedSoundID,
            &CreatureSoundDataRec::m_submergeSoundID,
            &CreatureSoundDataRec::m_submergedSoundID,
            &CreatureSoundDataRec::m_creatureSoundDataIdpet);
    }
};
