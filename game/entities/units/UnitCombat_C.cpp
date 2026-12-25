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
#include "game/entities/players/Player_C.h"
#include "game/entities/units/UnitCombatLog_C.h"
#include "game/entities/units/Unit_C.h"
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

const CGUnitVirtualItem* CGUnit_C::GetParryingItem(bool offhand) const {
    const CGUnitVirtualItem* item = this->GetVirtualItem(VIRTUAL_MONSTER_SLOT_MAINHAND, false);

    if (offhand || (item && item->m_classID != ITEM_CLASS::ITEM_CLASS_WEAPON)) {
        item = this->GetVirtualItem(VIRTUAL_MONSTER_SLOT_OFFHAND, false);

        if (item && item->m_classID != ITEM_CLASS::ITEM_CLASS_WEAPON && item->m_classID != ITEM_CLASS::ITEM_CLASS_ARMOR) {
            return nullptr;
        }
    }

    return item;
}

int32_t CGUnit_C::GetUnitSize() const {
    STORM_ASSERT(State().m_appearance->m_displayInfo);

    STORM_ASSERT(State().m_appearance->m_modelData);

    int32_t size = this->State().m_appearance->m_displayInfo->sizeClass;

    if (size == -1) {
        size = this->State().m_appearance->m_modelData->sizeClass;
    }

    STORM_ASSERT(size >= MONSTERSIZECLASS_SMALL);
    STORM_ASSERT(size < NUM_MONSTERSIZECLASSES);
    return size;
}

void CGUnit_C::HandleEnvironmentDamage(ENVIRONMENTAL_DAMAGE_TYPE type, int32_t damage, int32_t absorbed, int32_t resisted) {
    if (damage || absorbed || resisted) {
        WOWGUID guid = this->m_obj->m_guid;
        UnitCombatLog(guid, type, damage, absorbed, resisted);

        if (this->IsActivePlayer()) {
            uint32_t feedbackHitInfo = absorbed ? HIT_INFO_FLAGS::HIT_INFO_FLAG_FULL_ABSORB : HIT_INFO_FLAGS::HIT_INFO_FLAG_NONE;

            if (resisted) {
                feedbackHitInfo |= HIT_INFO_FLAGS::HIT_INFO_FLAG_FULL_RESIST;
            }

            WOWGUID target = this->m_obj->m_guid;
            CGGameUI::ShowCombatFeedback(target, damage, 1 << s_environmentalDamageSchools[type], feedbackHitInfo);
        }
    }

    SpellVisualKitRec* kit = g_spellVisualKitDB.GetRecord(g_environmentalDamageVisualKits[type]);

    if (kit) {
        PlaySpellVisuaKitData data(nullptr, kit, SPELL_VISUAL_KIT_CAST);
        this->PlaySpellVisualKit(data);
    }
}

