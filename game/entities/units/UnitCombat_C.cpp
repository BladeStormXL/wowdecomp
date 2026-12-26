#include "game/data/tables/CreatureLooks.h"
#include "game/entities/units/UnitCombat_C.h"
#include "engine/storm/storm.h"
#include "game/entities/objects/Types.h"
#include "engine/base/CDataStore.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/models/M2Model.h"
#include "engine/math/crandom.h"
#include "game/entities/appearance/Types.h"
#include "game/data/cache/CreatureStats_C.h"
#include "game/data/db/DBClient.h"
#include "game/ecs/Ecs.h"
#include "game/data/records/SpellVisualKitRec.h"
#include "game/spells/SpellVisuals.h"
#include "game/spells/Spell_C.h"
#include "game/entities/effects/Effect_C.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerCombat.h"
#include "game/entities/players/PlayerSpells.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/units/UnitCombatLog_C.h"
#include <cstdint>
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "game/data/cache/CreatureStats.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAnimation.h"
#include "game/entities/units/UnitAppearance.h"
#include "game/entities/units/UnitBehaviour.h"
#include "game/entities/units/UnitCast.h"
#include "game/entities/units/UnitCombatRound.h"
#include "game/entities/units/UnitFacing.h"
#include "game/entities/units/UnitFight.h"
#include "game/entities/units/UnitInteraction.h"
#include "game/entities/units/UnitKeyBones.h"
#include "game/entities/units/UnitLook.h"
#include "game/entities/units/UnitMotion.h"
#include "game/entities/units/UnitMoves.h"
#include "game/entities/units/UnitSound.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/UnitTracking.h"
#include "game/entities/units/UnitWeapons.h"
#include "game/entities/units/Units.h"
#include "game/network/Types.h"
#include "game/sound/SoundInterface2.h"
#include "game/spells/SpellEnums.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/world/camera/Camera.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/world/time/FrameTime.h"
#include "game/network/client-services/ClientServices.h"

#if defined(WOWDECOMP_ASSERTIONS)
static constexpr int32_t MONSTERSIZECLASS_SMALL = 0;
static constexpr int32_t NUM_MONSTERSIZECLASSES = 5;
#endif

static uint32_t s_nextVictimImpactTime;

const CGUnitVirtualItem* Units::GetParryingItem(Unit unit, bool offhand) {
    const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, false);

    if (offhand || (item && item->m_classID != ITEM_CLASS::ITEM_CLASS_WEAPON)) {
        item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, false);

        if (item && item->m_classID != ITEM_CLASS::ITEM_CLASS_WEAPON && item->m_classID != ITEM_CLASS::ITEM_CLASS_ARMOR) {
            return nullptr;
        }
    }

    return item;
}

int32_t Units::GetUnitSize(Unit unit) {
    STORM_ASSERT(unit.State().m_appearance->m_displayInfo);

    STORM_ASSERT(unit.State().m_appearance->m_modelData);

    int32_t size = unit.State().m_appearance->m_displayInfo->sizeClass;

    if (size == -1) {
        size = unit.State().m_appearance->m_modelData->sizeClass;
    }

    STORM_ASSERT(size >= MONSTERSIZECLASS_SMALL);
    STORM_ASSERT(size < NUM_MONSTERSIZECLASSES);
    return size;
}

void Units::HandleEnvironmentDamage(Unit unit, ENVIRONMENTAL_DAMAGE_TYPE type, int32_t damage, int32_t absorbed, int32_t resisted) {
    if (damage || absorbed || resisted) {
        WOWGUID guid = unit->m_obj->m_guid;
        UnitCombatLog(guid, type, damage, absorbed, resisted);

        if (Units::IsActivePlayer(unit)) {
            uint32_t feedbackHitInfo = absorbed ? HIT_INFO_FLAGS::HIT_INFO_FLAG_FULL_ABSORB : HIT_INFO_FLAGS::HIT_INFO_FLAG_NONE;

            if (resisted) {
                feedbackHitInfo |= HIT_INFO_FLAGS::HIT_INFO_FLAG_FULL_RESIST;
            }

            WOWGUID target = unit->m_obj->m_guid;
            CGGameUI::ShowCombatFeedback(target, damage, 1 << s_environmentalDamageSchools[type], feedbackHitInfo);
        }
    }

    SpellVisualKitRec* kit = g_spellVisualKitDB.GetRecord(g_environmentalDamageVisualKits[type]);

    if (kit) {
        PlaySpellVisuaKitData data(nullptr, kit, SPELL_VISUAL_KIT_CAST);
        unit->PlaySpellVisualKit(data);
    }
}

