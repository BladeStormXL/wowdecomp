#include "game/entities/players/PlayerCombat.h"
#include <cstdint>
#include <windows.h>
#include "engine/base/CDataStore.h"
#include "engine/console/ConsoleVar.h"
#include "engine/event/Event.h"
#include "engine/math/C3Vector.h"
#include "engine/models/M2Model.h"
#include "engine/storm/storm.h"
#include "engine/ui/script/FrameScript.h"
#include "game/data/cache/DBCacheInstances.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/dbc/tables.h"
#include "game/data/names/NameCache.h"
#include "game/data/records/ChrClassesRec.h"
#include "game/data/records/SpellShapeshiftFormRec.h"
#include "game/data/records/VehicleSeatRec.h"
#include "game/entities/items/Bag_C.h"
#include "game/entities/items/Items.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerBehaviour.h"
#include "game/entities/players/PlayerSpells.h"
#include "game/entities/players/PlayerStance.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/players/Players.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAnimation.h"
#include "game/entities/units/UnitAppearance.h"
#include "game/entities/units/UnitCast.h"
#include "game/entities/units/UnitFight.h"
#include "game/entities/units/UnitKeyBones.h"
#include "game/entities/units/UnitMotion.h"
#include "game/entities/units/UnitMount.h"
#include "game/entities/units/UnitMoves.h"
#include "game/entities/units/UnitReactions.h"
#include "game/entities/units/UnitSpellRules.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/UnitWeapons.h"
#include "game/entities/units/Units.h"
#include "game/network/Types.h"
#include "game/network/client-services/ClientServices.h"
#include "game/spells/Spell_C.h"
#include "game/ui/abilities/SpellBookFrame.h"
#include "game/ui/chat/ChatFrame.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/Types.h"
#include "game/ui/support/Tutorial.h"
#include "game/world/time/FrameTime.h"

uint32_t Players::s_attackSwingErrorTime;

int32_t Players::s_attackSwingError;

static uint32_t s_combatModeExitCount;

void __stdcall SignalPlayerAttackEvent(int32_t unused1) {
    FrameScript_SignalEvent(SCRIPT_EVENT_UNIT_ATTACK, "%s", "player");
}

int32_t Players::GetCombatModeFlashDuration() {
    return 500;
}

const CGUnitVirtualItem* PlayerBase::GetDefendingItem(const CGObject_C& object) {
    Player player = Player::Of(object);

    const CGBag_C* bag = player->GetBag();
    WOWGUID guid = static_cast<uint32_t>(bag->m_numSlots) > 4 ? bag->m_slots[4] : WOWGUID();
    Item item = Item::Find(guid);

    if (item) {
        return &item.State().m_look;
    }

    return UnitBase::GetDefendingItem(object);
}

void Players::SetPvpCooldownTimestamp(Player player, uint32_t flags) {
    uint32_t playerFlags = player.PlayerData().playerFlags;

    if (playerFlags & PLAYER_FLAGS::PLAYER_FLAG_PVP_DESIRED) {
        player.State().m_pvpCooldownTimestamp = 0;
    } else if (!(playerFlags & PLAYER_FLAGS::PLAYER_FLAG_PVP_TIMER_ACTIVE) || !(flags & PLAYER_FLAGS::PLAYER_FLAG_PVP_TIMER_ACTIVE)) {
        player.State().m_pvpCooldownTimestamp = FrameTime::s_curTimeMs + 300000;
    }
}

int32_t Players::GetPVPToggleTimer(Player player) {
    if (!(player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_PVP_TIMER_ACTIVE)) {
        return 300000;
    }

    uint32_t timestamp = player.State().m_pvpCooldownTimestamp;

    if (timestamp && static_cast<int32_t>(FrameTime::s_curTimeMs - timestamp) < 0) {
        return timestamp - FrameTime::s_curTimeMs;
    }

    return -1;
}

