#include "game/entities/units/UnitFieldChanges.h"
#include <cstdint>
#include <iterator>
#include <new>
#include <windows.h>
#include "engine/base/CDataStore.h"
#include "engine/console/ConsoleVar.h"
#include "engine/platform/TimeManager.h"
#include "engine/storm/storm.h"
#include "engine/ui/script/FrameScript.h"
#include "game/data/cache/CreatureStats.h"
#include "game/data/cache/CreatureStats_C.h"
#include "game/data/cache/DBCacheInstances.h"
#include "game/data/db/DBClient.h"
#include "game/data/records/ItemDisplayInfoRec.h"
#include "game/data/records/ItemRec.h"
#include "game/data/tables/CreatureLooks.h"
#include "game/entities/appearance/CharacterComponent.h"
#include "game/entities/appearance/Types.h"
#include "game/entities/effects/Effect_C.h"
#include "game/entities/effects/Missile_C.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerFieldChanges.h"
#include "game/entities/players/PlayerLook.h"
#include "game/entities/players/PlayerQuests.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/players/PlayerTalk.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAnimation.h"
#include "game/entities/units/UnitAppearance.h"
#include "game/entities/units/UnitCast.h"
#include "game/entities/units/UnitEffects.h"
#include "game/entities/units/UnitFight.h"
#include "game/entities/units/UnitInteraction.h"
#include "game/entities/units/UnitLook.h"
#include "game/entities/units/UnitMount.h"
#include "game/entities/units/UnitMoves.h"
#include "game/entities/units/UnitNamePlate.h"
#include "game/entities/units/UnitNames.h"
#include "game/entities/units/UnitPower.h"
#include "game/entities/units/UnitReactions.h"
#include "game/entities/units/UnitSound.h"
#include "game/entities/units/UnitSpellRules.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/UnitTracking.h"
#include "game/entities/units/UnitWeapons.h"
#include "game/entities/units/Units.h"
#include "game/network/Types.h"
#include "game/network/client-services/ClientServices.h"
#include "game/spells/Spell_C.h"
#include "game/ui/abilities/ClassTrainerFrame.h"
#include "game/ui/abilities/SpellBookFrame.h"
#include "game/ui/action-bars/PetInfo.h"
#include "game/ui/character/BarberShop.h"
#include "game/ui/chat/ChatFrame.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/ScriptEvents.h"
#include "game/ui/guild/GuildBankFrame.h"
#include "game/ui/input/InputControl.h"
#include "game/ui/inventory/CGBankInfo.h"
#include "game/ui/map/TaxiMapFrame.h"
#include "game/ui/quests/GossipInfo.h"
#include "game/ui/quests/QuestFrame.h"
#include "game/ui/support/Tutorial.h"
#include "game/ui/trade/MailInfo.h"
#include "game/ui/unit-frames/TotemInfo.h"
#include "game/ui/world-overlay/NamePlateFrame.h"
#include "game/ui/world-overlay/PlayerName.h"
#include "game/ui/world-overlay/WorldText.h"

int32_t AuraStateUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    if (guid == ClntObjMgrGetActivePlayer() || guid == CGGameUI::m_lockedTarget) {
        CGSpellBook::UpdateUsable();
        FrameScript_SignalEvent(SCRIPT_EVENT_PET_BAR_UPDATE_USABLE, nullptr);
    }

    return 1;
}

int32_t DisplayIDUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unit = Unit::Find(guid);

    if (unit) {
        if ((unit->m_obj->m_type & TYPE_PLAYER) && unit.State().m_appearance->m_shapeshiftSuppressed && unit.State().m_appearance->m_displayId == unit.Fields().unitFieldNativedisplayid) {
            unit.State().m_appearance->m_displayId = 0;
        }

        if (Units::IsActivePlayer(unit) && CGBarberShop::IsEnabled()) {
            CGBarberShop::DisableBarberShop();
        }

        unit->UpdateDisplayInfo(0);
    }

    return 1;
}

int32_t NPCFlagsHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unit = Unit::Find(guid);

    if (unit) {
        Units::NPCFlagChanged(unit, *static_cast<const uint32_t*>(oldValue));
    }

    return 1;
}

