#include "game/entities/units/UnitFight.h"
#include <cstdint>
#include <cstring>
#include <windows.h>
#include "engine/base/CDataStore.h"
#include "engine/console/ConsoleVar.h"
#include "engine/math/C3Vector.h"
#include "engine/math/CImVector.h"
#include "engine/math/crandom.h"
#include "engine/models/M2Model.h"
#include "engine/storm/storm.h"
#include "engine/ui/script/FrameScript.h"
#include "game/data/cache/CreatureStats.h"
#include "game/data/cache/CreatureStats_C.h"
#include "game/data/db/DBClient.h"
#include "game/data/db/tables.h"
#include "game/data/records/CreatureSoundDataRec.h"
#include "game/data/records/SpellRec.h"
#include "game/data/records/UnitBloodRec.h"
#include "game/data/tables/CreatureLooks.h"
#include "game/entities/effects/Effect_C.h"
#include "game/entities/effects/ViolenceLevels.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerSkills.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAnimation.h"
#include "game/entities/units/UnitAnimationKinds.h"
#include "game/entities/units/UnitAppearance.h"
#include "game/entities/units/UnitBehaviour.h"
#include "game/entities/units/UnitCombatLog_C.h"
#include "game/entities/units/UnitCombat_C.h"
#include "game/entities/units/UnitEffects.h"
#include "game/entities/units/UnitFieldChanges.h"
#include "game/entities/units/UnitFrame.h"
#include "game/entities/units/UnitKeyBones.h"
#include "game/entities/units/UnitMotion.h"
#include "game/entities/units/UnitMount.h"
#include "game/entities/units/UnitMoves.h"
#include "game/entities/units/UnitNamePlate.h"
#include "game/entities/units/UnitPower.h"
#include "game/entities/units/UnitSound.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/UnitWeapons.h"
#include "game/entities/vehicles/Vehicle_C.h"
#include "game/network/Types.h"
#include "game/sound/SoundInterface2.h"
#include "game/spells/SpellEnums.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/world-overlay/NamePlateFrame.h"
#include "game/ui/world-overlay/PlayerName.h"
#include "game/ui/world-overlay/WorldText.h"

int32_t g_environmentalDamageVisualKits[ENVIRONMENTAL_DAMAGE_TYPE::NUM_ENVIRONMENTAL_DAMAGE_TYPES];

extern const uint32_t s_environmentalDamageSchools[ENVIRONMENTAL_DAMAGE_TYPE::NUM_ENVIRONMENTAL_DAMAGE_TYPES] = { SPELL_SCHOOL::SPELL_SCHOOL_PHYSICAL, SPELL_SCHOOL::SPELL_SCHOOL_PHYSICAL, SPELL_SCHOOL::SPELL_SCHOOL_PHYSICAL, SPELL_SCHOOL::SPELL_SCHOOL_FIRE, SPELL_SCHOOL::SPELL_SCHOOL_NATURE, SPELL_SCHOOL::SPELL_SCHOOL_FIRE };

const uint32_t Units::s_impactTypes[4] = { 0, 8, 7, 9 };

static const char* s_combatTextTokens[MISS_NUMMISSTYPES] = { "COMBAT_TEXT_NONE", "COMBAT_TEXT_MISS", "COMBAT_TEXT_RESIST", "COMBAT_TEXT_DODGE", "COMBAT_TEXT_PARRY", "COMBAT_TEXT_BLOCK", "COMBAT_TEXT_EVADE", "COMBAT_TEXT_IMMUNE", "COMBAT_TEXT_IMMUNE", "COMBAT_TEXT_DEFLECT", "COMBAT_TEXT_ABSORB", "COMBAT_TEXT_REFLECT" };

static const WORLDTEXT_STYLE s_combatTextTypes[MISS_NUMMISSTYPES] = { NUM_WORLDTEXTTYPES, WT_MISS, WT_MISS, WT_MISS, WT_MISS, WT_MISS, WT_MISS, WT_MISS, WT_MISS, WT_MISS, WT_ABSORB, WT_MISS };