BOOL Players::IsInMelee(Player player) {
    return (player.State().m_combatMode.m_combatModeFlags & COMBAT_MODE_FLAGS::COMBAT_MODE_AUTO_COMBAT) || Units::IsInMelee(player);
}

const char* Players::GetPVPRankString(Player player, int32_t rank) {
    char token[32];
    SStrPrintf(token, sizeof(token), "PVP_RANK_%d_%d", rank, Players::GetPVPFactionIndex(player));

    return Units::GetFrameScriptText(player, token, -1);
}

void SetAttackSwingError(int32_t error) {
    Players::s_attackSwingError = error;
    Players::s_attackSwingErrorTime = FrameTime::s_curTimeMs;
}

void Players::UpdateAttackPosition(Player player, Unit target) {
    Players::s_attackSwingError = 0;
    Players::s_attackSwingErrorTime = FrameTime::s_curTimeMs;

    if (!target) {
        return;
    }

    float range = player.Fields().unitFieldCombatreach + target.Fields().unitFieldCombatreach + MELEE_COMBAT_REACH_OFFSET;

    if (range < MELEE_RANGE_MIN) {
        range = MELEE_RANGE_MIN;
    }

    range *= 4.0f;

    C3Vector targetPosition = target->GetPosition();
    C3Vector position = player->GetPosition();
    float dx = position.x - targetPosition.x;
    float dy = position.y - targetPosition.y;
    float dz = position.z - targetPosition.z;

    if (range * range <= dx * dx + dz * dz + dy * dy) {
        Units::StopAttack(player);
    }
}

void Players::SetCombatMode(Player player) {
    Players::MeleeModeLeave(player);

    if (Spell_C_GetAutoRangedCombatSpell()) {
        Spell_C_SetAutoRangedCombatSpell(0);
        int32_t autoRangedSpell = GetModalNextSpell();

        if (Spell_C_GetAutoRepeatingSpell() == autoRangedSpell) {
            Spell_C_CancelAutoRepeat(true);
        }
    }

    Spell_C_ClearLastAutoRangedCombatError();
    Players::ExitAutoCombatMode(player);

    if (static_cast<int32_t>(player.Fields().unitFieldLevel) < 2) {
        return;
    }

    if (CGTutorial::m_tutorialFlags.m_numBits && (reinterpret_cast<uint8_t*>(CGTutorial::m_tutorialFlags.m_array.m_data)[7] & 0x1)) {
        return;
    }

    uint32_t count = ++s_combatModeExitCount;

    if (IsTutorialFlagged(TUTORIAL::TUTORIAL_PLAYER_STATUS) && count > 4) {
        if (IsTutorialFlagged(TUTORIAL::TUTORIAL_SPELLS_AND_ABILITIES) && count > 10) {
            CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_ENEMY_STATUS);
        }

        CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_SPELLS_AND_ABILITIES);
    }

    CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_PLAYER_STATUS);
}

int32_t Packet_SMSG_CANCEL_COMBAT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    Player player = ClntObjMgrGetActivePlayerObj();

    if (player) {
        Players::SetCombatMode(player);
    }

    return 1;
}