int32_t UnitPowerUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unitPtr = Unit::Find(guid);
    STORM_ASSERT(unitPtr);
    POWER_TYPE powerType = static_cast<POWER_TYPE>((fieldOffset - offsetof(CGUnitData, unitFieldPower)) / sizeof(uint32_t));

    if (g_predictedPowerCVar->m_intValue && (guid == ClntObjMgrGetActivePlayer() || guid == CGPetInfo::GetPet(0))) {
        int32_t power = powerType == POWER_TYPE_HEALTH ? unitPtr.Fields().unitFieldHealth : unitPtr.Fields().unitFieldPower[powerType];
        int32_t predicted = g_predictedPowerCVar->m_intValue ? unitPtr.State().m_power.m_predictedPower[powerType] : (powerType == POWER_TYPE_HEALTH ? unitPtr.Fields().unitFieldHealth : unitPtr.Fields().unitFieldPower[powerType]);

        if (power <= predicted) {
            return 1;
        }
    }

    if (powerType == POWER_TYPE_HEALTH) {
        Units::SetPredictedPower(unitPtr, powerType, unitPtr.Fields().unitFieldHealth);
        return 1;
    }

    Units::SetPredictedPower(unitPtr, powerType, unitPtr.Fields().unitFieldPower[powerType]);

    return 1;
}

int32_t UnitMaxPowerUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unitPtr = Unit::Find(guid);
    STORM_ASSERT(unitPtr);
    POWER_TYPE powerType = static_cast<POWER_TYPE>((fieldOffset - offsetof(CGUnitData, unitFieldMaxpower)) / sizeof(uint32_t));

    if (powerType == POWER_TYPE_HEALTH) {
        Units::SetPredictedPower(unitPtr, powerType, unitPtr.Fields().unitFieldHealth);
        return 1;
    }

    Units::SetPredictedPower(unitPtr, powerType, unitPtr.Fields().unitFieldPower[powerType]);

    return 1;
}

int32_t UnitDisplayPowerUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unitPtr = Unit::Find(guid);
    STORM_ASSERT(unitPtr);
    POWER_TYPE powerType = static_cast<POWER_TYPE>(unitPtr.Fields().displayPower);

    if (powerType == POWER_TYPE_HEALTH) {
        Units::SetPredictedPower(unitPtr, powerType, unitPtr.Fields().unitFieldHealth);
        return 1;
    }

    Units::SetPredictedPower(unitPtr, powerType, unitPtr.Fields().unitFieldPower[powerType]);

    return 1;
}

int32_t UnitFactionUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unit = Unit::Find(guid);

    if (unit) {
        Units::UpdateReaction(unit, false);
    }

    return 1;
}

int32_t UnitPvPFlagUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    STORM_ASSERT(oldValue);

    Unit unitPtr = Unit::Find(guid);
    STORM_ASSERT(unitPtr);

    if (unitPtr) {
        Units::OnPvPFlagChanged(unitPtr, *static_cast<const uint8_t*>(oldValue));
    }

    return 1;
}

int32_t UnitCharmedUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unit = Unit::Find(guid);

    if (unit) {
        if (unit->m_nameDesc) {
            PlayerNameTriggerNameRegenerate(unit->m_nameDesc);
        }

        if (CGNamePlateFrame* namePlate = Units::GetNamePlateFrame(unit)) {
            namePlate->UpdateNameDisplay(unit);
        }

        Units::UpdateReaction(unit, false);
        unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_CONTROLLED_BY_VIEWER;
    }

    if (*static_cast<const WOWGUID*>(oldValue) == ClntObjMgrGetActivePlayer()) {
        Spell_C_RemovePeriodicClientTrigger(guid, 0);
        return 1;
    }

    if (unit.Fields().unitFieldCharmedby == ClntObjMgrGetActivePlayer()) {
        Units::CheckApplyPeriodicClientTriggers(unit);
    }

    return 1;
}

int32_t VirtualItemIDMirrorHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unit = Unit::Find(guid);

    if (unit) {
        Units::OnVirtualItemChanged(unit, static_cast<VIRTUAL_MONSTER_SLOT>((fieldOffset - offsetof(CGUnitData, unitVirtualItemSlotId)) / sizeof(uint32_t)), *static_cast<const int32_t*>(oldValue));
    }

    return 1;
}

int32_t UnitModeUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unit = Unit::Find(guid);

    if (!unit) {
        return 1;
    }

    CreatureStats_C* stats = g_creatureDBCache.GetRecord(unit->m_obj->m_entryID, guid, CreatureQueryCallback, nullptr, false);

    if (stats) {
        Units::DestroyNamePlate(unit);
        unit.State().m_stats = stats;
        CGGameUI::UnitNameUpdate(guid);
        Script_SendUnitSignal(guid, SCRIPT_EVENT_UNIT_CLASSIFICATION_CHANGED);

        TotemInfo* totem = CGGameUI::GetTotemInfo(guid);

        if (totem) {
            totem->m_name = Units::GetUnitName(unit, nullptr, 1);
            FrameScript_SignalEvent(SCRIPT_EVENT_PLAYER_TOTEM_UPDATE, "%d", totem->m_slot + 1);
        }
    }

    return 1;
}