const CGUnitVirtualItem* Units::GetAttackingWeapon(Unit unit, COMBATHAND hand, bool requireLoadedModel) {
    if (!unit.State().m_appearance->m_sheatheState) {
        return nullptr;
    }

    const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, static_cast<VIRTUAL_MONSTER_SLOT>(hand != 0), false);

    if (!item || item->m_classID != ITEM_CLASS::ITEM_CLASS_WEAPON) {
        return nullptr;
    }

    if (!requireLoadedModel) {
        return item;
    }

    CM2Model* model = unit->m_worldModel;

    if (!model || !model->IsLoaded(0, 0)) {
        return nullptr;
    }

    CM2Model* attached = model->m_attachList;

    if (!attached) {
        return nullptr;
    }

    while (attached->m_attachmentId != (hand != 0 ? MODEL_ATTACHMENT_ID::ATTACH_HANDL : MODEL_ATTACHMENT_ID::ATTACH_HANDR)) {
        attached = attached->m_attachNext;

        if (!attached) {
            return nullptr;
        }
    }

    if (attached->IsLoaded(0, 0)) {
        return item;
    }

    return nullptr;
}

void Units::StopAttack(Unit unit) {
    CDataStore message;
    message.Put(static_cast<uint32_t>(CMSG_ATTACK_STOP));
    message.Finalize();
    ClientServices::Send2(&message);
    unit.State().m_fight.m_stopAttackSent = 1;
}

void Units::PlayVictimRound(Unit unit, const ATTACKROUNDINFO& info) {
    if (unit.Fields().unitDynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_LOOTABLE) {
        return;
    }

    Units::PlayVictimWorldFeedback(unit, info);

    if (info.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_AFFECTS_VICTIM) {
        Units::PlayWoundAnimKit(unit, info.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_CRITICAL);

        if ((info.damage || (info.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_FORCE_DAMAGE_EFFECTS))
            && (info.victimState == VS_WOUND || info.victimState == VS_INTERRUPT)) {
            WOWGUID attacker = info.attacker;
            Units::ShowBloodSpurt(unit, attacker, info.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_LARGE_BLOOD_SPURT);
        }
    }

    if (Units::DoNotPlayWoundAnim(unit)) {
        uint32_t now = FrameTime::s_curTimeMs;

        if (now <= s_nextVictimImpactTime) {
            return;
        }

        s_nextVictimImpactTime = CRandom::dice_(2000, g_rndSeed) + now + 3000;
    }

    if (info.victimState == VS_PARRY) {
        C3Vector position = unit->GetPosition();
        Units::SetImpactKitEffect(unit, false, &info, &position);
    } else if (info.blocked) {
        C3Vector position = unit->GetPosition();
        Units::SetImpactKitEffect(unit, true, &info, &position);
    } else if (info.victimState == VS_DEFLECT) {
        C3Vector position = unit->GetPosition();
        position.z += 2.0f;
        SI2::PlaySoundKit("(DONOTRENAME)ShieldWoodImpact", &position, nullptr, nullptr);
    }

    if ((info.hitInfo & (HIT_INFO_FLAGS::HIT_INFO_FLAG_FULL_ABSORB | HIT_INFO_FLAGS::HIT_INFO_FLAG_FULL_RESIST))
        || info.victimState == VS_IMMUNE) {
        C3Vector position = unit->GetPosition();
        position.z += 2.0f;
        SI2::PlaySoundKit("(DONOTRENAME)AbsorbGetHit", &position, nullptr, nullptr);
    } else if (info.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_AFFECTS_VICTIM) {
        if (info.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_CRUSHING) {
            Units::PlayUnitSound(unit, UNITSOUNDTYPE_INJURYCRUSHINGBLOW, 0);
        } else if (info.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_CRITICAL) {
            Units::PlayUnitSound(unit, UNITSOUNDTYPE_INJURYCRITICAL, 0);
        } else if (!(info.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_MISS)) {
            Units::PlayUnitSound(unit, UNITSOUNDTYPE_INJURY, 0);
        }
    }
}

void Units::PlayRangedItemPull(Unit unit) {
    CM2Model* ranged = unit.State().m_appearance->m_rangedWeaponModel;

    if (!ranged || !ranged->IsLoaded(0, 0) || !ranged->HasSequence(ANIM_ITEM_BOWPULL)) {
        return;
    }

    if (!unit->m_worldModel || !unit->m_worldModel->IsLoaded(0, 0)) {
        return;
    }

    M2BoneSequenceInfo info;
    info.m_sequenceId = INVALID_ANIMATION;

    if (unit.State().m_animation.m_splitBone == KEY_BONE_SPINE_LOW) {
        unit->m_worldModel->GetBoneSequenceInfo(KEY_BONE_SPINE_LOW, info);

        if (info.m_sequenceId == INVALID_ANIMATION) {
            unit->m_worldModel->GetBoneSequenceInfo(M2_KEY_BONE_NONE, info);
        }
    } else {
        unit->m_worldModel->GetBoneSequenceInfo(M2_KEY_BONE_NONE, info);
    }

    if (info.m_finished) {
        return;
    }

    int32_t elapsed = static_cast<int32_t>(static_cast<int64_t>(static_cast<int32_t>(info.m_time) / info.m_speed));
    int32_t remaining = info.m_endTime - elapsed - info.m_startTime;

    if (remaining <= 0) {
        return;
    }

    M2SequenceInfo sequence;
    sequence.Clear();
    unit.State().m_appearance->m_rangedWeaponModel->GetSequenceInfo(ANIM_ITEM_BOWPULL, 0, sequence);
    unit.State().m_appearance->m_rangedWeaponModel->SetBoneSequence(M2_KEY_BONE_NONE, ANIM_ITEM_BOWPULL, 0, 0, static_cast<float>(static_cast<int32_t>(sequence.m_duration)) / remaining, 1, 1);
}