void Players::CombatModeEnter(Player player, const WOWGUID& target, int32_t queueRanged, BOOL silent) {
    if (!CGGameUI::CanPerformAction(UI_ACTION::UI_ACTION_ATTACK)) {
        return;
    }

    Unit unit = Unit::Find(target);

    if (!unit) {
        return;
    }

    int32_t rangedSpell = GetModalNextSpell();

    if (Units::IsMounted(player) && !Units::MountedCombatAllowed(player)) {
        float minRange;
        float maxRange;

        if (rangedSpell) {
            Spell_C::GetSpellRange(player, rangedSpell, &minRange, &maxRange, unit.Object());
        } else {
            maxRange = Units::GetMeleeRange(player, unit);
        }

        C3Vector position = unit->GetPosition();

        if (maxRange * maxRange < Units::GetDistanceToPos(player, position)) {
            if (!silent) {
                CGGameUI::DisplayError(ERR_OUT_OF_RANGE);
            }

            return;
        }

        Units::Dismount(player);
    }

    if ((!(player.State().m_combatMode.m_combatModeFlags & COMBAT_MODE_FLAGS::COMBAT_MODE_AUTO_COMBAT) && !Units::IsInMelee(player)) || target != player.State().m_combatMode.m_combatTarget) {
        player.State().m_combatMode.m_combatModeTime = FrameTime::s_curTimeMs;
    }

    player.State().m_combatMode.m_combatTarget = target;

    if (!rangedSpell) {
        Players::MeleeModeEnter(player, target);
        return;
    }

    if (player->m_obj->m_guid != ClntObjMgrGetActivePlayer() || (player.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PACIFIED) || !CGGameUI::m_hasControl) {
        return;
    }

    if (player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_DISABLE_ATTACKS) {
        CGGameUI::DisplayError(ERR_CLIENT_LOCKED_OUT);
        return;
    }

    if (!Units::CanAttackNow(player, unit)) {
        if (Players::IsInMelee(player)) {
            Players::SetCombatMode(player);
        }

        return;
    }

    EventRegister(EVENT_ID_IDLE, Players::AutoCombatModeEventHandler);
    player.State().m_combatMode.m_combatModeFlags |= COMBAT_MODE_FLAGS::COMBAT_MODE_AUTO_COMBAT;
    CGGameUI::UpdateCombatMode();

    if (!Units::IsInMeleeRange(player, unit)) {
        if (queueRanged) {
            player.State().m_combatMode.m_combatModeFlags |= COMBAT_MODE_FLAGS::COMBAT_MODE_EXIT_WHEN_NOT_REPEATING;
        }

        player.State().m_combatMode.m_combatModeFlags |= COMBAT_MODE_FLAGS::COMBAT_MODE_AUTO_RANGED;
    }
}

void Players::ReportPVPAFK(WOWGUID guid) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_REPORT_PVP_PLAYER_AFK));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
    WOWGUID none = WOWGUID();
    NameCache* name = g_nameDBCache.GetRecord(guid.m_guid, none, nullptr, nullptr, false);

    if (name) {
        char buffer[3000];
        SStrPrintf(buffer, sizeof(buffer), FrameScript_GetFormat("REPORT_PVP_AFK_SENT", -1, GENDER_NOT_APPLICABLE), name->m_name);
        CGChat::AddChatMessage(buffer, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
    }
}

int32_t Players::GetModDamageDonePos(Player player, int32_t school) {
    if (Units::IsActivePlayer(player)) {
        return player.PlayerData().m_playerFieldModDamageDonePos[school];
    }

    return 0;
}

int32_t Players::GetModDamageDoneNeg(Player player, int32_t school) {
    if (Units::IsActivePlayer(player)) {
        return player.PlayerData().m_playerFieldModDamageDoneNeg[school];
    }

    return 0;
}

float Players::GetModDamageDonePct(Player player, int32_t school) {
    if (Units::IsActivePlayer(player)) {
        return player.PlayerData().m_playerFieldModDamageDonePct[school];
    }

    return 0.0f;
}

void Players::ExitAutoCombatMode(Player player) {
    Spell_C_SetAutoRangedCombatSpell(0);
    EventUnregister(EVENT_ID_IDLE, Players::AutoCombatModeEventHandler);
    player.State().m_combatMode.m_combatModeFlags &= ~COMBAT_MODE_FLAGS::COMBAT_MODE_AUTO_MASK;
    CGGameUI::UpdateCombatMode();
}

void Players::MeleeModeLeave(Player player) {
    if (Units::IsActivePlayer(player) && (Units::IsInMelee(player) || player.State().m_fight.m_combat.m_attackSent)) {
        Units::StopAttack(player);
        Spell_C_CancelMeleeSpells();
    }
}