int32_t PetNameChangeHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unit = Unit::Find(guid);

    if (unit) {
        Units::GetUnitName(unit, nullptr, 1);

        const WOWGUID* owner = unit.Fields().unitFieldCharmedby ? &unit.Fields().unitFieldCharmedby : &unit.Fields().unitFieldSummonedby;

        if (*owner == ClntObjMgrGetActivePlayer()) {
            FrameScript_SignalEvent(SCRIPT_EVENT_LOCALPLAYER_PET_RENAMED, nullptr);
        }
    }

    return 1;
}

int32_t PetNumberChangeHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unit = Unit::Find(guid);

    if (unit) {
        Units::GetUnitName(unit, nullptr, 1);
        Units::UpdateModelScale(unit, nullptr);
        Units::DestroyNamePlate(unit);
    }

    Script_SendUnitSignal(guid, SCRIPT_EVENT_UNIT_CLASSIFICATION_CHANGED);

    if (guid == CGPetInfo::GetPet(0)) {
        FrameScript_SignalEvent(SCRIPT_EVENT_PET_UI_UPDATE, nullptr);
    }

    return 1;
}

int32_t UnitScaleUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unit = Unit::Find(guid);

    if (unit) {
        Units::HandleScaleUpdate(unit, *static_cast<const float*>(oldValue));
    }

    return 1;
}

int32_t UnitLevelUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    uint32_t oldLevel = *static_cast<const uint32_t*>(oldValue);
    Unit unit = Unit::Find(guid);

    if (unit && unit.Fields().unitFieldLevel != oldLevel) {
        Units::OnLevelChange(unit);
    }

    return 1;
}

int32_t SheatheStateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unit = Unit::Find(guid);

    if (!unit) {
        return 1;
    }

    // The field is one byte: what lies beside the old value is not part of it.
    uint32_t oldState = *static_cast<const uint8_t*>(oldValue);

    if (unit->m_obj->m_guid != ClntObjMgrGetActivePlayer() || unit.State().m_appearance->m_sheatheState == oldState) {
        Units::SetSheatheState(unit, static_cast<WEAPONMODE>(unit.Fields().sheatheState), TRUE, TRUE);
    }

    return 1;
}

int32_t UnitFlagUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    STORM_ASSERT(oldValue);

    Unit unitPtr = Unit::Find(guid);
    STORM_ASSERT(unitPtr);

    if (unitPtr) {
        Units::OnFlagChanged(unitPtr, *static_cast<const uint32_t*>(oldValue));
    }

    return 1;
}

int32_t UnitFlag2UpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    STORM_ASSERT(oldValue);

    Unit unitPtr = Unit::Find(guid);
    STORM_ASSERT(unitPtr);

    if (unitPtr) {
        Units::OnFlag2Changed(unitPtr, *static_cast<const uint32_t*>(oldValue));
    }

    return 1;
}

int32_t UnitVisFlagUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    STORM_ASSERT(oldValue);

    Unit unitPtr = Unit::Find(guid);
    STORM_ASSERT(unitPtr);

    if (unitPtr) {
        Units::OnVisFlagChanged(unitPtr, *static_cast<const uint8_t*>(oldValue));
    }

    return 1;
}

int32_t UnitHealthUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unitPtr = Unit::Find(guid);
    STORM_ASSERT(unitPtr);
    unitPtr.State().m_power.m_predictedHealth = unitPtr.Fields().unitFieldHealth;

    STORM_ASSERT(Units::GetMaxHealth(unitPtr));

    if (!(static_cast<float>(unitPtr.Fields().unitFieldHealth) / static_cast<int32_t>(unitPtr.Fields().unitFieldMaxhealth) < 0.2f) || Units::IsDeadOrGhost(unitPtr)) {
        unitPtr.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_LOW_HEALTH_BLOOD_POOL;
    } else if (unitPtr.State().m_appearance->m_bloodRec) {
        unitPtr.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_LOW_HEALTH_BLOOD_POOL;
    }

    int32_t oldHealth = *static_cast<const int32_t*>(oldValue);

    if (oldHealth > unitPtr.Fields().unitFieldHealth) {
        Units::TriggerDamageFeedback(unitPtr);
    }

    int32_t health = unitPtr.Fields().unitFieldHealth;

    if (health <= 0) {
        if (oldHealth > 0) {
            if (guid == Units::s_activeMover) {
                CGInputControl::GetActive()->UpdatePlayer(OsGetAsyncTimeMs(), 1);
            }

            Units::OnDeath(unitPtr);
        }
    } else if (oldHealth <= 0) {
        if (guid == Units::s_activeMover) {
            CGInputControl::GetActive()->UpdatePlayer(OsGetAsyncTimeMs(), 1);
        }

        Units::OnLife(unitPtr, false);
    }

    if (Units::IsActivePlayer(unitPtr)) {
        CGSpellBook::UpdateUsable();
    }

    return 1;
}

