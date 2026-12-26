#pragma once

#include <bitset>
#include <cfloat>
#include <cstdint>
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "engine/models/M2Model.h"
#include "engine/storm/stpl.h"
#include "game/entities/objects/ObjectBehaviour.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Combat.h"
#include "game/entities/units/Unit.h"
#include "game/spells/SpellEnums.h"

class CGChatBubbleFrame;
class CM2Model;
class CMovement_C;
class CreatureStats_C;
class CVehicle_C;
class CVehicleCamera_C;
class CVehiclePassenger_C;
class WTOBJECT;
struct UnitAppearance;
struct UnitAuras;
struct UnitCast;
struct UnitCombatRound;
struct UnitEffects;
struct UnitFacing;
struct UnitMount;
struct UnitNamePlate;
struct UnitSound;
struct UnitThreats;
struct UnitTint;

/** One emote of what an NPC answers with, and how long after the one before. */
struct QUESTGIVEREMOTENODE {
    uint32_t delay;
    int32_t emoteID;
};

/** A weapon or a shield in the hands of a unit, as far as the client needs to know it. */
class CGUnitVirtualItem {
    public:
    uint8_t m_classID;
    uint8_t m_subclassID;
    uint8_t m_soundOverrideSubclassID;
    uint8_t m_material;
    uint8_t m_inventoryType;
    uint8_t m_sheatheType;
    uint8_t m_pad [2];
};

/** A unit and the water it stands, swims or dives in. */
struct UnitWater {
    float m_swimDepth = 0.0f;
    int32_t m_splashSoundKitId = 0;
    uint32_t m_nextBreathCheckTime = 0;
    uint32_t m_nextRippleTime = 0;
};

/** The ground under a unit and the prints it leaves there. */
struct UnitSteps {
    C3Vector m_groundNormal = C3Vector(0.0f, 0.0f, 1.0f);
    int32_t m_footprintTextureId = -1;
    int32_t m_terrainTypeId = -1;
    float m_footprintLength = 0.27777779f;
    float m_footprintWidth = 0.27777779f;
    float m_footprintParticleScale = 1.0f;
};

/** What a unit plays: how it stands, what its body and its torso are about to play, and the emotes it has still to do. */
struct UnitAnimation {
    uint32_t m_animFlags = UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_UPDATE_ALL; // UNIT_ANIM_FLAGS
    UNITSTANDSTATE m_animStandState = UNIT_STANDING;
    int32_t m_animTier = ANIM_TIER_GROUND;
    int32_t m_splitBone = -1; // the bone above which the torso plays something else, -1 while it does not
    int32_t m_meleeAttackAnimId = INVALID_ANIMATION;
    int32_t m_pendingAnimId = INVALID_ANIMATION;
    int32_t m_awaitingEndAnimId = INVALID_ANIMATION;
    int32_t m_specialIdleAnim = INVALID_ANIMATION;
    C3Vector m_animEventPosition = C3Vector(0.0f, 0.0f, 0.0f);
    OBJECT_EFFECT_STATE m_animEffectStates [3] = {};
    QUESTGIVEREMOTENODE m_emoteQueue [4] = { { 0, -1 }, { 0, 0 }, { 0, 0 }, { 0, 0 } };
};

/** What a unit has in its hands, as its fields say it, and the trail its weapons leave. */
struct UnitWeapons {
    uint32_t m_virtualItemDisplayId [NUM_VIRTUAL_MONSTER_SLOTS] = {};
    CGUnitVirtualItem m_virtualItem [NUM_VIRTUAL_MONSTER_SLOTS] = {};
    WTOBJECT* m_weaponTrails [2] = {};
    uint32_t m_pendingWeaponTrailColor = 0;
    uint32_t m_pendingWeaponTrailDuration = 0;
};

/** The spell a unit casts, what it holds in its hand for it, and those its chain spells go to. */
struct UnitSpells {
    uint8_t m_castCount = 0;
    int32_t m_castSpellId = 0;
    int32_t m_castSchoolImmunities = 0;
    int32_t m_castImmunities = 0; // Mechanic mask, 1 << SPELL_MECHANIC
    uint32_t m_pendingModelAuraSpellId = 0;
    uint32_t m_lastMissileTime = 0;
    CM2Model* m_precastMissileModel = nullptr; // the unit holds one reference
    uint8_t m_precastCastCount = 0;
    uint32_t m_lightningSequence = 0;
    TSGrowableArray<WOWGUID> m_chainSpellTargets;
    C3Vector m_chainSpellLocation = C3Vector(0.0f, 0.0f, 0.0f);
};