const CGUnitVirtualItem* CGUnit_C::GetAttackingWeapon(COMBATHAND hand, bool requireLoadedModel) const {
    if (!this->State().m_appearance->m_sheatheState) {
        return nullptr;
    }

    const CGUnitVirtualItem* item = this->GetVirtualItem(static_cast<VIRTUAL_MONSTER_SLOT>(hand != 0), false);

    if (!item || item->m_classID != ITEM_CLASS::ITEM_CLASS_WEAPON) {
        return nullptr;
    }

    if (!requireLoadedModel) {
        return item;
    }

    CM2Model* model = this->m_worldModel;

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

void CGUnit_C::StopAttack() {
    CDataStore message;
    message.Put(static_cast<uint32_t>(CMSG_ATTACK_STOP));
    message.Finalize();
    ClientServices::Send2(&message);
    this->State().m_fight.m_stopAttackSent = 1;
}

void CGUnit_C::PlayVictimRound(const ATTACKROUNDINFO& info) {
    if (this->Fields().unitDynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_LOOTABLE) {
        return;
    }

    this->PlayVictimWorldFeedback(info);

    if (info.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_AFFECTS_VICTIM) {
        this->PlayWoundAnimKit(info.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_CRITICAL);

        if ((info.damage || (info.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_FORCE_DAMAGE_EFFECTS))
            && (info.victimState == VS_WOUND || info.victimState == VS_INTERRUPT)) {
            WOWGUID attacker = info.attacker;
            this->ShowBloodSpurt(attacker, info.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_LARGE_BLOOD_SPURT);
        }
    }

    if (this->DoNotPlayWoundAnim()) {
        uint32_t now = FrameTime::s_curTimeMs;

        if (now <= s_nextVictimImpactTime) {
            return;
        }

        s_nextVictimImpactTime = CRandom::dice_(2000, g_rndSeed) + now + 3000;
    }

    if (info.victimState == VS_PARRY) {
        C3Vector position = this->GetPosition();
        this->SetImpactKitEffect(false, &info, &position);
    } else if (info.blocked) {
        C3Vector position = this->GetPosition();
        this->SetImpactKitEffect(true, &info, &position);
    } else if (info.victimState == VS_DEFLECT) {
        C3Vector position = this->GetPosition();
        position.z += 2.0f;
        SI2::PlaySoundKit("(DONOTRENAME)ShieldWoodImpact", &position, nullptr, nullptr);
    }

    if ((info.hitInfo & (HIT_INFO_FLAGS::HIT_INFO_FLAG_FULL_ABSORB | HIT_INFO_FLAGS::HIT_INFO_FLAG_FULL_RESIST))
        || info.victimState == VS_IMMUNE) {
        C3Vector position = this->GetPosition();
        position.z += 2.0f;
        SI2::PlaySoundKit("(DONOTRENAME)AbsorbGetHit", &position, nullptr, nullptr);
    } else if (info.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_AFFECTS_VICTIM) {
        if (info.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_CRUSHING) {
            this->PlayUnitSound(UNITSOUNDTYPE_INJURYCRUSHINGBLOW, 0);
        } else if (info.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_CRITICAL) {
            this->PlayUnitSound(UNITSOUNDTYPE_INJURYCRITICAL, 0);
        } else if (!(info.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_MISS)) {
            this->PlayUnitSound(UNITSOUNDTYPE_INJURY, 0);
        }
    }
}

void CGUnit_C::PlayRangedItemPull() {
    CM2Model* ranged = this->State().m_appearance->m_rangedWeaponModel;

    if (!ranged || !ranged->IsLoaded(0, 0) || !ranged->HasSequence(ANIM_ITEM_BOWPULL)) {
        return;
    }

    if (!this->m_worldModel || !this->m_worldModel->IsLoaded(0, 0)) {
        return;
    }

    M2BoneSequenceInfo info;
    info.m_sequenceId = INVALID_ANIMATION;

    if (this->State().m_animation.m_splitBone == KEY_BONE_SPINE_LOW) {
        this->m_worldModel->GetBoneSequenceInfo(KEY_BONE_SPINE_LOW, info);

        if (info.m_sequenceId == INVALID_ANIMATION) {
            this->m_worldModel->GetBoneSequenceInfo(M2_KEY_BONE_NONE, info);
        }
    } else {
        this->m_worldModel->GetBoneSequenceInfo(M2_KEY_BONE_NONE, info);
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
    this->State().m_appearance->m_rangedWeaponModel->GetSequenceInfo(ANIM_ITEM_BOWPULL, 0, sequence);
    this->State().m_appearance->m_rangedWeaponModel->SetBoneSequence(M2_KEY_BONE_NONE, ANIM_ITEM_BOWPULL, 0, 0, static_cast<float>(static_cast<int32_t>(sequence.m_duration)) / remaining, 1, 1);
}

void CGUnit_C::OnDeathAnimate() {
    if (!this->DoNotLogDeath()) {
        UnitCombatLogUnitDead(this);
    }

    this->PlayDeathAnimation(0);

    if (!(this->m_obj->m_type & TYPE_PLAYER) || !(static_cast<CGPlayer_C*>(this)->m_player->playerFlags & PLAYER_FLAGS::PLAYER_FLAG_OUT_OF_BOUNDS)) {
        this->OnAiReaction(AI_REACTION_SOUND_DEATH);
    }

    this->KillCreatureLoopSound();

    if (this->IsActivePlayer()) {
        CGGameUI::UpdateActivePlayer();
    }
}

void CGUnit_C::ShowBloodSpurt(const WOWGUID& attacker, int32_t large) {
    UnitBloodRec* blood = this->GetBloodRecord();

    if (!blood) {
        return;
    }

    MODEL_ATTACHMENT_ID attachType = ATTACH_TORSOBLOODFRONT;
    CGUnit_C* attackerUnit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(attacker, TYPE_UNIT, __FILE__, __LINE__));

    if (attackerUnit) {
        C3Vector position = this->GetPosition();
        C3Vector attackerPosition = attackerUnit->GetPosition();
        float dx = attackerPosition.x - position.x;
        float dy = attackerPosition.y - position.y;
        float facing = UnitBase::GetRenderFacing(*this);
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
    WOWGUID source = this->m_obj->m_guid;
    effect->AddEffect(attachType, 0, nullptr, effectName, &attacker, &source, CEffect::EFFECT_FLAGS::EFFECT_CALLBACK_LIFETIME, CGObject_C::EffectOnceHandler, nullptr, 0, nullptr);
    effect->Release();
}

void CGUnit_C::ShakeCameraOnHit() {
    if (this->Fields().unitFieldPetnumber) {
        return;
    }

    const CreatureModelRow* stockModel = CreatureLooks::Stock(this->State().m_appearance->m_displayInfo, this->State().m_appearance->m_modelData);
    int32_t shakeId = stockModel ? stockModel->deathThudShakeSize : 0;

    if (shakeId) {
        C3Vector position = this->GetPosition();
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

void CGUnit_C::PlayCombatSpellMissEffects(uint32_t reason, const WOWGUID& source) {
    if ((this->Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_FEIGN_DEATH) || this->GetClientStandState() == UNIT_DEAD) {
        return;
    }

    CGUnit_C* attacker = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(source, TYPE_UNIT, __FILE__, __LINE__));
    const CGUnitVirtualItem* weapon = nullptr;

    if (attacker && attacker->State().m_appearance->m_sheatheState) {
        const CGUnitVirtualItem* item = attacker->GetVirtualItem(VIRTUAL_MONSTER_SLOT_MAINHAND, false);
        weapon = item && item->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON ? item : nullptr;
    }

    WOWGUID mover = CGUnit_C::s_activeMover;

    switch (reason) {
        case MISS_DODGED:
            this->PlayBaseAnimation(ANIM_DODGE, ANIM_PLAY_FLAGS::PLAY_NONE);
            break;

        case MISS_PARRIED: {
            this->PlayParryAnimation();
            C3Vector position = this->GetPosition();
            SI2::PlayParrySound(weapon, this->GetParryingItem(false), 0, &position, mover == source);
            break;
        }

        case MISS_BLOCKED: {
            this->PlayBaseAnimation(ANIM_SHIELD_BLOCK, ANIM_PLAY_FLAGS::PLAY_NONE);
            this->GetVirtualItem(VIRTUAL_MONSTER_SLOT_MAINHAND, false);
            const CGUnitVirtualItem* shield = this->GetVirtualItem(VIRTUAL_MONSTER_SLOT_OFFHAND, false);

            if (shield && shield->m_classID != ITEM_CLASS::ITEM_CLASS_WEAPON && shield->m_classID != ITEM_CLASS::ITEM_CLASS_ARMOR) {
                shield = nullptr;
            }

            C3Vector position = this->GetPosition();
            SI2::PlayParrySound(nullptr, shield, 0, &position, mover == source);
            break;
        }

        default:
            break;
    }
}

void CGUnit_C::PlayVictimWorldFeedback(const ATTACKROUNDINFO& info) {
    WOWGUID activePlayer = ClntObjMgrGetActivePlayer();

    if (info.meleeSpellId && info.victimState != VS_WOUND) {
        return;
    }

    VICTIMSTATES victimState = info.victimState;

    if (victimState == VS_DEFLECT) {
        WOWGUID source = info.attacker;
        this->AddWorldText(source, MISS_DEFLECTED, nullptr, false);
        CGGameUI::ShowCombatFeedbackAttackRoundInfo(&info);
        return;
    }

    if (victimState == VS_PARRY) {
        WOWGUID source = info.attacker;
        this->AddWorldText(source, MISS_PARRIED, nullptr, false);
        CGGameUI::ShowCombatFeedbackAttackRoundInfo(&info);
        return;
    }

    if (victimState == VS_EVADE) {
        WOWGUID source = info.attacker;
        this->AddWorldText(source, MISS_EVADED, nullptr, false);
        CGGameUI::ShowCombatFeedbackAttackRoundInfo(&info);
        return;
    }

    if (victimState == VS_DODGE) {
        if (info.attacker.m_guid) {
            CGUnit_C* attacker = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(info.attacker, TYPE_UNIT, __FILE__, __LINE__));

            if (attacker) {
                bool oneHand = !CGUnit_C::IsTwoHanded(attacker->GetVirtualItem(VIRTUAL_MONSTER_SLOT_MAINHAND, false));
                int32_t self = activePlayer == info.attacker || activePlayer == info.victim;
                C3Vector position = attacker->GetPosition();
                SI2::PlayMissedSound(oneHand, &position, self);
            }
        }

        WOWGUID source = info.attacker;
        this->AddWorldText(source, MISS_DODGED, nullptr, false);
        CGGameUI::ShowCombatFeedbackAttackRoundInfo(&info);
        return;
    }

    if (victimState == VS_BLOCK) {
        WOWGUID source = info.attacker;
        this->AddWorldText(source, MISS_BLOCKED, nullptr, false);
        CGGameUI::ShowCombatFeedbackAttackRoundInfo(&info);
        return;
    }

    if (victimState == VS_IMMUNE) {
        WOWGUID source = info.attacker;
        this->AddWorldText(source, MISS_IMMUNE, nullptr, false);
        CGGameUI::ShowCombatFeedbackAttackRoundInfo(&info);
        return;
    }

    if (info.damage || (info.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_FORCE_DAMAGE_EFFECTS)) {
        CGUnit_C* victim = nullptr;
        CGUnit_C* attacker = nullptr;

        if (info.attacker.m_guid) {
            attacker = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(info.attacker, TYPE_UNIT, __FILE__, __LINE__));
        }

        if (info.victim.m_guid) {
            victim = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(info.victim, TYPE_UNIT, __FILE__, __LINE__));
        }

        if (attacker && victim) {
            int32_t self = activePlayer == info.attacker || activePlayer == info.victim;
            C3Vector position = victim->GetPosition();
            SI2::PlayHitSound(attacker->GetAttackingWeapon(
                (info.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_OFFHAND) ? COMBAT_OFFHAND : COMBAT_MAINHAND, true), victim->GetImpactType(),
                info.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_CRITICAL, &position, self);
        }

        WOWGUID source = info.attacker;
        this->AddWorldDamageText(source, info.damage, nullptr, (info.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_CRITICAL) != 0, false, false);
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
        this->AddWorldText(source, reason, nullptr, false);
    }

    if (info.attacker.m_guid) {
        CGUnit_C* attacker = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(info.attacker, TYPE_UNIT, __FILE__, __LINE__));

        if (attacker) {
            bool oneHand = !CGUnit_C::IsTwoHanded(attacker->GetVirtualItem(VIRTUAL_MONSTER_SLOT_MAINHAND, false));
            int32_t self = activePlayer == info.attacker || activePlayer == info.victim;
            C3Vector position = attacker->GetPosition();
            SI2::PlayMissedSound(oneHand, &position, self);
            CGGameUI::ShowCombatFeedbackAttackRoundInfo(&info);
            return;
        }
    }

    CGGameUI::ShowCombatFeedbackAttackRoundInfo(&info);
}