int32_t StandStateUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    if (guid != ClntObjMgrGetActivePlayer()) {
        Unit unit = Unit::Find(guid);

        if (unit) {
            Units::UpdateClientStandState(unit, Units::GetClientStandState(unit));
        }
    }

    return 1;
}

int32_t EmoteStateUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unit = Unit::Find(guid);

    if (unit) {
        Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
    }

    return 1;
}

int32_t ChannelSpellOrObjectChangeHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unit = Unit::Find(guid);

    if (unit) {
        const WOWGUID* oldObject = static_cast<const WOWGUID*>(oldValue);
        int32_t oldSpell = *reinterpret_cast<const int32_t*>(oldObject + 1);
        Units::OnChannelObjectChanged(unit, *oldObject, oldSpell);
        Units::OnChannelSpellChanged(unit, oldSpell);
    }

    return 1;
}

int32_t MountDisplayIDUpdateHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unitPtr = Unit::Find(guid);
    STORM_ASSERT(unitPtr);

    if (unitPtr) {
        Units::OnMountDisplayChanged(unitPtr, unitPtr.Fields().unitFieldMountdisplayid);
    }

    return 1;
}

int32_t DynamicFlagsChangeHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unit = Unit::Find(guid);

    if (unit) {
        Units::OnDynamicFlagsChanged(unit, *static_cast<const uint32_t*>(oldValue));
    }

    return 1;
}

void Units::OnPvPFlagChanged(Unit unit, uint8_t oldFlags) {
    if (oldFlags == unit.Fields().pvpFlags) {
        return;
    }

    Units::UpdateReaction(unit, false);

    if (Units::IsActivePlayer(unit) && (unit.Fields().pvpFlags & UNIT_PVP_FLAG_PVP)) {
        CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_PVP);
    }
}

int32_t AnimTierChangeHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unitPtr = Unit::Find(guid);
    STORM_ASSERT(unitPtr);

    if (unitPtr) {
        int32_t tier = unitPtr.Fields().animTier;

        if (tier != unitPtr.State().m_animation.m_animTier) {
            unitPtr.State().m_animation.m_animTier = tier;
        }
    }

    return 1;
}

int32_t TargetChangeHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unit = Unit::Find(guid);

    if (unit) {
        unit.State().m_fight.m_targetChangeTime = OsGetAsyncTimeMs();
    }

    return 1;
}

int32_t HoverHeightChangeHandler(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Unit unit = Unit::Find(guid);

    if (unit) {
        unit.State().m_movement->m_hoverHeight = unit.Fields().unitFieldHoverheight;
    }

    return 1;
}

bool Units::IsOwnedByActivePlayer(const WOWGUID& guid, bool* isPlayer) {
    if (guid == ClntObjMgrGetActivePlayer()) {
        *isPlayer = true;
        return true;
    }

    Unit unit = Unit::Find(guid);

    if (!unit || !Units::GetOwnerGUID(unit)->m_guid) {
        return false;
    }

    Unit owner = Unit::Find(*Units::GetOwnerGUID(unit));

    if (*Units::GetOwnerGUID(unit) == ClntObjMgrGetActivePlayer() || (owner && *Units::GetOwnerGUID(owner) == ClntObjMgrGetActivePlayer())) {
        *isPlayer = false;
        return true;
    }

    return false;
}

void Units::OnVisFlagChanged(Unit unit, uint8_t oldFlags) {
    uint8_t changed = oldFlags ^ unit.Fields().visFlags;

    if (changed & UNIT_VIS_FLAG_CREEP) {
        Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);

        Units::UpdateUnitNameText(unit);

        if (Units::IsActivePlayer(unit)) {
            FrameScript_SignalEvent(SCRIPT_EVENT_UPDATE_STEALTH, nullptr);
            CGSpellBook::UpdateUsable();
        }
    }

    if (changed & UNIT_VIS_FLAG_UNKNOWN_0) {
        Units::UpdateUnitNameText(unit);
    }
}

void Units::AddWorldXPGainText(Unit unit, int32_t xpGain) {
    char text[64] = {};
    char label[64];
    SStrCopy(label, FrameScript_GetText("XP", -1, GENDER_NOT_APPLICABLE), sizeof(label));
    SStrPrintf(text, sizeof(text), "%s: %d", label, xpGain);
    PlayerNameCreateText(unit->m_nameDesc, WT_XPGAIN, text, nullptr, nullptr);
}