/** Whom a unit strikes, and what waits for it in a fight. */
struct UnitFight {
    CCombatClient m_combat = CCombatClient();
    uint32_t m_stopAttackSent = 0;
    uint32_t m_targetChangeTime = 0;
    uint32_t m_nextBloodPoolTime = 0;
};

/** The health and the power of a unit between two words of the server. */
struct UnitPower {
    int32_t m_predictedHealth = 0;
    int32_t m_predictedPower [NUM_POWER_TYPES] = {};
    uint32_t m_powerRegenRemainder = 0;
    uint32_t m_manaRegenInterruptTime = 0;
};

/** What the server was last told of how the unit turns, for the one the player moves. */
struct UnitSentMoves {
    uint32_t m_floodsafeTurnPitch [4] = {};
    float m_lastSentFacing = -10.0f;
    float m_lastSentPitch = FLT_MAX;
};

/** Who may take what a dead unit leaves. */
struct UnitLoot {
    WOWGUID m_masterLooter = WOWGUID();
    WOWGUID m_looter = WOWGUID();
    uint32_t m_lootableTime = 0;
};

/** The way of what a unit is about to throw, told to the server while it aims. */
struct UnitTrajectory {
    int32_t m_missileTrajectorySpell = 0;
    uint32_t m_missileTrajectoryCastId = 0;
    uint32_t m_missileTrajectoryStart = 0;
    uint32_t m_missileTrajectoryEnd = 0;
    uint8_t m_missileTrajectoryReleased = 0;
};

/** The wheels of a unit that has some, turned as it moves. */
struct UnitWheels {
    uint32_t m_wheelMask = 0;
    float m_wheelAngles [NUM_WHEEL_KEY_BONES] = {};
    uint32_t m_lastWheelUpdateTime = 0;
};

/**
 * What the client keeps of a unit beside its fields. Every unit has one, from its birth to its death. What every unit
 * has is here, by subject; what only some have, or what is large, is in a box of its own, which this one points at:
 * the entity owns them all.
 */
struct UnitState : ObjectState {
    uint32_t m_clientFlags = UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_COMPONENT_INITIALIZATION_PENDING; // UNIT_CLIENT_FLAGS
    uint32_t m_clientFlags2 = UNIT_CLIENT_FLAGS2::UNIT_CLIENT_FLAG2_NONE;                          // UNIT_CLIENT_FLAGS2
    const CreatureStats_C* m_stats = nullptr; // the template of a creature, null until the server has sent it
    float m_selectionRadius = 0.0f;
    float m_mountScale = 1.0f; // of the display of the last mount whose model was made: it stays when the unit is on foot again
    uint32_t m_scriptRegistration = 0;
    CGChatBubbleFrame* m_chatBubble = nullptr;
    std::bitset<512> m_auraEffectMask; // one bit for each SPELL_AURA it has; the data has kinds past TOTAL_AURAS

    UnitWater m_water;
    UnitSteps m_steps;
    UnitAnimation m_animation;
    UnitWeapons m_weapons;
    UnitSpells m_spells;
    UnitFight m_fight;
    UnitPower m_power;
    UnitSentMoves m_sentMoves;
    UnitLoot m_loot;
    UnitTrajectory m_trajectory;
    UnitWheels m_wheels;

    CMovement_C* m_movement = nullptr;     // how it moves, never null
    UnitFacing* m_facing = nullptr;        // the way it is shown to face, never null
    UnitAppearance* m_appearance = nullptr; // what decides how it looks, never null
    UnitAuras* m_auras = nullptr;          // its aura slots, null until the first one is made
    UnitCast* m_cast = nullptr;            // the cast and the channel it shows, null while it shows neither
    UnitCombatRound* m_attackRound = nullptr; // its last round as an attacker, null while none waits for its end
    UnitEffects* m_effects = nullptr;      // the effects and the missiles it holds, null while it holds none
    UnitMount* m_mount = nullptr;          // what it keeps of its mount, null on foot
    UnitNamePlate* m_namePlate = nullptr;  // what it keeps for its name plate, null while it shows none
    UnitSound* m_sound = nullptr;          // the sounds it holds a handle on, null while it holds none
    UnitThreats* m_threats = nullptr;      // its threat list, null while the list is empty and it attacks nobody
    UnitTint* m_tint = nullptr;            // the colour it flashes with, null while it does not flash
    CVehicle_C* m_vehicle = nullptr;       // what it is as a vehicle, null when it is none
    CVehiclePassenger_C* m_vehiclePassenger = nullptr; // what it is as a passenger, null when it rides nobody
    CVehicleCamera_C* m_vehicleCamera = nullptr;
};

inline UnitState& Unit::State() const {
    return static_cast<UnitState&>(*this->m_object->m_state);
}