// Port: the last round of a unit that attacks is in a box that exists only while the round names an attacker or a
// victim. Whatever reads the other values of a round asks first for one of the two, so a unit without box answers as
// one whose round was ended. The entity of the unit owns the box when there is one; a unit without entity frees it
// itself.
const ATTACKROUNDINFO CGUnit_C::s_noAttackRound;

ATTACKROUNDINFO& CGUnit_C::MakeAttackRound() {
    if (!this->State().m_attackRound) {
        this->State().m_attackRound = new UnitCombatRound();

        if (this->m_entity) {
            bool attached = Ecs::BoxAttach(this->m_entity, Ecs::BOX_COMBAT_ROUND, this->State().m_attackRound);
            STORM_ASSERT(attached);
            static_cast<void>(attached);
        }
    }

    return this->State().m_attackRound->m_round;
}

void CGUnit_C::ReleaseAttackRoundIfOver() {
    UnitCombatRound* round = this->State().m_attackRound;

    if (!round || round->m_held || round->m_round.attacker.m_guid || round->m_round.victim.m_guid) {
        return;
    }

    if (this->m_entity) {
        Ecs::BoxRelease(this->m_entity, Ecs::BOX_COMBAT_ROUND);
    } else {
        delete round;
    }

    this->State().m_attackRound = nullptr;
}