void Units::OnLevelChange(Unit unit) {
    void* memory = SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0);
    CEffect* effect = memory ? new (memory) CEffect() : nullptr;
    WOWGUID guid = unit->m_obj->m_guid;
    effect->AddSpecialEffect(SPECIALEFFECT_LEVELUP, guid, CGObject_C::EffectOnceHandler);
    effect->m_flags |= CEffect::EFFECT_FLAGS::EFFECT_CALLBACK_LIFETIME;
    effect->Release();

    if (unit->m_obj->m_type & TYPE_PLAYER) {
        Players::OnLevelChange(Player::From(unit));
    } else {
        Units::UpdateModelScale(unit, nullptr);
    }

    if (CGNamePlateFrame* namePlate = Units::GetNamePlateFrame(unit)) {
        namePlate->UpdateLevelDisplay(unit);
    }
}

void Units::OnDynamicFlagsChanged(Unit unit, uint32_t oldFlags) {
    uint32_t dynamicFlags = unit.Fields().unitDynamicFlags;

    if ((oldFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_LOOTABLE) && !(dynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_LOOTABLE)) {
        Units::RemoveLootEffect(unit);
    } else if (!(oldFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_LOOTABLE) && (dynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_LOOTABLE)) {
        CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_LOOTING);
    }

    if ((oldFlags ^ unit.Fields().unitDynamicFlags) & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_DEAD) {
        Script_SendUnitSignal(unit->m_obj->m_guid, SCRIPT_EVENT_UNIT_HEALTH);
        Script_SendUnitSignal(unit->m_obj->m_guid, SCRIPT_EVENT_UNIT_MANA + unit.Fields().displayPower);

        if (unit.Fields().unitDynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_DEAD) {
            Units::OnDeath(unit);
        } else {
            Units::OnLife(unit, true);
        }
    }

    if (static_cast<int32_t>(unit.Fields().unitFieldHealth) <= 0 && (unit.Fields().unitDynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_LOOTABLE)) {
        if (unit.State().m_loot.m_lootableTime) {
            unit->ClearEffectList(0);
        }

        Units::ShowLootEffect(unit);
    }

    if ((oldFlags ^ unit.Fields().unitDynamicFlags) & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_TAPPED) {
        Script_SendUnitSignal(unit->m_obj->m_guid, SCRIPT_EVENT_UNIT_FACTION);
    }
}

static int32_t PetColorUpdateProc(WOWGUID guid, void* param) {
    Unit unit = Unit::Find(guid);

    if (!unit) {
        return 1;
    }

    const WOWGUID& owner = unit.Fields().unitFieldCharmedby ? unit.Fields().unitFieldCharmedby : unit.Fields().unitFieldCreatedby;

    if (owner == Unit::From(static_cast<CGObject_C*>(param))->m_obj->m_guid && !(unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_IMMUNE_TO_PC)) {
        Units::UpdateUnitNameColor(unit);

        Script_SendUnitSignal(unit->m_obj->m_guid, SCRIPT_EVENT_UNIT_FACTION);
    }

    return 1;
}

void Units::UpdatePetReaction(Unit unit) {
    ClntObjMgrEnumVisibleObjects(PetColorUpdateProc, unit.Object());
}

static int32_t UnitColorUpdateProc(WOWGUID guid, void* param) {
    Unit unit = Unit::Find(guid);

    if (!unit || Units::IsActivePlayer(unit)) {
        return 1;
    }

    const WOWGUID& owner = unit.Fields().unitFieldCharmedby ? unit.Fields().unitFieldCharmedby : unit.Fields().unitFieldCreatedby;

    if (owner != ClntObjMgrGetActivePlayer()) {
        Units::UpdateUnitNameColor(unit);

        Script_SendUnitSignal(unit->m_obj->m_guid, SCRIPT_EVENT_UNIT_FACTION);
    }

    return 1;
}

void Units::UpdateReaction(Unit unit, bool updatePetColors) {
    Units::UpdateUnitNameColor(unit);

    Script_SendUnitSignal(unit->m_obj->m_guid, SCRIPT_EVENT_UNIT_FACTION);

    if (Units::IsActivePlayer(unit)) {
        SendQuestGiverStatusMultipleQuery();
        ClntObjMgrEnumVisibleObjects(UnitColorUpdateProc, nullptr);
        return;
    }

    if (updatePetColors) {
        ClntObjMgrEnumVisibleObjects(PetColorUpdateProc, unit.Object());
    }

    unit->RefreshInteractIcon();
}

void Units::OnFlagChangedActivePlayer(Unit unit, uint32_t oldFlags, uint32_t changed) {
    if (changed & UNIT_FLAGS::UNIT_FLAG_STUNNED) {
        uint32_t time = OsGetAsyncTimeMs();
        CGInputControl::GetActive()->UpdatePlayer(time, 1);
    }

    if (changed & (UNIT_FLAGS::UNIT_FLAG_PACIFIED | UNIT_FLAGS::UNIT_FLAG_CONFUSED | UNIT_FLAGS::UNIT_FLAG_FLEEING | UNIT_FLAGS::UNIT_FLAG_POSSESSED)) {
        CGSpellBook::UpdateUsable();
    }

    if (changed & UNIT_FLAGS::UNIT_FLAG_IN_COMBAT) {
        CGSpellBook::UpdateUsable();
        CGGameUI::SetRegenEnabled(!(unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_IN_COMBAT));
    }

    if (changed & UNIT_FLAGS::UNIT_FLAG_ON_TAXI) {
        if (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_ON_TAXI) {
            Units::ClearTrackingTarget(unit, false, true);
        } else if (!CGGameUI::m_inCinematic) {
            CGChat::ZoneUpdate();
        }
    }
}