static BOOL IsCastAnimation(uint32_t anim) {
    switch (anim) {
        case ANIM_ATTACK_BOW:
        case ANIM_ATTACK_RIFLE:
        case ANIM_LOAD_BOW:
        case ANIM_LOAD_RIFLE:
        case ANIM_ATTACK_THROWN:
        case ANIM_READY_THROWN:
        case ANIM_HOLD_BOW:
        case ANIM_HOLD_RIFLE:
        case ANIM_HOLD_THROWN:
        case ANIM_LOAD_THROWN:
            return 1;

        default:
            return 0;
    }
}

void Players::ToggleSheathe(Player player) {
    int32_t casting = 0;

    if (player.Fields().unitChannelSpell || (player.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING)) {
        casting = 1;
    }

    if (player->m_obj->m_guid != ClntObjMgrGetActivePlayer() || !Units::IsLocalClientControlled(player)) {
        return;
    }

    if (Units::IsMounted(player)) {
        return;
    }

    if ((player.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_STUNNED) || player.Fields().unitFieldHealth <= 0) {
        return;
    }

    if (player.State().m_fight.m_combat.m_attacking || casting || player.State().m_spells.m_castSpellId) {
        return;
    }

    if (IsCastAnimation(Units::GetCurrentTorsoAnimId(player)) || (Units::GetClientStandState(player) != UNIT_STANDING)) {
        return;
    }

    CM2Model* model = player->m_worldModel;

    if (model) {
        if (!model->IsLoaded(0, 0)) {
            return;
        }

        BOOL hasSheathe = model->HasSequence(ANIM_HIP_SHEATH);
        BOOL hasUnsheathe = model->HasSequence(ANIM_SHEATH);

        if (!hasSheathe || !hasUnsheathe || !model->HasBone(KEY_BONE_SHOULDER_R) || !model->HasBone(KEY_BONE_SHOULDER_L)) {
            return;
        }

        if (model->GetBoneSequenceId(KEY_BONE_SHOULDER_R) == ANIM_HIP_SHEATH || model->GetBoneSequenceId(KEY_BONE_SHOULDER_L) == ANIM_HIP_SHEATH || model->GetBoneSequenceId(KEY_BONE_SHOULDER_R) == ANIM_SHEATH || model->GetBoneSequenceId(KEY_BONE_SHOULDER_L) == ANIM_SHEATH) {
            return;
        }
    }

    const CGUnitVirtualItem* mainHand = Units::GetVirtualItem(player, VIRTUAL_MONSTER_SLOT_MAINHAND, false);
    const CGUnitVirtualItem* offHand = Units::GetVirtualItem(player, VIRTUAL_MONSTER_SLOT_OFFHAND, false);
    const CGUnitVirtualItem* ranged = Units::GetVirtualItem(player, VIRTUAL_MONSTER_SLOT_RANGED, false);
    ChrClassesRec* playerClass = g_chrClassesDB.GetRecord(player.Fields().classId);

    if (!playerClass || (playerClass->m_flags & ChrClassesRec::CLASS_FLAGS::HAS_RELIC_SLOT)) {
        ranged = nullptr;
    }

    switch (player.State().m_appearance->m_sheatheState) {
        case WEAPONMODE_SHEATHEDMODE:
            if (mainHand || offHand) {
                Units::SetSheatheState(player, WEAPONMODE_NORMALMODE, FALSE, FALSE);
            } else if (ranged) {
                Units::SetSheatheState(player, WEAPONMODE_RANGEDMODE, FALSE, FALSE);
            }

            if (Units::IsInMelee(player)) {
                Players::SetCombatMode(player);
            }

            break;

        case WEAPONMODE_NORMALMODE:
            if (ranged) {
                Units::SetSheatheState(player, WEAPONMODE_RANGEDMODE, FALSE, FALSE);
            } else {
                Units::SetSheatheState(player, WEAPONMODE_SHEATHEDMODE, FALSE, FALSE);
            }

            break;

        case WEAPONMODE_RANGEDMODE:
            Units::SetSheatheState(player, WEAPONMODE_SHEATHEDMODE, FALSE, FALSE);
            break;
    }
}