// Keeps the round of a unit where it is while a function reads it in place: what the function calls plays sounds,
// animations and scripts of the interface, and may end the round. The box goes at the end, when the round is over.
struct AttackRoundHold {
    CGUnit_C* m_unit;
    UnitCombatRound* m_round;

    explicit AttackRoundHold(CGUnit_C* unit) : m_unit(unit), m_round(unit->State().m_attackRound) {
        if (this->m_round) {
            this->m_round->m_held++;
        }
    }

    ~AttackRoundHold() {
        if (this->m_round) {
            this->m_round->m_held--;
            this->m_unit->ReleaseAttackRoundIfOver();
        }
    }

    AttackRoundHold(const AttackRoundHold&) = delete;
    AttackRoundHold& operator=(const AttackRoundHold&) = delete;
};

void CGUnit_C::ClearAttackRound() {
    AttackRoundHold hold(this);
    UnitCombatRound* round = hold.m_round;

    if (!round || !round->m_round.attacker.m_guid || !round->m_round.victim.m_guid) {
        return;
    }

    CGUnit_C* target = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(round->m_round.victim, TYPE_UNIT, __FILE__, __LINE__));

    if (target) {
        target->PlayVictimWorldFeedback(round->m_round);
    }

    memset(&round->m_round, 0, sizeof(ATTACKROUNDINFO));
}