void Units::OnFlagChanged(Unit unit, uint32_t oldFlags) {
    uint32_t flags = unit.Fields().unitFieldFlags;
    uint32_t changed = oldFlags ^ flags;

    if (Units::IsActivePlayer(unit)) {
        Units::OnFlagChangedActivePlayer(unit, flags, changed);
    } else if (static_cast<int32_t>(unit.Fields().unitFieldHealth) > 0 && (changed & UNIT_FLAGS::UNIT_FLAG_LOOTING)) {
        Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
    }

    if (changed & UNIT_FLAGS::UNIT_FLAG_DISARMED) {
        const CGUnitVirtualItem* mainHand = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, true);

        if (mainHand && mainHand->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON) {
            const CGUnitVirtualItem* item;

            if ((unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_DISARMED) && (item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, true)) && item->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON && unit.State().m_appearance->m_sheatheState <= WEAPONMODE_NORMALMODE) {
                CCharacterComponent::RemoveHandItem(unit->m_worldModel, INVSLOT_MAINHAND, static_cast<SHEATHE_TYPE>(unit.State().m_appearance->m_sheatheState ? 0 : mainHand->m_sheatheType), false);
            } else {
                if (Units::Effects(unit).unk_0988) {
                    Units::Effects(unit).unk_0988->DeleteSelf();
                }

                Units::AddHandItem(unit, 0);
            }
        }

        const CGUnitVirtualItem* offHand = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, true);

        if (offHand && offHand->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON) {
            const CGUnitVirtualItem* item;

            if ((((unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_DISARMED) && (Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, true), !Units::IsDisarmed(unit, 0)) && (item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, true)) && item->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON) || (unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_DISARM_OFFHAND)) && unit.State().m_appearance->m_sheatheState == WEAPONMODE_NORMALMODE) {
                CCharacterComponent::RemoveHandItem(unit->m_worldModel, INVSLOT_OFFHAND, SHEATHE_NONE, false);
            } else {
                Units::AddHandItem(unit, 1);
            }
        }

        if (Units::IsActivePlayer(unit)) {
            CGSpellBook::UpdateUsable();
        }
    }

    if (changed & (UNIT_FLAGS::UNIT_FLAG_NON_ATTACKABLE_1 | UNIT_FLAGS::UNIT_FLAG_IMMUNE_TO_PC)) {
        Units::UpdateReaction(unit, false);
    }

    if (changed & UNIT_FLAGS::UNIT_FLAG_PET_IN_COMBAT) {
        const WOWGUID& owner = unit.Fields().unitFieldCharmedby ? unit.Fields().unitFieldCharmedby : unit.Fields().unitFieldSummonedby;

        if (owner == ClntObjMgrGetActivePlayer()) {
            CGPetInfo::SetIsAttackingTarget((flags & UNIT_FLAGS::UNIT_FLAG_PET_IN_COMBAT) != 0);
        }
    }

    if (changed & UNIT_FLAGS::UNIT_FLAG_SKINNABLE) {
        CGGameUI::UnitTooltipUpdate(unit->m_obj->m_guid);
    }

    if (changed & UNIT_FLAGS::UNIT_FLAG_MOUNT) {
        Script_SendUniqueSignal(unit->m_obj->m_guid, 142);
    }

    if ((changed & UNIT_FLAGS::UNIT_FLAG_UNINTERACTIBLE) && (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_UNINTERACTIBLE)) {
        CGGameUI::BreakTarget(unit->m_obj->m_guid);
    }
}