void Units::OnDeathAnimate(Unit unit) {
    if (!Units::DoNotLogDeath(unit)) {
        UnitCombatLogUnitDead(unit);
    }

    Units::PlayDeathAnimation(unit, 0);

    if (!(unit->m_obj->m_type & TYPE_PLAYER) || !(Player::From(unit).PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_OUT_OF_BOUNDS)) {
        Units::OnAiReaction(unit, AI_REACTION_SOUND_DEATH);
    }

    Units::KillCreatureLoopSound(unit);

    if (Units::IsActivePlayer(unit)) {
        CGGameUI::UpdateActivePlayer();
    }
}

void Units::ShowBloodSpurt(Unit unit, const WOWGUID& attacker, int32_t large) {
    UnitBloodRec* blood = Units::GetBloodRecord(unit);

    if (!blood) {
        return;
    }

    MODEL_ATTACHMENT_ID attachType = ATTACH_TORSOBLOODFRONT;
    Unit attackerUnit = Unit::Find(attacker);

    if (attackerUnit) {
        C3Vector position = unit->GetPosition();
        C3Vector attackerPosition = attackerUnit->GetPosition();
        float dx = attackerPosition.x - position.x;
        float dy = attackerPosition.y - position.y;
        float facing = UnitBase::GetRenderFacing(*unit);
        float cosFacing = cosf(facing);
        float sinFacing = sinf(facing);

        if (dy * sinFacing + dx * cosFacing < 0.0f) {
            attachType = ATTACH_TORSOBLOODBACK;
        }
    }

    const BLOODSPURTSIZES size = large ? BLOODSPURT_LARGE : BLOODSPURT_SMALL;
    int32_t effectId = attachType == ATTACH_TORSOBLOODFRONT ? blood->m_CombatBloodSpurtFront[size] : blood->m_CombatBloodSpurtBack[size];
    SpellVisualEffectNameRec* effectName = g_spellVisualEffectNameDB.GetRecord(effectId);

    if (!effectName) {
        return;
    }

    CEffect* effect = new (SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0)) CEffect();
    WOWGUID source = unit->m_obj->m_guid;
    effect->AddEffect(attachType, 0, nullptr, effectName, &attacker, &source, CEffect::EFFECT_FLAGS::EFFECT_CALLBACK_LIFETIME, CGObject_C::EffectOnceHandler, nullptr, 0, nullptr);
    effect->Release();
}

void Units::ShakeCameraOnHit(Unit unit) {
    if (unit.Fields().unitFieldPetnumber) {
        return;
    }

    const CreatureModelRow* stockModel = CreatureLooks::Stock(unit.State().m_appearance->m_displayInfo, unit.State().m_appearance->m_modelData);
    int32_t shakeId = stockModel ? stockModel->deathThudShakeSize : 0;

    if (shakeId) {
        C3Vector position = unit->GetPosition();
        CGWorldFrame::GetActiveCamera()->AddShakeById(shakeId, &position);
    }
}