void CGUnit_C::HandleCombatAnimEvent(uint32_t eventId, uint32_t data, const C3Vector* position, uint32_t time) {
    CGUnit_C* attacker = nullptr;
    CGUnit_C* target = nullptr;
    // Port: the round of the unit, read and written in place. A unit that has none reads one that names nobody, and what
    // it would write there is seen by nothing.
    AttackRoundHold hold(this);
    ATTACKROUNDINFO none;
    ATTACKROUNDINFO& round = hold.m_round ? hold.m_round->m_round : none;

    if (round.attacker) {
        attacker = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(round.attacker, TYPE_UNIT, __FILE__, __LINE__));
    }

    if (round.victim) {
        target = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(round.victim, TYPE_UNIT, __FILE__, __LINE__));
    }

    switch (eventId) {
        case M2_EVENT_ID::PlayCustomAttackSound_AH0:
        case M2_EVENT_ID::PlayCustomAttackSound_AH1:
        case M2_EVENT_ID::PlayCustomAttackSound_AH2:
        case M2_EVENT_ID::PlayCustomAttackSound_AH3:
            if (round.damage && attacker && attacker->State().m_appearance->m_soundData) {
                SE2SoundKitProperties properties;
                properties.ResetToDefaults();
                properties.m_group = SI2_SOUND_GROUP_IMPACT;

                switch (eventId) {
                    case M2_EVENT_ID::PlayCustomAttackSound_AH0:
                        SI2::PlaySoundKit(attacker->State().m_appearance->m_soundData->m_customAttack[0], position, nullptr, &properties, 0, nullptr, 1, 0);
                        break;

                    case M2_EVENT_ID::PlayCustomAttackSound_AH1:
                        SI2::PlaySoundKit(attacker->State().m_appearance->m_soundData->m_customAttack[1], position, nullptr, &properties, 0, nullptr, 1, 0);
                        break;

                    case M2_EVENT_ID::PlayCustomAttackSound_AH2:
                        SI2::PlaySoundKit(attacker->State().m_appearance->m_soundData->m_customAttack[2], position, nullptr, &properties, 0, nullptr, 1, 0);
                        break;

                    case M2_EVENT_ID::PlayCustomAttackSound_AH3:
                        SI2::PlaySoundKit(attacker->State().m_appearance->m_soundData->m_customAttack[3], position, nullptr, &properties, 0, nullptr, 1, 0);
                        break;
                }

                round.hitInfo |= HIT_INFO_FLAGS::HIT_INFO_FLAG_UNKNOWN_21;
            }

        case M2_EVENT_ID::ResolveAttackRound_CAH:
            if (attacker) {
                VICTIMSTATES victimState = attacker->AttackRound().victimState;

                if (!victimState || victimState == VS_DODGE || victimState == VS_EVADE) {
                    attacker->SetKeyBoneSequenceSpeed(attacker->m_worldModel, M2_KEY_BONE_NONE, 0.5f, 0);
                }
            } else if (!target) {
                if (this->m_obj->m_type & TYPE_PLAYER) {
                    static_cast<CGPlayer_C*>(this)->HandleSpellEventSound();
                } else {
                    const CreatureSoundDataRec* soundData = this->GetSoundData();

                    if (soundData) {
                        SI2::PlaySoundKit(soundData->m_soundExertionID, position, nullptr, nullptr, 0, nullptr, 0, 0);
                    }
                }
            }

            if (target) {
                target->PlayVictimRound(round);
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

            if (this->GetWeaponSwingType(!(round.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_OFFHAND), &swingType) && round.victimState) {
                int32_t self = CGUnit_C::s_activeMover == round.attacker || CGUnit_C::s_activeMover == round.victim;
                SI2::PlayWeaponSwooshSound(swingType, round.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_CRITICAL,
                    position, round.hitInfo & HIT_INFO_FLAGS::HIT_INFO_FLAG_MISS, self);
            }

            return;
        }

        case M2_EVENT_ID::RangedWeaponPull_BWP: {
            if (this->IsActivePlayer()) {
                SpellRec spell;

                if (!g_spellDB.GetRecord(this->State().m_spells.m_castSpellId, &spell) || !(spell.m_attributes & SPELL_ATTR0::SPELL_ATTR0_USES_RANGED_SLOT)) {
                    if (!g_spellDB.GetRecord(Spell_C_GetAutoRepeatingSpell(), &spell) || !(spell.m_attributes & SPELL_ATTR0::SPELL_ATTR0_USES_RANGED_SLOT)) {
                        return;
                    }
                }
            }

            if (this->State().m_movement->m_flags & MOVEMENTFLAG_LOCOMOTION_MASK) {
                return;
            }

            this->PlayRangedItemPull();
            const CGUnitVirtualItem* item = this->GetVirtualItem(VIRTUAL_MONSTER_SLOT_RANGED, false);

            if (!item || item->m_classID != ITEM_CLASS::ITEM_CLASS_WEAPON || (item->m_subclassID != ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_GUN && item->m_subclassID != ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_CROSSBOW)) {
                if (this->State().m_appearance->m_ammoModel && !this->State().m_appearance->m_ammoModel->m_attachParent) {
                    this->State().m_appearance->m_ammoModel->AttachToParent(this->m_worldModel, MODEL_ATTACHMENT_ID::ATTACH_HANDARROW, nullptr, 0);
                }
            }

            this->State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_RANGED_WEAPON_LOADED;
            return;
        }

        case M2_EVENT_ID::Death_DTH:
            this->PlayDeathThud();
            this->ShakeCameraOnHit();
            this->ShowLootEffect();
            return;

        case M2_EVENT_ID::CombatDefense_CPP: {
            if (!target || (target->Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_FEIGN_DEATH) || target->GetClientStandState() == UNIT_DEAD) {
                return;
            }

            VICTIMSTATES victimState = round.victimState;

            if (victimState == VS_PARRY) {
                if (!target->State().m_stats || !(target->State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_NO_DODGE_PARRY_BLOCK_ANIMS)) {
                    target->PlayParryAnimation();
                }

                round.hitInfo &= ~HIT_INFO_FLAGS::HIT_INFO_FLAG_AFFECTS_VICTIM;
            } else if (victimState == VS_DODGE || victimState == VS_DEFLECT) {
                if (!target->State().m_stats || !(target->State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_NO_DODGE_PARRY_BLOCK_ANIMS)) {
                    target->PlayBaseAnimation(ANIM_DODGE, ANIM_PLAY_FLAGS::PLAY_NONE);
                }

                round.hitInfo &= ~HIT_INFO_FLAGS::HIT_INFO_FLAG_AFFECTS_VICTIM;
            } else if (round.blocked) {
                if (!target->State().m_stats || !(target->State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_NO_DODGE_PARRY_BLOCK_ANIMS)) {
                    target->PlayBaseAnimation(ANIM_SHIELD_BLOCK, ANIM_PLAY_FLAGS::PLAY_NONE);
                }

                round.hitInfo &= ~HIT_INFO_FLAGS::HIT_INFO_FLAG_AFFECTS_VICTIM;
            }

            return;
        }

        default:
            return;
    }
}