void Units::OnVirtualItemChanged(Unit unit, VIRTUAL_MONSTER_SLOT slot, int32_t oldItemId) {
    ItemRec* oldRec = g_itemDB.GetRecord(oldItemId);
    ItemRec* rec = g_itemDB.GetRecord(unit.Fields().unitVirtualItemSlotId[slot]);
    unit.State().m_weapons.m_virtualItemDisplayId[slot] = rec ? rec->m_displayInfoID : 0;
    CGUnitVirtualItem item;
    item.m_pad[0] = 0;
    item.m_pad[1] = 0;

    if (rec) {
        item.m_classID = static_cast<uint8_t>(rec->m_classID);
        item.m_subclassID = static_cast<uint8_t>(rec->m_subclassID);
        item.m_soundOverrideSubclassID = static_cast<uint8_t>(rec->m_soundOverrideSubclassID);
        item.m_material = static_cast<uint8_t>(rec->m_material);
        item.m_inventoryType = static_cast<uint8_t>(rec->m_inventoryType);
        item.m_sheatheType = static_cast<uint8_t>(rec->m_sheatheType);
    } else {
        item.m_classID = 0;
        item.m_subclassID = 0;
        item.m_soundOverrideSubclassID = 0;
        item.m_material = 0;
        item.m_inventoryType = INVTYPE_NON_EQUIP;
        item.m_sheatheType = 0;
    }

    unit.State().m_weapons.m_virtualItem[slot] = item;
    SHEATHE_TYPE sheatheType = static_cast<SHEATHE_TYPE>(oldRec ? oldRec->m_sheatheType : 0);
    // The ranged item of a unit has no place in a hand: nothing is taken off or put on for it.
    INVENTORY_SLOTS invSlot = static_cast<size_t>(slot) < std::size(Units::s_virtualItemInvSlots) ? Units::s_virtualItemInvSlots[slot] : INVSLOT_NONE;
    CCharacterComponent::RemoveHandItem(unit->m_worldModel, invSlot, sheatheType, false);

    if (slot == VIRTUAL_MONSTER_SLOT_OFFHAND) {
        CCharacterComponent::RemoveHandItem(unit->m_worldModel, Units::s_virtualItemInvSlots[1], sheatheType, true);
    }

    const CGUnitVirtualItem* current = Units::GetVirtualItem(unit, slot, false);
    ItemDisplayInfoRec displayRec;

    if (current && Units::GetVirtualItemDisplayRec(unit, slot, displayRec)) {
        MODEL_ATTACHMENT_ID link = CCharacterComponent::AddHandItem(unit->m_worldModel, &displayRec, invSlot, static_cast<SHEATHE_TYPE>(current->m_sheatheType), unit.State().m_appearance->m_sheatheState == WEAPONMODE_SHEATHEDMODE, current->m_inventoryType == INVTYPE_SHIELD, false, 0);

        if (unit.State().m_appearance->m_characterComponent) {
            unit.State().m_appearance->m_characterComponent->SetItemSlotUsingAttachSlot(ITEMSLOT_NONE, link);
        }

        Units::SetWeaponTrail(unit, unit->m_worldModel, slot);
    }
}

void Units::NPCFlagChanged(Unit unit, uint32_t oldNPCFlags) {
    uint32_t npcFlags = unit.Fields().unitNpcFlags;
    uint32_t changedNpcFlags = oldNPCFlags ^ npcFlags;

    if ((changedNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_GOSSIP) && !(npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_GOSSIP) && CGGossipInfo::s_gossip == unit->m_obj->m_guid) {
        CGGossipInfo::SetGossip(WOWGUID());
    }

    if (changedNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_QUEST_GIVER) {
        unit->RefreshInteractIcon();

        if (!(npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_QUEST_GIVER) && CGQuestInfo::m_npc == unit->m_obj->m_guid) {
            CGQuestInfo::QuestGiverFinished(0, 0, 0);
        }
    }

    if (changedNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_FLIGHT_MASTER) {
        unit->RefreshInteractIcon();

        if (!(npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_FLIGHT_MASTER) && CGTaxiMap::m_unit == unit->m_obj->m_guid) {
            CGTaxiMap::CloseMap();
        }
    }

    if ((changedNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_TRAINER) && !(npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_TRAINER) && CGClassTrainer::m_trainer == unit->m_obj->m_guid) {
        CGClassTrainer::SetTrainer(WOWGUID(), TRAINER_TYPE_GENERAL);
    }

    if ((changedNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_BANKER) && !(npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_BANKER) && CGBankInfo::m_banker == unit->m_obj->m_guid) {
        CGBankInfo::SetBanker(WOWGUID());
    }

    if ((changedNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_GUILD_BANKER) && !(npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_GUILD_BANKER) && CGGuildBankInfo::m_banker == unit->m_obj->m_guid) {
        CGGuildBankInfo::SetGuildBanker(WOWGUID());
    }

    if ((changedNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_MAILBOX) && !(npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_MAILBOX) && CGMailInfo::m_object == unit->m_obj->m_guid) {
        Players::TalkToMailbox(WOWGUID());
    }
}