static uint32_t s_petSpellDamageColor = 0xFFFFDE00;

static uint32_t s_petMeleeDamageColor = 0xFFFF8400;

BOOL Units::IsInMelee(Unit unit) {
    return static_cast<bool>(unit.State().m_fight.m_combat.m_attacking);
}

BOOL Units::IsInCombat(Unit unit) {
    if (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PET_IN_COMBAT) {
        return TRUE;
    }

    return static_cast<bool>(unit.State().m_fight.m_combat.m_attacking);
}

void Units::GetRangedAttackSkillRank(Unit unit, int32_t& rank, int32_t& bonus) {
    if (unit->m_obj->m_type & TYPE_PLAYER) {
        Players::GetRangedAttackSkillRank(Player::From(unit), rank, bonus);
        return;
    }

    rank = 0;
    bonus = 0;
}

BOOL Units::IsInMeleeRange(Unit unit, Unit target) {
    STORM_ASSERT(target);

    Unit targetUnit = target;
    float range = unit.Fields().unitFieldCombatreach + targetUnit.Fields().unitFieldCombatreach + MELEE_COMBAT_REACH_OFFSET;

    if (range < MELEE_RANGE_MIN) {
        range = MELEE_RANGE_MIN;
    }

    C3Vector targetPosition = target->GetPosition();
    C3Vector position = unit->GetPosition();
    float dx = targetPosition.x - position.x;
    float dy = targetPosition.y - position.y;
    float dz = targetPosition.z - position.z;
    return range * range > dx * dx + dz * dz + dy * dy;
}

BOOL Packet_SMSG_PET_DISMISS_SOUND(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT(msgId == SMSG_PET_DISMISS_SOUND);

    uint32_t modelId;
    msg->Get(modelId);

    C3Vector position;
    msg->Get(position.x);
    msg->Get(position.y);
    msg->Get(position.z);

    const CreatureModelRow* modelData = CreatureLooks::Stock(nullptr, CreatureLooks::FindModel(static_cast<int32_t>(modelId)));

    if (modelData) {
        CreatureSoundDataRec* soundData = g_creatureSoundDataDB.GetRecord(modelData->soundId);

        if (soundData && soundData->m_soundPetDismissID) {
            position.z = position.z + 1.0f;
            SI2::PlaySoundKit(soundData->m_soundPetDismissID, &position, nullptr, nullptr, 0, nullptr, 1, 0);
        }
    }

    return TRUE;
}

void UnitBase::GetDefenseSkillRank(const CGObject_C& object, int32_t& rank, int32_t& bonus) {
    Unit unit = Unit::Of(object);

    rank = 5 * unit.Fields().unitFieldLevel;
    bonus = 0;
}

void UnitBase::GetAttackSkillRank(const CGObject_C& object, int32_t hand, int32_t& rank, int32_t& bonus) {
    Unit unit = Unit::Of(object);

    rank = 5 * unit.Fields().unitFieldLevel;
    bonus = 0;
}

bool Units::DoNotPlayWoundAnim(Unit unit) {
    if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec && unit.State().m_vehicle->HasHighPriorityAnim()) {
        return true;
    }

    if (unit.State().m_stats) {
        return (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_DO_NOT_PLAY_WOUND_ANIM) != 0;
    }

    return Units::GetCurrentTorsoAnimId(unit) == ANIM_KNOCKDOWN;
}

const CGUnitVirtualItem* UnitBase::GetDefendingItem(const CGObject_C& object) {
    return nullptr;
}

ATTACKROUNDINFO::ATTACKROUNDINFO() {
    uint32_t* words = reinterpret_cast<uint32_t*>(this);

    for (int32_t i = 0; i < 21; i++) {
        words[i] = 0;
    }

    for (int32_t i = 0; i < 6; i++) {
        words[21 + i] = 0;
    }

    for (int32_t i = 0; i < 8; i++) {
        this->unknownDebugFloats[i] = 0.0f;
    }

    this->sinceLastSwing = 0;

    for (int32_t i = 0; i < 4; i++) {
        this->unk_0090[i] = 0;
    }
}