void ATTACKROUNDINFO::Unpack(CDataStore& msg) {
    msg.Get(this->hitInfo);
    msg >> *reinterpret_cast<SmartGUID*>(&this->attacker);
    msg >> *reinterpret_cast<SmartGUID*>(&this->victim);
    msg.Get(reinterpret_cast<uint32_t&>(this->damage));
    msg.Get(reinterpret_cast<uint32_t&>(this->overkill));
    uint8_t subDamageCount;
    msg.Get(subDamageCount);

    // The record holds MAX_DAMAGE_TYPES kinds of damage: the ones past them are read and dropped.
    for (uint8_t i = 0; i < subDamageCount; i++) {
        uint32_t school = msg.read<uint32_t>();
        float damageFloat = msg.read<float>();
        uint32_t damageInt = msg.read<uint32_t>();

        if (i < MAX_DAMAGE_TYPES) {
            this->schoolMask[i] = school;
            this->subDamageFloat[i] = damageFloat;
            this->subDamageInt[i] = damageInt;
        }
    }

    if (this->hitInfo & (HIT_INFO_FLAGS::HIT_INFO_FLAG_FULL_ABSORB | HIT_INFO_FLAGS::HIT_INFO_FLAG_PARTIAL_ABSORB)) {
        for (uint8_t i = 0; i < subDamageCount; i++) {
            uint32_t value = msg.read<uint32_t>();

            if (i < MAX_DAMAGE_TYPES) {
                this->absorbed[i] = value;
            }
        }
    }

    if (this->hitInfo & (HIT_INFO_FLAGS::HIT_INFO_FLAG_FULL_RESIST | HIT_INFO_FLAGS::HIT_INFO_FLAG_PARTIAL_RESIST)) {
        for (uint8_t i = 0; i < subDamageCount; i++) {
            uint32_t value = msg.read<uint32_t>();

            if (i < MAX_DAMAGE_TYPES) {
                this->resisted[i] = value;
            }
        }
    }

    uint8_t victimState;
    msg.Get(victimState);

    // A state the client has no text for is shown as no state.
    if (victimState >= NUM_VICTIMSTATES) {
        victimState = VS_NONE;
    }

    this->victimState = static_cast<VICTIMSTATES>(victimState);
    msg.Get(this->unk_0058);
    msg.Get(this->meleeSpellId);

    if (this->hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_BLOCK) {
        msg.Get(this->blocked);
    }

    if (this->hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_RAGE_GAIN) {
        msg.Get(this->rageGained);
    }

    if (this->hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_DEBUG_DATA) {
        msg.Get(this->armorReduction);

        for (uint32_t i = 0; i < 8; i++) {
            msg.Get(this->unknownDebugFloats[i]);
        }

        for (uint32_t i = 0; i < MAX_DAMAGE_TYPES; i++) {
            msg.Get(this->minDamage[i]);
            msg.Get(this->maxDamage[i]);
        }

        msg.Get(this->sinceLastSwing);
    }

    STORM_ASSERT(attacker);
    STORM_ASSERT(victim);

    if (ClntObjMgrObjectPtr(this->victim, TYPE_UNIT, __FILE__, __LINE__) && !this->damage && this->blocked) {
        this->victimState = VS_BLOCK;
    }
}

void Units::PlayCombatSpellMissEffects(Unit unit, uint32_t reason, const WOWGUID& source) {
    if ((unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_FEIGN_DEATH) || Units::GetClientStandState(unit) == UNIT_DEAD) {
        return;
    }

    Unit attacker = Unit::Find(source);
    const CGUnitVirtualItem* weapon = nullptr;

    if (attacker && attacker.State().m_appearance->m_sheatheState) {
        const CGUnitVirtualItem* item = Units::GetVirtualItem(attacker, VIRTUAL_MONSTER_SLOT_MAINHAND, false);
        weapon = item && item->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON ? item : nullptr;
    }

    WOWGUID mover = Units::s_activeMover;

    switch (reason) {
        case MISS_DODGED:
            Units::PlayBaseAnimation(unit, ANIM_DODGE, ANIM_PLAY_FLAGS::PLAY_NONE);
            break;

        case MISS_PARRIED: {
            Units::PlayParryAnimation(unit);
            C3Vector position = unit->GetPosition();
            SI2::PlayParrySound(weapon, Units::GetParryingItem(unit, false), 0, &position, mover == source);
            break;
        }

        case MISS_BLOCKED: {
            Units::PlayBaseAnimation(unit, ANIM_SHIELD_BLOCK, ANIM_PLAY_FLAGS::PLAY_NONE);
            Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, false);
            const CGUnitVirtualItem* shield = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, false);

            if (shield && shield->m_classID != ITEM_CLASS::ITEM_CLASS_WEAPON && shield->m_classID != ITEM_CLASS::ITEM_CLASS_ARMOR) {
                shield = nullptr;
            }

            C3Vector position = unit->GetPosition();
            SI2::PlayParrySound(nullptr, shield, 0, &position, mover == source);
            break;
        }

        default:
            break;
    }
}