void Players::MeleeModeEnter(Player player, const WOWGUID& target) {
    if (!CGGameUI::CanPerformAction(UI_ACTION::UI_ACTION_ATTACK)) {
        return;
    }

    if (player->m_obj->m_guid != ClntObjMgrGetActivePlayer() || (player.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PACIFIED)) {
        return;
    }

    if (!CGGameUI::m_hasControl || (player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_DISABLE_ATTACKS)) {
        return;
    }

    Unit unit = Unit::Find(target);

    if (!unit) {
        return;
    }

    if (!Units::CanAttackNow(player, unit)) {
        if (Units::IsInMelee(player)) {
            Players::SetCombatMode(player);
        }

        return;
    }

    int16_t overrideId = static_cast<int16_t>(player.PlayerData().m_overrideSpellsID);
    OverrideSpellDataRec* overrideRec;

    if (overrideId && (overrideRec = g_overrideSpellDataDB.GetRecord(overrideId)) && !(overrideRec->m_flags & OVERRIDE_SPELL_DATA_FLAG_ALLOW_ATTACKS)) {
        return;
    }

    if (Units::IsVehiclePassengerSeated(player)) {
        WOWGUID transport;
        transport.m_guid = player->GetTransportGUID();
        Unit vehicle = Unit::Find(transport);
        VehicleSeatRec* seat;

        if (!vehicle || !(seat = Units::GetVehicleSeatRec(vehicle, player.State().m_movement->m_transportSeat)) || !(seat->m_flags & VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_CAN_ATTACK)) {
            return;
        }
    }

    Spell_C_CancelRangedSpells();

    if ((player.Fields().standState != UNIT_STANDING)) {
        Players::ChangeStandState(player, UNIT_STANDING);
    }

    CGGameUI::Target(unit->m_obj->m_guid);
    WOWGUID self = player->m_obj->m_guid;

    if (Spell_C_IsCastingInterruptedByCombat(self) && !player.State().m_fight.m_combat.m_attacking) {
        return;
    }

    if (player.State().m_fight.m_stopAttackSent || (!player.State().m_fight.m_combat.m_attacking && !player.State().m_fight.m_combat.m_attackSent)) {
        CDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_ATTACK_SWING));
        msg.Put(unit->m_obj->m_guid.m_guid);
        msg.Finalize();
        ClientServices::Send2(&msg);
        player.State().m_fight.m_combat.SetAttackSent(unit->m_obj->m_guid);
    }

    Units::SetSheatheState(player, WEAPONMODE_NORMALMODE, TRUE, FALSE);
    Spell_C_SetAutoRangedCombatSpell(0);
    Units::SpellInterrupted(player, player.State().m_spells.m_castCount, player.State().m_spells.m_castSpellId);
    Spell_C_CancelAutoRepeat(true);
    Spell_C_ClearLastAutoRangedCombatError();
    // WoWFix335 melee-swing-right-click: original ends with UpdateBaseAnimation(0x40, -1)
}