void CGUnit_C::OnAttackStop(uint64_t previousTarget, int32_t nowDead) {
    this->State().m_fight.m_combat.m_attacking = WOWGUID{ 0 };
    this->State().m_fight.m_combat.m_attackSent = 0;
    this->State().m_fight.m_stopAttackSent = 0;
    this->ClearAttackRound();

    if (!previousTarget || !nowDead) {
        return;
    }

    CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(WOWGUID{ previousTarget }, TYPE_UNIT, __FILE__, __LINE__));

    if (unit) {
        this->State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_SCRIPTED_FACING;
        C3Vector targetPosition = unit->GetPosition();
        C3Vector position = this->GetPosition();
        this->State().m_facing->m_scriptedFacing = CalculateFacingTo(&position, &targetPosition);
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
            CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(attacker, TYPE_UNIT, __FILE__, __LINE__));

            if (!unit) {
                return 0;
            }

            unit->State().m_fight.m_combat.m_attackSent = 0;
            unit->SetAttacking(victim);

            if (!unit->IsActivePlayer()) {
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
            CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(attacker, TYPE_UNIT, __FILE__, __LINE__));

            if (unit) {
                unit->OnAttackStop(victim.m_guid, faceTarget);

                if (unit->IsActivePlayer()) {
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
            CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

            if (!player) {
                return 0;
            }

            player->SetCombatMode();
            return 0;
        }
        case SMSG_ATTACKER_STATE_UPDATE: {
            ATTACKROUNDINFO info;
            info.Unpack(*msg);
            CGUnit_C* attacker = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(info.attacker, TYPE_UNIT, __FILE__, __LINE__));

            if (attacker) {
                if (attacker->State().m_appearance->m_sheatheState != WEAPONMODE_NORMALMODE) {
                    attacker->SetSheatheState(WEAPONMODE_NORMALMODE, TRUE, FALSE);
                }

                attacker->State().m_fight.m_combat.m_attackSent = 0;
                attacker->ClearAttackRound();
                attacker->MakeAttackRound() = info;
                CGUnit_C* victim = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(info.victim, TYPE_UNIT, __FILE__, __LINE__));

                if (attacker->IsActivePlayer() && victim) {
                    static_cast<CGPlayer_C*>(attacker)->UpdateAttackPosition(victim);
                }

                attacker->PlayAttackerRound(info);

                if (attacker->AttackRound().victim == ClntObjMgrGetActivePlayer()) {
                    WOWGUID guid = attacker->m_obj->m_guid;
                    TargetAttacker(guid);
                }

                if (attacker->IsAutoTracking() && !attacker->IsActiveMoverTracking(4)) {
                    attacker->ClearTrackingTarget(true, true);
                }
            } else {
                CGUnit_C* victim = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(info.victim, TYPE_UNIT, __FILE__, __LINE__));

                if (victim) {
                    victim->PlayVictimRound(info);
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
            CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(WOWGUID{ guid }, TYPE_UNIT, __FILE__, __LINE__));

            // The type is an index into the tables of the damage kinds: an unknown one is not shown.
            if (unit && type < NUM_ENVIRONMENTAL_DAMAGE_TYPES) {
                unit->HandleEnvironmentDamage(static_cast<ENVIRONMENTAL_DAMAGE_TYPE>(type), damage, absorbed, resisted);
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