void Units::PlayVictimWorldFeedback(Unit unit, const ATTACKROUNDINFO& info) {
    WOWGUID activePlayer = ClntObjMgrGetActivePlayer();

    if (info.meleeSpellId && info.victimState != VS_WOUND) {
        return;
    }

    VICTIMSTATES victimState = info.victimState;

    if (victimState == VS_DEFLECT) {
        WOWGUID source = info.attacker;
        Units::AddWorldText(unit, source, MISS_DEFLECTED, nullptr, false);
        CGGameUI::ShowCombatFeedbackAttackRoundInfo(&info);
        return;
    }

    if (victimState == VS_PARRY) {
        WOWGUID source = info.attacker;
        Units::AddWorldText(unit, source, MISS_PARRIED, nullptr, false);
        CGGameUI::ShowCombatFeedbackAttackRoundInfo(&info);
        return;
    }

    if (victimState == VS_EVADE) {
        WOWGUID source = info.attacker;
        Units::AddWorldText(unit, source, MISS_EVADED, nullptr, false);
        CGGameUI::ShowCombatFeedbackAttackRoundInfo(&info);
        return;
    }

    if (victimState == VS_DODGE) {
        if (info.attacker.m_guid) {
            Unit attacker = Unit::Find(info.attacker);

            if (attacker) {
                bool oneHand = !Units::IsTwoHanded(Units::GetVirtualItem(attacker, VIRTUAL_MONSTER_SLOT_MAINHAND, false));
                int32_t self = activePlayer == info.attacker || activePlayer == info.victim;
                C3Vector position = attacker->GetPosition();
                SI2::PlayMissedSound(oneHand, &position, self);
            }
        }

        WOWGUID source = info.attacker;
        Units::AddWorldText(unit, source, MISS_DODGED, nullptr, false);
        CGGameUI::ShowCombatFeedbackAttackRoundInfo(&info);
        return;
    }

    if (victimState == VS_BLOCK) {
        WOWGUID source = info.attacker;
        Units::AddWorldText(unit, source, MISS_BLOCKED, nullptr, false);
        CGGameUI::ShowCombatFeedbackAttackRoundInfo(&info);
        return;
    }

    if (victimState == VS_IMMUNE) {
        WOWGUID source = info.attacker;
        Units::AddWorldText(unit, source, MISS_IMMUNE, nullptr, false);
        CGGameUI::ShowCombatFeedbackAttackRoundInfo(&info);
        return;
    }

    if (info.damage || (info.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_FORCE_DAMAGE_EFFECTS)) {
        Unit victim = nullptr;
        Unit attacker = nullptr;

        if (info.attacker.m_guid) {
            attacker = Unit::Find(info.attacker);
        }

        if (info.victim.m_guid) {
            victim = Unit::Find(info.victim);
        }

        if (attacker && victim) {
            int32_t self = activePlayer == info.attacker || activePlayer == info.victim;
            C3Vector position = victim->GetPosition();
            SI2::PlayHitSound(Units::GetAttackingWeapon(attacker,
                (info.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_OFFHAND) ? COMBAT_OFFHAND : COMBAT_MAINHAND, true), Units::GetImpactType(victim),
                info.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_CRITICAL, &position, self);
        }

        WOWGUID source = info.attacker;
        Units::AddWorldDamageText(unit, source, info.damage, nullptr, (info.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_CRITICAL) != 0, false, false);
        CGGameUI::ShowCombatFeedbackAttackRoundInfo(&info);
        return;
    }

    if (activePlayer != info.victim && !(info.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_SUPPRESS_MISS_WORLD_TEXT)) {
        MISS_REASON reason;

        if (info.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_FULL_ABSORB) {
            reason = MISS_ABSORBED;
        } else {
            reason = (info.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_FULL_RESIST) ? MISS_RESIST : MISS_PHYSICAL;
        }

        WOWGUID source = info.attacker;
        Units::AddWorldText(unit, source, reason, nullptr, false);
    }

    if (info.attacker.m_guid) {
        Unit attacker = Unit::Find(info.attacker);

        if (attacker) {
            bool oneHand = !Units::IsTwoHanded(Units::GetVirtualItem(attacker, VIRTUAL_MONSTER_SLOT_MAINHAND, false));
            int32_t self = activePlayer == info.attacker || activePlayer == info.victim;
            C3Vector position = attacker->GetPosition();
            SI2::PlayMissedSound(oneHand, &position, self);
            CGGameUI::ShowCombatFeedbackAttackRoundInfo(&info);
            return;
        }
    }

    CGGameUI::ShowCombatFeedbackAttackRoundInfo(&info);
}

// The last round of a unit that attacks is in a box that exists only while the round names an attacker or a
// victim. Whatever reads the other values of a round asks first for one of the two, so a unit without box answers as
// one whose round was ended. The entity of the unit owns the box when there is one; a unit without entity frees it
// itself.
const ATTACKROUNDINFO Units::s_noAttackRound;

ATTACKROUNDINFO& Units::MakeAttackRound(Unit unit) {
    if (!unit.State().m_attackRound) {
        unit.State().m_attackRound = new UnitCombatRound();

        if (unit->m_entity) {
            bool attached = Ecs::BoxAttach(unit->m_entity, Ecs::BOX_COMBAT_ROUND, unit.State().m_attackRound);
            STORM_ASSERT(attached);
            static_cast<void>(attached);
        }
    }

    return unit.State().m_attackRound->m_round;
}