int32_t Players::AutoCombatModeEventHandler(const void* data, void* param) {
    Player player = ClntObjMgrGetActivePlayerObj();

    if (!player) {
        return 1;
    }

    Unit target = Unit::Find(CGGameUI::m_lockedTarget);

    if (!target) {
        return 1;
    }

    if (!s_cvAutoRangedCombat->m_intValue || !CGSpellBook::m_autoRangedSpell) {
        Spell_C_SetAutoRangedCombatSpell(0);
        return 1;
    }

    if (Units::IsInMeleeRange(player, target)) {
        if (!Units::IsInMelee(player)) {
            WOWGUID guid = target->m_obj->m_guid;
            Players::MeleeModeEnter(player, guid);
        }

        player.State().m_combatMode.m_combatModeFlags &= ~COMBAT_MODE_FLAGS::COMBAT_MODE_AUTO_RANGED;
        return 1;
    }

    if (Spell_C_GetAutoRepeatingSpell()) {
        return 1;
    }

    if (!Units::CanAttackNow(player, target)) {
        Players::SetCombatMode(player);
        return 1;
    }

    if (player.State().m_combatMode.m_combatModeFlags & COMBAT_MODE_FLAGS::COMBAT_MODE_EXIT_WHEN_NOT_REPEATING) {
        Players::ExitAutoCombatMode(player);
        return 1;
    }

    C3Vector toTarget = target->GetPosition() - player->GetPosition();
    float minRange;
    float maxRange;
    Spell_C::GetSpellRange(player, CGSpellBook::m_autoRangedSpell, &minRange, &maxRange, target.Object());
    float distanceSq = toTarget.y * toTarget.y + toTarget.z * toTarget.z + toTarget.x * toTarget.x;

    if (minRange * minRange < distanceSq || !Units::IsInMelee(player)) {
        if (Units::IsInMelee(player)) {
            Players::MeleeModeLeave(player);
        }

        if (!Spell_C_GetAutoRangedCombatSpell()) {
            Spell_C_SetAutoRangedCombatSpell(CGSpellBook::m_autoRangedSpell);
            player.State().m_combatMode.m_combatModeFlags |= COMBAT_MODE_FLAGS::COMBAT_MODE_AUTO_RANGED;
        }

        C3Vector direction = player.State().m_movement->GetDirection();

        if (direction.y * toTarget.y + direction.z * toTarget.z + direction.x * toTarget.x > 0.0f && !(player.State().m_movement->m_flags & (MOVEMENTFLAG_MOVE_MASK | MOVEMENTFLAG_TURN_MASK)) && maxRange * maxRange > distanceSq && Spell_C::CastSpell(CGSpellBook::m_autoRangedSpell, nullptr, target->m_obj->m_guid, false)) {
            Spell_C_ClearLastAutoRangedCombatError();
        }
    }

    return 1;
}

int32_t Players::GetAttackPowerContributionFromStat(Player player, int32_t stat, int32_t value) {
    ChrClassesRec* classRec = g_chrClassesDB.GetRecord(player.Fields().classId);

    if (!classRec) {
        return 0;
    }

    bool strengthClass = classRec->m_DamageBonusStat == 1;
    int32_t bonus = value - 10 < 0 ? 0 : value - 10;
    int32_t attackPower = 0;

    if (stat == 0) {
        attackPower = bonus;

        if (!strengthClass) {
            return 2 * bonus;
        }
    } else if (stat == 1) {
        if (strengthClass) {
            attackPower = bonus;
        }

        SpellShapeshiftFormRec* form = g_spellShapeshiftFormDB.GetRecord(Units::GetShapeshiftForm(player));

        if (form && (form->m_flags & SPELL_SHAPESHIFT_FORM_FLAG_AGILITY_TO_ATTACK_POWER)) {
            attackPower += value;
        }
    }

    return attackPower;
}

float Players::GetCombatRatingPct(Player player, int32_t rating) {
    float base = GetGameTableValue(GAME_TABLE_COMBAT_RATINGS, player.Fields().unitFieldLevel - 1, rating);
    float scalar = GetGameTableValue(GAME_TABLE_OCT_CLASS_COMBAT_RATING_SCALAR, rating + 1, player.Fields().classId - 1);

    if (base == 0.0f || scalar == 0.0f) {
        return 0.0f;
    }

    return scalar * (player.PlayerData().m_playerFieldCombatRating1[rating] / base);
}

float Players::CalcRewardHonor(Player player, float honor) {
    if (!(player->m_obj->m_type & TYPE_PLAYER)) {
        return 0.0f;
    }

    int32_t index = player.Fields().unitFieldLevel - 1;

    if (index >= g_teamContributionPointsDB.GetNumRecords()) {
        return 0.0f;
    }

    return g_teamContributionPointsDB.GetRecordByIndex(index)->m_data * honor;
}