void Units::SetAttacking(Unit unit, WOWGUID guid) {
    unit.State().m_fight.m_combat.SetAttacking(guid);
    unit.State().m_fight.m_combat.m_attackSent = 0;
}

void TargetAttacker(const WOWGUID& attacker) {
    if (!CGGameUI::m_lockedTarget.m_guid) {
        CGGameUI::Target(attacker);
    }
}

ATTACKROUNDINFO& ATTACKROUNDINFO::operator=(const ATTACKROUNDINFO& other) {
    memcpy(this, &other, sizeof(ATTACKROUNDINFO));
    return *this;
}

void Units::PlayAttackerRound(Unit unit, const ATTACKROUNDINFO& info) {
    if (unit.Fields().unitFieldHealth <= 0 || (info.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_SKIP_ATTACKER_ROUND)) {
        return;
    }

    bool skipAnimation = info.meleeSpellId != 0;
    uint32_t anim = ANIM_ATTACK_UNARMED;

    if (info.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_OFFHAND) {
        const CGUnitVirtualItem* offhand = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, false);

        if (offhand && offhand->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON) {
            anim = (offhand->m_subclassID == ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_DAGGER) + ANIM_ATTACK_OFF;
        } else {
            anim = ANIM_ATTACK_UNARMED_OFF;
        }
    } else {
        const CGUnitVirtualItem* mainhand = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, false);

        if (mainhand && mainhand->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON) {
            uint32_t oneHanded = 18 - (Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, false) != nullptr);

            switch (mainhand->m_subclassID) {
                case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_AXE:
                case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_MACE:
                case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_SWORD:
                case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_EXOTIC:
                case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_MISCELLANEOUS:
                    anim = ANIM_ATTACK_1H;
                    break;
                case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_AXE2:
                case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_MACE2:
                case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_SWORD2:
                case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_EXOTIC2:
                    anim = oneHanded;
                    break;
                case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_POLEARM:
                case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_STAFF:
                case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_SPEAR:
                case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_FISHING_POLE:
                    anim = ANIM_ATTACK_2HL;
                    break;
                case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_DAGGER:
                    anim = ANIM_ATTACK_1H_PIERCE;
                    break;
            }
        }
    }

    if (!skipAnimation) {
        Units::PlayBaseAnimation(unit, anim, ANIM_PLAY_FLAGS::PLAY_NONE);
    }

    if (info.victimState) {
        Units::PlayUnitSound(unit, (info.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_CRITICAL) ? UNITSOUNDTYPE_EXERTIONCRITICAL : UNITSOUNDTYPE_EXERTION, 0);
    }
}

void Units::AddWorldText(Unit unit, const WOWGUID& source, MISS_REASON reason, const SpellRec* spell, bool periodic) {
    bool melee = !spell || (spell->m_attributesExC & SPELL_ATTR3::SPELL_ATTR3_NORMAL_RANGED_ATTACK);
    bool isPlayer;

    if (unit->m_obj->m_guid == Units::s_activeMover || !Units::IsOwnedByActivePlayer(source, &isPlayer) || !g_combatDamageCVar->m_intValue || (periodic && !s_cvCombatLogPeriodicSpells->m_intValue)) {
        return;
    }

    const CImVector* color;

    if (melee) {
        if (isPlayer) {
            color = nullptr;
        } else {
            if (!g_petMeleeDamageCVar->m_intValue) {
                return;
            }

            color = reinterpret_cast<const CImVector*>(&s_petMeleeDamageColor);
        }
    } else {
        if (!isPlayer && !g_petSpellDamageCVar->m_intValue) {
            return;
        }

        color = reinterpret_cast<const CImVector*>(&s_petSpellDamageColor);
    }

    STORM_ASSERT(reason < MISS_NUMMISSTYPES);

    // The reason may come from a packet, and the first one has no style of text.
    if (static_cast<uint32_t>(reason) >= MISS_NUMMISSTYPES || s_combatTextTypes[reason] >= NUM_WORLDTEXTTYPES) {
        return;
    }

    const char* text = FrameScript_GetText(s_combatTextTokens[reason], -1, GENDER_NOT_APPLICABLE);

    if (text && *text) {
        PlayerNameCreateText(unit->m_nameDesc, s_combatTextTypes[reason], text, color, nullptr);
    }
}