void Units::ReleaseAttackRoundIfOver(Unit unit) {
    UnitCombatRound* round = unit.State().m_attackRound;

    if (!round || round->m_held || round->m_round.attacker.m_guid || round->m_round.victim.m_guid) {
        return;
    }

    if (unit->m_entity) {
        Ecs::BoxRelease(unit->m_entity, Ecs::BOX_COMBAT_ROUND);
    } else {
        delete round;
    }

    unit.State().m_attackRound = nullptr;
}

// Keeps the round of a unit where it is while a function reads it in place: what the function calls plays sounds,
// animations and scripts of the interface, and may end the round. The box goes at the end, when the round is over.
struct AttackRoundHold {
    Unit m_unit;
    UnitCombatRound* m_round;

    explicit AttackRoundHold(Unit unit) : m_unit(unit), m_round(unit.State().m_attackRound) {
        if (this->m_round) {
            this->m_round->m_held++;
        }
    }

    ~AttackRoundHold() {
        if (this->m_round) {
            this->m_round->m_held--;
            Units::ReleaseAttackRoundIfOver(this->m_unit);
        }
    }

    AttackRoundHold(const AttackRoundHold&) = delete;
    AttackRoundHold& operator=(const AttackRoundHold&) = delete;
};

void Units::ClearAttackRound(Unit unit) {
    AttackRoundHold hold(unit);
    UnitCombatRound* round = hold.m_round;

    if (!round || !round->m_round.attacker.m_guid || !round->m_round.victim.m_guid) {
        return;
    }

    Unit target = Unit::Find(round->m_round.victim);

    if (target) {
        Units::PlayVictimWorldFeedback(target, round->m_round);
    }

    memset(&round->m_round, 0, sizeof(ATTACKROUNDINFO));
}