void Units::HandleScaleUpdate(Unit unit, float scale) {
    BOOL growing = unit->GetScale() <= scale;
    int32_t mountDisplayId = unit.Fields().unitFieldMountdisplayid;
    int32_t updated = 0;

    if (mountDisplayId <= 0 || !(unit->m_obj->m_type & TYPE_PLAYER)) {
        updated = Units::UpdateUnitCollisionBox(unit, growing, 0);
    } else {
        const CreatureDisplayRow* displayRec = CreatureLooks::FindDisplay(mountDisplayId);

        if (displayRec) {
            const CreatureModelRow* modelRec = CreatureLooks::ModelOf(*displayRec);

            if (modelRec) {
                updated = Players::UpdateMountedCollisionBox(Player::From(unit), modelRec->mountHeight, growing);
            }
        }
    }

    if (!updated) {
        STORM_ASSERT(Units::IsActivePlayer(unit));

        CDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_CANCEL_GROWTH_AURA));
        msg.Finalize();
        ClientServices::Send2(&msg);
    }

    unit->UpdateInteractIconScale();
    Units::UpdateSelectionRadius(unit);
    unit->UpdateEffectAttachments();
}

void Units::OnFlag2Changed(Unit unit, uint32_t oldFlags) {
    uint32_t flags = unit.Fields().unitFieldFlags2;
    uint32_t changed = oldFlags ^ flags;

    if (changed & UNIT_FLAGS2::UNIT_FLAG2_FEIGN_DEATH) {
        if (flags & UNIT_FLAGS2::UNIT_FLAG2_FEIGN_DEATH) {
            if (unit->m_obj->m_guid == Units::s_activeMover) {
                CGInputControl::GetActive()->UpdatePlayer(OsGetAsyncTimeMs(), 0);
            }

            Units::CheckLoopSound(unit);
            Units::OnAiReaction(unit, AI_REACTION_SOUND_DEATH);
            Units::PlayDeathAnimation(unit, 1);
        } else {
            Units::CheckLoopSound(unit);
            Units::UpdateBaseAnimation(unit, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
        }
    }

    if ((changed & UNIT_FLAGS2::UNIT_FLAG2_COMPREHEND_LANGUAGES) && Units::IsActivePlayer(unit)) {
        CGChat::UpdateLanguages();
    }

    if ((changed & UNIT_FLAGS2::UNIT_FLAG2_MIRROR_IMAGE) && !(flags & UNIT_FLAGS2::UNIT_FLAG2_MIRROR_IMAGE)) {
        unit->UpdateDisplayInfo(1);
    }

    if (changed & UNIT_FLAGS2::UNIT_FLAG2_DISARM_OFFHAND) {
        const CGUnitVirtualItem* offHand = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, true);

        if (offHand) {
            bool hide = false;

            if ((unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_DISARMED)) {
                Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_MAINHAND, true);

                if (!Units::IsDisarmed(unit, 0)) {
                    const CGUnitVirtualItem* item = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_OFFHAND, true);

                    if (item && item->m_classID == ITEM_CLASS::ITEM_CLASS_WEAPON) {
                        hide = true;
                    }
                }
            }

            if (!hide && (unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_DISARM_OFFHAND)) {
                hide = true;
            }

            if (hide && unit.State().m_appearance->m_sheatheState <= WEAPONMODE_NORMALMODE) {
                CCharacterComponent::RemoveHandItem(unit->m_worldModel, INVSLOT_OFFHAND, static_cast<SHEATHE_TYPE>(unit.State().m_appearance->m_sheatheState ? 0 : offHand->m_sheatheType), offHand->m_inventoryType == INVTYPE_SHIELD);
            } else {
                Units::AddHandItem(unit, 1);
            }
        }

        if (Units::IsActivePlayer(unit)) {
            CGSpellBook::UpdateUsable();
        }
    }

    if (changed & UNIT_FLAGS2::UNIT_FLAG2_DISARM_RANGED) {
        if ((unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_DISARM_RANGED) && unit.State().m_appearance->m_sheatheState == WEAPONMODE_RANGEDMODE) {
            const CGUnitVirtualItem* ranged = Units::GetVirtualItem(unit, VIRTUAL_MONSTER_SLOT_RANGED, true);

            if (ranged) {
                if (ranged->m_inventoryType == INVTYPE_RANGEDRIGHT || ranged->m_inventoryType == INVTYPE_THROWN) {
                    unit->m_worldModel->DetachAllChildrenById(MODEL_ATTACHMENT_ID::ATTACH_HANDR);
                } else {
                    unit->m_worldModel->DetachAllChildrenById(MODEL_ATTACHMENT_ID::ATTACH_HANDL);
                }
            }
        } else {
            Units::AddHandItem(unit, 2);
        }

        if (Units::IsActivePlayer(unit)) {
            CGSpellBook::UpdateUsable();
        }
    }

    if ((changed & UNIT_FLAGS2::UNIT_FLAG2_FORCE_MOVEMENT) && unit->m_obj->m_guid == Units::s_activeMover) {
        CGInputControl::GetActive()->UpdatePlayer(OsGetAsyncTimeMs(), 1);
    }
}