void Units::AddWorldDamageText(Unit unit, const WOWGUID& source, int32_t amount, const SpellRec* spell, bool crit, bool periodic, bool spellColor) {
    bool melee = !spellColor && (!spell || (spell->m_attributesExC & SPELL_ATTR3::SPELL_ATTR3_NORMAL_RANGED_ATTACK));
    bool isPlayer;

    if (!amount || unit->m_obj->m_guid == Units::s_activeMover || !Units::IsOwnedByActivePlayer(source, &isPlayer) || !g_combatDamageCVar->m_intValue || (periodic && !s_cvCombatLogPeriodicSpells->m_intValue)) {
        return;
    }

    char text[32];
    SStrPrintf(text, sizeof(text), "%d", amount);
    const CImVector* color;

    if (melee) {
        if (isPlayer) {
            color = nullptr;
        } else {
            if (!g_petMeleeDamageCVar->m_intValue) {
                return;
            }

            color = reinterpret_cast<const CImVector*>(&s_petMeleeDamageColor);
        }
    } else {
        if (!isPlayer && !g_petSpellDamageCVar->m_intValue) {
            return;
        }

        color = reinterpret_cast<const CImVector*>(&s_petSpellDamageColor);
    }

    PlayerNameCreateText(unit->m_nameDesc, crit ? WT_CRIT : WT_DAMAGE, text, color, nullptr);
}

float Units::GetSpellChanceToCrit(Unit unit) {
    float base = GetGameTableValue(GAME_TABLE_CHANCE_TO_SPELL_CRIT_BASE, 0, unit.Fields().classId - 1);
    float ratio = GetGameTableValue(GAME_TABLE_CHANCE_TO_SPELL_CRIT, unit.Fields().unitFieldLevel - 1, unit.Fields().classId - 1);

    if (ratio == 0.0f) {
        return 0.0f;
    }

    int32_t intellect = unit.Fields().unitFieldStat[STAT_INTELLECT];
    return (ratio * (intellect < 0 ? 0 : intellect) + base) * 100.0f;
}

void Units::PlayWoundAnimKit(Unit unit, int32_t crit) {
    if (Units::IsDeadOrAttachmentDying(unit) || !unit->m_worldModel || !unit->m_worldModel->IsLoaded(0, 0) || Units::DoNotPlayWoundAnim(unit)) {
        return;
    }

    for (CEffect* effect = unit->m_effectList; effect; effect = effect->m_next) {
        if (effect->m_flags & CEffect::EFFECT_FLAGS::EFFECT_FREEZE_ANIMATION) {
            return;
        }
    }

    uint32_t animId;
    uint32_t keyBone = unit.State().m_animation.m_splitBone;

    if (crit) {
        animId = ANIM_COMBAT_CRITICAL;
    } else if (unit.State().m_fight.m_combat.m_attacking.m_guid) {
        animId = ANIM_COMBAT_WOUND;
    } else {
        animId = ANIM_STAND_WOUND;

        if (!Units::Mount(unit).m_model && !(unit.State().m_movement->m_flags & MOVEMENTFLAG_LOCOMOTION_MASK) && !unit.State().m_movement->IsSplineFlyerOrHovering() && !Units::IsSitting(unit) && GetAnimBehaviorId(Units::GetCurrentTorsoAnimId(unit)) != ANIM_SIT_GROUND_UP) {
            keyBone = 0xFFFFFFFF;
        }
    }

    if (keyBone == static_cast<uint32_t>(unit.State().m_animation.m_splitBone)) {
        uint32_t sequenceId = unit->m_worldModel->GetBoneSequenceId(M2_KEY_BONE_NONE);

        if (IsWeaponReadyAnim(sequenceId) || !sequenceId) {
            keyBone = 0xFFFFFFFF;
        }
    }

    uint32_t resolved = Units::ResolveAnimForModel(unit, animId, nullptr);

    if (unit->m_worldModel->HasSequence(resolved)) {
        Units::SetKeyBoneSequence(unit, unit->m_worldModel, keyBone, resolved, M2_RANDOM_VARIATION, 0, 1.0f, 0, 0, 0);
    }

    Units::UpdateObjectEffectAnimationStates(unit);
}