void Units::HandleCombatAnimEvent(Unit unit, uint32_t eventId, uint32_t data, const C3Vector* position, uint32_t time) {
    Unit attacker = nullptr;
    Unit target = nullptr;
    // The round of the unit, read and written in place. A unit that has none reads one that names nobody, and what
    // it would write there is seen by nothing.
    AttackRoundHold hold(unit);
    ATTACKROUNDINFO none;
    ATTACKROUNDINFO& round = hold.m_round ? hold.m_round->m_round : none;

    if (round.attacker) {
        attacker = Unit::Find(round.attacker);
    }

    if (round.victim) {
        target = Unit::Find(round.victim);
    }

    switch (eventId) {
        case M2_EVENT_ID::PlayCustomAttackSound_AH0:
        case M2_EVENT_ID::PlayCustomAttackSound_AH1:
        case M2_EVENT_ID::PlayCustomAttackSound_AH2:
        case M2_EVENT_ID::PlayCustomAttackSound_AH3:
            if (round.damage && attacker && attacker.State().m_appearance->m_soundData) {
                SE2SoundKitProperties properties;
                properties.ResetToDefaults();
                properties.m_group = SI2_SOUND_GROUP_IMPACT;

                switch (eventId) {
                    case M2_EVENT_ID::PlayCustomAttackSound_AH0:
                        SI2::PlaySoundKit(attacker.State().m_appearance->m_soundData->m_customAttack[0], position, nullptr, &properties, 0, nullptr, 1, 0);
                        break;

                    case M2_EVENT_ID::PlayCustomAttackSound_AH1:
                        SI2::PlaySoundKit(attacker.State().m_appearance->m_soundData->m_customAttack[1], position, nullptr, &properties, 0, nullptr, 1, 0);
                        break;

                    case M2_EVENT_ID::PlayCustomAttackSound_AH2:
                        SI2::PlaySoundKit(attacker.State().m_appearance->m_soundData->m_customAttack[2], position, nullptr, &properties, 0, nullptr, 1, 0);
                        break;

                    case M2_EVENT_ID::PlayCustomAttackSound_AH3:
                        SI2::PlaySoundKit(attacker.State().m_appearance->m_soundData->m_customAttack[3], position, nullptr, &properties, 0, nullptr, 1, 0);
                        break;
                }

                round.hitInfo |= HIT_INFO_FLAGS::HIT_INFO_FLAG_UNKNOWN_21;
            }

        case M2_EVENT_ID::ResolveAttackRound_CAH:
            if (attacker) {
                VICTIMSTATES victimState = Units::AttackRound(attacker).victimState;

                if (!victimState || victimState == VS_DODGE || victimState == VS_EVADE) {
                    Units::SetKeyBoneSequenceSpeed(attacker, attacker->m_worldModel, M2_KEY_BONE_NONE, 0.5f, 0);
                }
            } else if (!target) {
                if (unit->m_obj->m_type & TYPE_PLAYER) {
                    Units::HandleSpellEventSound(unit);
                } else {
                    const CreatureSoundDataRec* soundData = Units::GetSoundData(unit);

                    if (soundData) {
                        SI2::PlaySoundKit(soundData->m_soundExertionID, position, nullptr, nullptr, 0, nullptr, 0, 0);
                    }
                }
            }

            if (target) {
                Units::PlayVictimRound(target, round);
            }

            round.attacker = WOWGUID();
            round.victim = WOWGUID();
            return;

        case M2_EVENT_ID::PlayWeaponSwooshSound_CSS: {
            if (!attacker) {
                return;
            }

            VICTIMSTATES victimState = round.victimState;

            if (!victimState || victimState == VS_DODGE || victimState == VS_EVADE) {
                return;
            }

            WEAPONSWING_SOUNDTYPES swingType = WEAPONSWING_LIGHT;

            if (Units::GetWeaponSwingType(unit, !(round.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_OFFHAND), &swingType) && round.victimState) {
                int32_t self = Units::s_activeMover == round.attacker || Units::s_activeMover == round.victim;
                SI2::PlayWeaponSwooshSound(swingType, round.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_CRITICAL,
                    position, round.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_MISS, self);
            }

            return;
        }

        case M2_EVENT_ID::RangedWeaponPull_BWP: {
            if (Units::IsActivePlayer(unit)) {
                SpellRec spell;

                if (!g_spellDB.GetRecord(unit.State().m_spells.m_castSpellId, &spell) || !(spell.m_attributes & SPELL_ATTR0::SPELL_ATTR0_USES_RANGED_SLOT)) {
                    if (!g_spellDB.GetRecord(Spell_C_GetAutoRepeatingSpell(), &spell) || !(spell.m_attributes & SPELL_ATTR0::SPELL_ATTR0_USES_RANGED_SLOT)) {
                        return;
                    }
                }
            }

            if (unit.State().m_movement->m_flags & MOVEMENTFLAG_LOCOMOTION_MASK) {
                return;
            }

            Units::PlayRangedItemPull(unit);
            const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_RANGED, false);

            if (!item || item->m_classID != ITEM_CLASS::ITEM_CLASS_WEAPON || (item->m_subclassID != ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_GUN && item->m_subclassID != ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_CROSSBOW)) {
                if (unit.State().m_appearance->m_ammoModel && !unit.State().m_appearance->m_ammoModel->m_attachParent) {
                    unit.State().m_appearance->m_ammoModel->AttachToParent(unit->m_worldModel, MODEL_ATTACHMENT_ID::ATTACH_HANDARROW, nullptr, 0);
                }
            }

            unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_RANGED_WEAPON_LOADED;
            return;
        }

        case M2_EVENT_ID::Death_DTH:
            Units::PlayDeathThud(unit);
            Units::ShakeCameraOnHit(unit);
            Units::ShowLootEffect(unit);
            return;

        case M2_EVENT_ID::CombatDefense_CPP: {
            if (!target || (target.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_FEIGN_DEATH) || Units::GetClientStandState(target) == UNIT_DEAD) {
                return;
            }

            VICTIMSTATES victimState = round.victimState;

            if (victimState == VS_PARRY) {
                if (!target.State().m_stats || !(target.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_NO_DODGE_PARRY_BLOCK_ANIMS)) {
                    Units::PlayParryAnimation(target);
                }

                round.hitInfo &= ~HIT_INFO_FLAGS::HIT_INFO_FLAG_AFFECTS_VICTIM;
            } else if (victimState == VS_DODGE || victimState == VS_DEFLECT) {
                if (!target.State().m_stats || !(target.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_NO_DODGE_PARRY_BLOCK_ANIMS)) {
                    Units::PlayBaseAnimation(target, ANIM_DODGE, ANIM_PLAY_FLAGS::PLAY_NONE);
                }

                round.hitInfo &= ~HIT_INFO_FLAGS::HIT_INFO_FLAG_AFFECTS_VICTIM;
            } else if (round.blocked) {
                if (!target.State().m_stats || !(target.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_NO_DODGE_PARRY_BLOCK_ANIMS)) {
                    Units::PlayBaseAnimation(target, ANIM_SHIELD_BLOCK, ANIM_PLAY_FLAGS::PLAY_NONE);
                }

                round.hitInfo &= ~HIT_INFO_FLAGS::HIT_INFO_FLAG_AFFECTS_VICTIM;
            }

            return;
        }

        default:
            return;
    }
}

void Units::OnAttackStop(Unit unit, uint64_t previousTarget, int32_t nowDead) {
    unit.State().m_fight.m_combat.m_attacking = WOWGUID{ 0 };
    unit.State().m_fight.m_combat.m_attackSent = 0;
    unit.State().m_fight.m_stopAttackSent = 0;
    Units::ClearAttackRound(unit);

    if (!previousTarget || !nowDead) {
        return;
    }

    Unit other = Unit::Find(WOWGUID{ previousTarget });

    if (other) {
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_SCRIPTED_FACING;
        C3Vector targetPosition = other->GetPosition();
        C3Vector position = unit->GetPosition();
        unit.State().m_facing->m_scriptedFacing = CalculateFacingTo(&position, &targetPosition);
    }
}

int32_t Packet_Group_29(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT(msg);

    switch (msgId) {
        case SMSG_ATTACK_START: {
            WOWGUID attacker;
            WOWGUID victim;
            msg->Get(attacker.m_guid);
            msg->Get(victim.m_guid);
            Unit unit = Unit::Find(attacker);

            if (!unit) {
                return 0;
            }

            unit.State().m_fight.m_combat.m_attackSent = 0;
            Units::SetAttacking(unit, victim);

            if (!Units::IsActivePlayer(unit)) {
                return 1;
            }

            FrameScript_SignalEvent(SCRIPT_EVENT_PLAYER_ENTER_COMBAT, nullptr);
            CGGameUI::UpdateCombatMode();
            return 1;
        }
        case SMSG_ATTACK_STOP:
        case SMSG_COMBAT_EVENT_FAILED: {
            SmartGUID attacker;
            SmartGUID victim;
            *msg >> attacker;
            *msg >> victim;
            uint32_t faceTarget;
            msg->Get(faceTarget);
            Unit unit = Unit::Find(attacker);

            if (unit) {
                Units::OnAttackStop(unit, victim.m_guid, faceTarget);

                if (Units::IsActivePlayer(unit)) {
                    FrameScript_SignalEvent(SCRIPT_EVENT_PLAYER_LEAVE_COMBAT, nullptr);
                    CGGameUI::UpdateCombatMode();
                }
            }

            return 1;
        }
        case SMSG_ATTACKSWING_NOTINRANGE:
            SetAttackSwingError(1);
            return 0;
        case SMSG_ATTACKSWING_BADFACING:
            SetAttackSwingError(2);
            return 0;
        case SMSG_ATTACKSWING_DEADTARGET:
        case SMSG_ATTACKSWING_CANT_ATTACK: {
            Player player = ClntObjMgrGetActivePlayerObj();

            if (!player) {
                return 0;
            }

            Players::SetCombatMode(player);
            return 0;
        }
        case SMSG_ATTACKER_STATE_UPDATE: {
            ATTACKROUNDINFO info;
            info.Unpack(*msg);
            Unit attacker = Unit::Find(info.attacker);

            if (attacker) {
                if (attacker.State().m_appearance->m_sheatheState != WEAPONMODE_NORMALMODE) {
                    Units::SetSheatheState(attacker, WEAPONMODE_NORMALMODE, TRUE, FALSE);
                }

                attacker.State().m_fight.m_combat.m_attackSent = 0;
                Units::ClearAttackRound(attacker);
                Units::MakeAttackRound(attacker) = info;
                Unit victim = Unit::Find(info.victim);

                if (Units::IsActivePlayer(attacker) && victim) {
                    Players::UpdateAttackPosition(Player::From(attacker), victim);
                }

                Units::PlayAttackerRound(attacker, info);

                if (Units::AttackRound(attacker).victim == ClntObjMgrGetActivePlayer()) {
                    WOWGUID guid = attacker->m_obj->m_guid;
                    TargetAttacker(guid);
                }

                if (Units::IsAutoTracking(attacker) && !Units::IsActiveMoverTracking(attacker, 4)) {
                    Units::ClearTrackingTarget(attacker, true, true);
                }
            } else {
                Unit victim = Unit::Find(info.victim);

                if (victim) {
                    Units::PlayVictimRound(victim, info);
                }
            }

            UnitCombatLog(info);
            return 0;
        }
        case SMSG_ENVIRONMENTAL_DAMAGE_LOG: {
            uint64_t guid = 0;
            msg->Get(guid);
            uint8_t type = 0;
            msg->Get(type);
            uint32_t damage = 0;
            msg->Get(damage);
            uint32_t absorbed = 0;
            msg->Get(absorbed);
            uint32_t resisted = 0;
            msg->Get(resisted);
            Unit unit = Unit::Find(WOWGUID{ guid });

            // The type is an index into the tables of the damage kinds: an unknown one is not shown.
            if (unit && type < NUM_ENVIRONMENTAL_DAMAGE_TYPES) {
                Units::HandleEnvironmentDamage(unit, static_cast<ENVIRONMENTAL_DAMAGE_TYPE>(type), damage, absorbed, resisted);
            }

            return 1;
        }
        case SMSG_CLEAR_TARGET: {
            uint64_t guid;
            msg->Get(guid);
            CGGameUI::ClearTarget(WOWGUID{ guid }, 1);
            return 0;
        }
        default:
            STORM_ASSERT(!"Error, unrecognized message ID!");
            return 0;
    }
}