void Units::TriggerDamageFeedback(Unit unit) {
    if (CGNamePlateFrame* namePlate = Units::GetNamePlateFrame(unit)) {
        namePlate->TriggerDamageFeedback();
    }
}

BOOL Packet_SMSG_AI_REACTION(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT(msgId == SMSG_AI_REACTION);

    WOWGUID guid;
    msg->Get(guid.m_guid);
    uint32_t reaction;
    msg->Get(reaction);
    Unit unit = Unit::Find(guid);

    if (unit) {
        STORM_ASSERT(reaction < NUM_AI_REACTIONS);

        if (reaction == AI_REACT_ALERT) {
            Units::PlayUnitSound(unit, UNITSOUNDTYPE_ALERT, 0);
        } else if (reaction == AI_REACT_HOSTILE) {
            Units::OnAiReaction(unit, AI_REACTION_SOUND_AGGRO);
        }
    }

    return TRUE;
}

BOOL Packet_SMSG_PET_ACTION_SOUND(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT(msgId == SMSG_PET_ACTION_SOUND);

    WOWGUID guid;
    msg->Get(guid.m_guid);
    uint32_t action;
    msg->Get(action);
    Unit unit = Unit::Find(guid);

    if (unit) {
        if (action == PET_ACTION_SOUND_ORDER) {
            Units::OnAiReaction(unit, AI_REACTION_SOUND_PET_ORDER);
        } else if (action == PET_ACTION_SOUND_ATTACK) {
            Units::OnAiReaction(unit, AI_REACTION_SOUND_PET_ATTACK);
        }
    }

    return TRUE;
}

void Units::HandleBloodPool(Unit unit, uint32_t currentTime) {
    if (!unit.State().m_appearance->m_bloodRec) {
        return;
    }

    if (!g_unitBloodDB.GetRecord(unit.State().m_appearance->m_bloodRec->m_Violencelevel[ViolenceGetLevel()])) {
        return;
    }

    if (static_cast<int32_t>(currentTime - unit.State().m_fight.m_nextBloodPoolTime) < 0) {
        return;
    }

    unit.State().m_fight.m_nextBloodPoolTime = CRandom::dice_(3000, g_rndSeed) + currentTime + 2000;
    CRandom::sfloat_(g_rndSeed);
    CRandom::sfloat_(g_rndSeed);
}

void Units::PlayParryAnimation(Unit unit) {
    if (Units::IsDeadOrAttachmentDying(unit) || !unit->m_worldModel->IsLoaded(0, 0) || Units::DoNotPlayWoundAnim(unit)) {
        return;
    }

    const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, false);

    if (!item || item->m_classID != ITEM_CLASS::ITEM_CLASS_WEAPON || !unit.Fields().sheatheState) {
        Units::PlayBaseAnimation(unit, ANIM_PARRY_UNARMED, ANIM_PLAY_FLAGS::PLAY_NONE);
        return;
    }

    uint32_t twoHandAnim = ANIM_PARRY_2H - (Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, false) != nullptr);

    switch (item->m_subclassID) {
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_AXE:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_MACE:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_SWORD:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_EXOTIC:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_MISCELLANEOUS:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_DAGGER:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_FISHING_POLE:
            Units::PlayBaseAnimation(unit, ANIM_PARRY_1H, ANIM_PLAY_FLAGS::PLAY_NONE);
            break;

        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_AXE2:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_MACE2:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_SWORD2:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_EXOTIC2:
            Units::PlayBaseAnimation(unit, twoHandAnim, ANIM_PLAY_FLAGS::PLAY_NONE);
            break;

        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_POLEARM:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_STAFF:
        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_SPEAR:
            Units::PlayBaseAnimation(unit, ANIM_PARRY_2HL, ANIM_PLAY_FLAGS::PLAY_NONE);
            break;

        case ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_FIST_WEAPON:
            Units::PlayBaseAnimation(unit, ANIM_PARRY_UNARMED, ANIM_PLAY_FLAGS::PLAY_NONE);
            break;

        default:
            break;
    }
}

BOOL Units::IsPlayingUnarmedAnim(Unit unit) {
    uint32_t sequence = INVALID_ANIMATION;

    if (unit->m_worldModel && unit->m_worldModel->IsLoaded(0, 0)) {
        if (unit.State().m_animation.m_splitBone == -1 || (sequence = unit->m_worldModel->GetBoneSequenceId(unit.State().m_animation.m_splitBone)) == INVALID_ANIMATION) {
            sequence = unit->m_worldModel->GetBoneSequenceId(M2_KEY_BONE_NONE);
        }
    }

    return IsUnarmedAnim(sequence) || (IsMeleeAttackAnim(sequence) && !Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, false));
}

float Units::GetMeleeChanceToCrit(Unit unit) {
    float base = GetGameTableValue(GAME_TABLE_CHANCE_TO_MELEE_CRIT_BASE, 0, unit.Fields().classId - 1);
    float ratio = GetGameTableValue(GAME_TABLE_CHANCE_TO_MELEE_CRIT, unit.Fields().unitFieldLevel - 1, unit.Fields().classId - 1);

    if (ratio == 0.0f) {
        return 0.0f;
    }

    int32_t agility = Units::GetEffectiveStat(unit, STAT_AGILITY);
    return (ratio * agility + base) * 100.0f;
}

void Units::AddWorldHonorGainText(Unit unit, int32_t honor, int32_t pvpRank, const char* victimName) {
    char text[64];
    memset(text, 0, sizeof(text));
    const char* label;

    if (honor <= 0) {
        label = FrameScript_GetText("DK", -1, GENDER_NOT_APPLICABLE);

        if (!label || !*label) {
            label = "DK";
        }
    } else {
        label = FrameScript_GetText("HK", -1, GENDER_NOT_APPLICABLE);

        if (!label || !*label) {
            label = "HK";
        }
    }

    SStrPrintf(text, sizeof(text), "%s: %s", label, victimName);
    PlayerNameCreateText(unit->m_nameDesc, WT_HONORGAIN, text, nullptr, &pvpRank);
}

void Units::AddWorldHealingText(Unit unit, const WOWGUID& source, int32_t amount, const SpellRec* spell, bool crit, int32_t unused6) {
    bool isPlayer;

    if (!amount || unit->m_obj->m_guid == Units::s_activeMover || !Units::IsOwnedByActivePlayer(source, &isPlayer) || !g_combatHealingCVar->m_intValue) {
        return;
    }

    char text[32];
    SStrPrintf(text, sizeof(text), "+%d", amount);

    if (isPlayer) {
        PlayerNameCreateText(unit->m_nameDesc, crit ? WT_CRIT_HEAL : WT_HEAL, text, nullptr, nullptr);
    }
}

UnitBloodRec* Units::GetBloodRecord(Unit unit) {
    if (!unit.State().m_appearance->m_bloodRec) {
        return nullptr;
    }

    return g_unitBloodDB.GetRecord(unit.State().m_appearance->m_bloodRec->m_Violencelevel[ViolenceGetLevel()]);
}

// Melee range is both combat reaches plus a 4/3 yard bonus, never below 5 yards.
static const float MELEE_RANGE_BONUS = 1.3333334f;
static const float MIN_MELEE_RANGE = 5.0f;

float Units::GetMeleeRange(Unit unit, Unit target) {
    float range = target.Fields().unitFieldCombatreach + unit.Fields().unitFieldCombatreach + MELEE_RANGE_BONUS;

    if (range < MIN_MELEE_RANGE) {
        return MIN_MELEE_RANGE;
    }

    return range;
}
