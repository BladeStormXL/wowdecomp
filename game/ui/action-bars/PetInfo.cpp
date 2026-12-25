#include "game/ui/action-bars/PetInfo.h"
#include "game/entities/players/Player_C.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "engine/base/CDataStore.h"
#include "engine/storm/stpl.h"
#include "game/ui/framework/GameUI.h"
#include "engine/ui/script/FrameScript.h"
#include "game/network/Types.h"
#include "game/ui/framework/Types.h"
#include "game/network/client-services/ClientServices.h"
#include "game/spells/Spell_C.h"
#include "game/spells/SpellEnums.h"
#include "game/data/db/DBClient.h"
#include "game/data/records/SpellRec.h"
#include "game/ui/abilities/SpellBookFrame.h"
#include "game/ui/abilities/ClassTrainerFrame.h"
#include "game/data/records/SummonPropertiesRec.h"
#include "game/entities/units/AuraData.h"
#include "game/ui/action-bars/ActionBarFrame.h"
#include "game/ui/abilities/TalentInfo.h"
#include "game/ui/framework/ScriptEvents.h"
#include "game/entities/vehicles/Vehicle_C.h"
#include "game/data/records/VehicleSeatRec.h"
#include "engine/platform/TimeManager.h"
#include "game/entities/vehicles/VehiclePassenger_C.h"
#include "game/ui/character/StableInfo.h"
#include "game/world/time/FrameTime.h"
#include "engine/storm/storm.h"
#include "third-party/lua-5.1/src/lauxlib.h"
#include "third-party/lua-5.1/src/lua.h"
#include "game/entities/units/Unit_C.h"
#include <cfloat>
#include <cstdint>
#include "engine/ui/script/FrameScript_Object.h"
#include "game/data/records/CreatureFamilyRec.h"
#include "game/data/records/SpellIconRec.h"
#include "game/entities/units/Unit.h"
#include "game/data/records/ItemPetFoodRec.h"
#include "game/data/records/TalentTabRec.h"
#include "game/data/records/PetPersonalityRec.h"
#include "game/data/names/DeclinedNames.h"
#include "game/data/names/ValidateName.h"
#include "game/app/Client.h"
#include "engine/ui/xml/LoadXML.h"
#include "game/sound/SoundInterface2.h"

int32_t CGPetInfo::m_attackingTarget;

int32_t CGPetInfo::m_possessSpell;

uint8_t CGPetInfo::m_comboPoints;

WOWGUID CGPetInfo::m_comboTarget;

TSGrowableArray<WOWGUID> s_pets;

PetAction CGPetInfo::m_actions[NUM_PET_ACTION_SLOTS];

uint32_t CGPetInfo::m_petMode;

static const char s_petModeTokens[NUM_PET_MODES][32] = { "PASSIVE", "DEFENSIVE", "AGGRESSIVE" };

static const char s_petOrdersTokens[NUM_PET_ORDERS][32] = { "WAIT", "FOLLOW", "ATTACK", "DISMISS" };

uint32_t CGPetInfo::m_expirationTime;

WOWGUID CGPetInfo::m_pet;

uint32_t CGPetInfo::m_petBarState;

static TSGrowableArray<PetAction> s_petSpellActions;

void PetAction::SetAutocast(bool enable) {
    if (enable) {
        this->m_action |= AutocastFlags::AUTOCAST_ENABLED;
    } else {
        this->m_action &= ~AutocastFlags::AUTOCAST_ENABLED;
    }
}

void CGPetInfo::ShowGrid() {
    FrameScript_SignalEvent(SCRIPT_EVENT_PET_BAR_SHOWGRID, nullptr);
}

void CGPetInfo::HideGrid() {
    FrameScript_SignalEvent(SCRIPT_EVENT_PET_BAR_HIDEGRID, nullptr);
}

WOWGUID CGPetInfo::GetPet(uint32_t index) {
    if (index >= s_pets.m_count) {
        return WOWGUID();
    }

    return s_pets.m_data[index];
}

void CGPetInfo::PetClearTarget() {
    if (!CGPetInfo::m_attackingTarget) {
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_PET_STOP_ATTACK));
    msg.Put(CGPetInfo::GetPet(0).m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
    CGPetInfo::m_attackingTarget = 0;
}

uint8_t CGPetInfo::GetComboPoints(WOWGUID target) {
    if (!target) {
        target = CGGameUI::m_lockedTarget;
    }

    if (target == CGPetInfo::m_comboTarget) {
        return CGPetInfo::m_comboPoints;
    }

    return 0;
}

void SendRequestPetInfo() {
    CGPetInfo::SetPet(WOWGUID(), 0, 0);
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (!player) {
        return;
    }

    const WOWGUID& pet = player->Fields().unitFieldCharm ? player->Fields().unitFieldCharm : player->Fields().unitFieldSummon;

    if (!pet) {
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_REQUEST_PET_INFO));
    msg.Finalize();
    ClientServices::Send2(&msg);
    CGPetInfo::FindPossessedSpell();
}

const char* CGPetInfo::GetModeToken(uint32_t id) {
    STORM_ASSERT(id < ARRSIZE(s_petModeTokens));
    return s_petModeTokens[id];
}

const char* CGPetInfo::GetOrdersToken(uint32_t id) {
    STORM_ASSERT(id < ARRSIZE(s_petOrdersTokens));
    return s_petOrdersTokens[id];
}

void CGPetInfo::UpdateCooldowns() {
    FrameScript_SignalEvent(SCRIPT_EVENT_PET_BAR_UPDATE_COOLDOWN, nullptr);
}

WOWGUID CGPetInfo::GetTarget() {
    CGUnit_C* pet = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(CGPetInfo::GetPet(0), TYPE_UNIT, __FILE__, __LINE__));

    if (pet) {
        return pet->Fields().unitFieldTarget;
    }

    return WOWGUID();
}

void CGPetInfo::SetPetCount(uint32_t count) {
    s_pets.SetCount(count);
}

int32_t CGPetInfo::PetActionSlotUsable(const PetAction* action) {
    if (!action) {
        return 1;
    }

    uint32_t kind = (action->m_action >> 24) & PetAction::PackingMasks::KIND_VALUE_MASK;

    if (kind != PetAction::Kind::SPELL && (kind <= PetAction::Kind::ORDER || kind > PetAction::Kind::UNKNOWN_17)) {
        return CGPetInfo::PetActionsUsable(false) ? 1 : 0;
    }

    if (!CGPetInfo::PetActionsUsable(true)) {
        return 0;
    }

    SpellRec spell;

    if (!g_spellDB.GetRecord(action->m_action & PetAction::PackingMasks::ID_MASK, &spell)) {
        return 0;
    }

    uint32_t count = s_pets.m_count;
    uint32_t stunned = 0;
    uint32_t pacified = 0;
    uint32_t silenced = 0;
    uint32_t unusable = 0;

    if (!count) {
        return 1;
    }

    for (uint32_t i = 0; i < count; i++) {
        CGUnit_C* pet = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(CGPetInfo::GetPet(i), TYPE_UNIT, __FILE__, __LINE__));

        if (!pet) {
            return 0;
        }

        if (!(spell.m_attributesExE & SPELL_ATTR5::SPELL_ATTR5_ALLOW_WHILE_STUNNED) && (pet->Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_STUNNED)) {
            stunned++;
        } else if (!(spell.m_attributesExE & SPELL_ATTR5::SPELL_ATTR5_ALLOW_WHILE_FLEEING) && (pet->Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_FLEEING)) {
            pacified++;
        } else if (!(spell.m_attributesExE & SPELL_ATTR5::SPELL_ATTR5_ALLOW_WHILE_CONFUSED) && (pet->Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_CONFUSED)) {
            silenced++;
        }

        WOWGUID target = pet->Fields().unitFieldTarget;

        if (!Spell_C_IsUsableAction(pet, &spell, target, nullptr, true)) {
            unusable++;
        }
    }

    if ((stunned && stunned == count) || (pacified && pacified == count) || (silenced && silenced == count) || (unusable && unusable == count)) {
        return 0;
    }

    return 1;
}

BOOL CGPetInfo::IsAttackAction(uint32_t index) {
    const PetAction* action = GetPetAction(index);

    if (action && action->m_action && (action->m_action & PetAction::PackingMasks::KIND_MASK) == PetAction::PackedKind::PACKED_ORDER && (action->m_action & PetAction::PackingMasks::ID_MASK) == PET_ORDER_ATTACK) {
        return 1;
    }

    return 0;
}

void CGPetInfo::InitializeGame() {
    CGPetInfo::m_pet = WOWGUID();
    CGPetInfo::m_expirationTime = 0;
    CGPetInfo::m_petBarState = 0;
    CGPetInfo::m_comboTarget = WOWGUID();
    CGPetInfo::m_comboPoints = 0;
    CGPetInfo::SetPetCount(0);
    ClientServices::SetMessageHandler(SMSG_PET_SPELLS_MESSAGE, Packet_SMSG_PET_SPELLS, nullptr);
    ClientServices::SetMessageHandler(SMSG_PET_LEARNED_SPELLS, Packet_Group_7, nullptr);
    ClientServices::SetMessageHandler(SMSG_PET_UNLEARNED_SPELLS, Packet_Group_7, nullptr);
    ClientServices::SetMessageHandler(SMSG_PET_MODE, Packet_SMSG_PET_MODE, nullptr);
    ClientServices::SetMessageHandler(SMSG_PET_ACTION_FEEDBACK, Packet_SMSG_PET_ACTION_FEEDBACK, nullptr);
    ClientServices::SetMessageHandler(SMSG_PET_BROKEN, Packet_SMSG_PET_BROKEN, nullptr);
    ClientServices::SetMessageHandler(SMSG_PET_RENAMEABLE, Packet_SMSG_PET_RENAMEABLE, nullptr);
    ClientServices::SetMessageHandler(SMSG_PET_UPDATE_COMBO_POINTS, Packet_SMSG_PET_UPDATE_COMBO_POINTS, nullptr);
    ClientServices::SetMessageHandler(SMSG_PET_GUIDS, Packet_SMSG_PET_GUIDS, nullptr);
}

BOOL CGPetInfo::IsPetBarUsed() {
    if (!s_pets.Count() || !s_pets.m_data[0]) {
        return 0;
    }

    CGUnit_C* pet = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(s_pets.m_data[0], TYPE_UNIT, __FILE__, __LINE__));
    return !pet || (pet->IsPetBarUsed() && pet->Fields().unitFieldHealth > 0 && (!CGPetInfo::m_petBarState || CGPetInfo::m_possessSpell || pet->CanGainXP()));
}

PetAction* CGPetInfo::FindSpellByID(int32_t spellId) {
    for (uint32_t i = 0; i < NUM_PET_ACTION_SLOTS; i++) {
        uint32_t action = CGPetInfo::m_actions[i].m_action;
        uint32_t kind = (action >> 24) & PetAction::PackingMasks::KIND_VALUE_MASK;

        if ((kind == PetAction::Kind::SPELL || (kind >= PetAction::Kind::UNKNOWN_8 && kind <= PetAction::Kind::UNKNOWN_17)) && static_cast<int32_t>(action & PetAction::PackingMasks::ID_MASK) == spellId) {
            return &CGPetInfo::m_actions[i];
        }
    }

    return nullptr;
}

void CGPetInfo::SetPossessedSpell(int32_t spellId) {
    int32_t previous = CGPetInfo::m_possessSpell;
    CGPetInfo::m_possessSpell = spellId;

    if (spellId) {
        CGPetInfo::m_petBarState = 1;
    }

    if (previous != spellId) {
        FrameScript_SignalEvent(SCRIPT_EVENT_UPDATE_BONUS_ACTIONBAR, nullptr);
    }
}

PetAction* CGPetInfo::GetPetSpellAction(int32_t spellId) {
    for (uint32_t i = s_petSpellActions.m_count; i; ) {
        i--;

        if ((s_petSpellActions.m_data[i].m_action & PetAction::PackingMasks::ID_MASK) == static_cast<uint32_t>(spellId)) {
            return &s_petSpellActions.m_data[i];
        }
    }

    return nullptr;
}

void CGPetInfo::UpdatePetSpellAction(const PetAction* action) {
    uint32_t value = action->m_action;

    if ((value & PetAction::PackingMasks::KIND_MASK) != PetAction::PackedKind::PACKED_SPELL) {
        return;
    }

    for (uint32_t i = s_petSpellActions.m_count; i; ) {
        i--;

        if ((s_petSpellActions.m_data[i].m_action & PetAction::PackingMasks::IDENTITY_MASK) == (value & PetAction::PackingMasks::IDENTITY_MASK)) {
            s_petSpellActions.m_data[i].m_action = value;
            return;
        }
    }
}

int32_t Packet_Group_7(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    char name[512];
    uint32_t spellId;

    switch (msgId) {
        case SMSG_PET_LEARNED_SPELLS: {
            msg->Get(spellId);
            SpellRec spell;

            if (g_spellDB.GetRecord(spellId, &spell)) {
                if (*spell.m_nameSubtext_lang) {
                    SStrPrintf(name, sizeof(name), "%s (%s)", spell.m_name_lang, spell.m_nameSubtext_lang);
                } else {
                    SStrCopy(name, spell.m_name_lang, sizeof(name));
                }

                CGGameUI::DisplayError(static_cast<UIErrors>(ERR_PET_LEARN_SPELL_S + ((spell.m_attributes & SPELL_ATTR0::SPELL_ATTR0_IS_ABILITY) != 0)), name);
            }

            break;
        }

        case SMSG_PET_UNLEARNED_SPELLS: {
            msg->Get(spellId);
            SpellRec spell;

            if (g_spellDB.GetRecord(spellId, &spell)) {
                if (*spell.m_nameSubtext_lang) {
                    SStrPrintf(name, sizeof(name), "%s (%s)", spell.m_name_lang, spell.m_nameSubtext_lang);
                } else {
                    SStrCopy(name, spell.m_name_lang, sizeof(name));
                }

                CGGameUI::DisplayError(ERR_PET_SPELL_UNLEARNED_S, name);
            }

            break;
        }

        default: {
            return 0;
        }
    }

    return 1;
}

int32_t Packet_SMSG_PET_ACTION_FEEDBACK(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint8_t feedback;
    msg->Get(feedback);

    switch (feedback) {
        case PET_ACTION_FEEDBACK::PET_FEEDBACK_DEAD: {
            CGGameUI::DisplayError(ERR_PET_SPELL_DEAD);
            break;
        }

        case PET_ACTION_FEEDBACK::PET_FEEDBACK_NO_TARGET: {
            uint32_t spellId = 0;
            msg->Get(spellId);
            SpellRec spell;
            UIErrors error = ERR_NO_ATTACK_TARGET;

            if (g_spellDB.GetRecord(spellId, &spell) && SpellRec::IsHelpfulOrHarmful(&spell) == SPELL_DISPOSITION_HELPFUL) {
                error = ERR_GENERIC_NO_VALID_TARGETS;
            }

            CGGameUI::DisplayError(error);
            Spell_C_PetSpellFailedUpdateCooldowns(spellId);
            break;
        }

        case PET_ACTION_FEEDBACK::PET_FEEDBACK_INVALID_TARGET: {
            CGGameUI::DisplayError(ERR_INVALID_ATTACK_TARGET);
            uint32_t spellId = 0;
            msg->Get(spellId);
            Spell_C_PetSpellFailedUpdateCooldowns(spellId);
            break;
        }

        case PET_ACTION_FEEDBACK::PET_FEEDBACK_NO_PATH: {
            CGGameUI::DisplayError(ERR_PET_SPELL_NOPATH);
            break;
        }
    }

    return 1;
}

int32_t CGPetInfo::SetAction(uint32_t index, const PetAction& action, int32_t save) {
    STORM_ASSERT(index < ARRSIZE(m_actions));

    if (!CGGameUI::CanPerformAction(UI_ACTION::UI_ACTION_ACTION_MANIPULATION) || (save && !CGPetInfo::PetActionsUsable(false))) {
        return 0;
    }

    if (action.m_action == CGPetInfo::m_actions[index].m_action) {
        return 0;
    }

    if ((action.m_action & PetAction::PackingMasks::KIND_MASK) == PetAction::PackedKind::PACKED_SPELL) {
        SpellRec spell;

        if (g_spellDB.GetRecord(action.m_action & PetAction::PackingMasks::ID_MASK, &spell) && (spell.m_attributes & SPELL_ATTR0::SPELL_ATTR0_PASSIVE)) {
            return 0;
        }
    }

    int32_t swap = -1;

    if ((action.m_action & PetAction::PackingMasks::KIND_MASK) != PetAction::PackedKind::PACKED_SPELL || (action.m_action & PetAction::PackingMasks::ID_MASK)) {
        for (uint32_t i = 0; i < NUM_PET_ACTION_SLOTS; i++) {
            if ((CGPetInfo::m_actions[i].m_action & PetAction::PackingMasks::IDENTITY_MASK) == (action.m_action & PetAction::PackingMasks::IDENTITY_MASK) && i != index) {
                CGPetInfo::m_actions[i].m_action = 0;
                swap = i;
                break;
            }
        }
    }

    if (swap < 0) {
        uint32_t kind = (CGPetInfo::m_actions[index].m_action >> 24) & PetAction::PackingMasks::KIND_VALUE_MASK;

        if (kind == PetAction::Kind::MODE || kind == PetAction::Kind::ORDER) {
            for (uint32_t i = 0; i < NUM_PET_ACTION_SLOTS; i++) {
                uint32_t slotType = (CGPetInfo::m_actions[i].m_action >> 24) & PetAction::PackingMasks::KIND_VALUE_MASK;

                if (slotType != PetAction::Kind::MODE && slotType != PetAction::Kind::ORDER && !(CGPetInfo::m_actions[i].m_action & PetAction::PackingMasks::ID_MASK)) {
                    swap = i;
                    break;
                }
            }

            if (swap < 0) {
                return 0;
            }
        }
    }

    if (swap >= 0) {
        CGPetInfo::m_actions[swap] = CGPetInfo::m_actions[index];
    }

    CGPetInfo::m_actions[index] = action;

    if (save) {
        CDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_PET_SET_ACTION));
        msg.Put(CGPetInfo::GetPet(0).m_guid);

        if (swap >= 0) {
            msg.Put(static_cast<uint32_t>(swap));
            msg.Put(CGPetInfo::m_actions[swap].m_action);
        }

        msg.Put(index);
        msg.Put(CGPetInfo::m_actions[index].m_action);
        msg.Finalize();
        ClientServices::Send2(&msg);
        FrameScript_SignalEvent(SCRIPT_EVENT_PET_BAR_UPDATE, nullptr);
    }

    return swap < 0;
}

void CGPetInfo::SetAutocast(uint32_t index, BOOL enable) {
    if (!CGGameUI::CanPerformAction(UI_ACTION::UI_ACTION_CAST_SPELL) || !CGPetInfo::PetActionsUsable(false)) {
        return;
    }

    PetAction* action = &CGPetInfo::m_actions[index];

    if (action && (action->m_action & PetAction::AutocastFlags::AUTOCAST_ALLOWED)) {
        action->SetAutocast(enable < 0 ? !(action->m_action & PetAction::AutocastFlags::AUTOCAST_ENABLED) : enable != 0);
        CGPetInfo::UpdatePetSpellAction(action);
        CDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_PET_SET_ACTION));
        msg.Put(CGPetInfo::GetPet(0).m_guid);
        msg.Put(index);
        msg.Put(CGPetInfo::m_actions[index].m_action);
        msg.Finalize();
        ClientServices::Send2(&msg);
    }

    FrameScript_SignalEvent(SCRIPT_EVENT_PET_BAR_UPDATE, nullptr);
}

void CGPetInfo::SetSpellAutocast(int32_t spellId, BOOL enable) {
    if (!CGGameUI::CanPerformAction(UI_ACTION::UI_ACTION_CAST_SPELL) || !CGPetInfo::PetActionsUsable(false)) {
        return;
    }

    PetAction* action = CGPetInfo::GetPetSpellAction(spellId);
    STORM_ASSERT(action);

    if (!action || !(action->m_action & PetAction::AutocastFlags::AUTOCAST_ALLOWED)) {
        return;
    }

    if (enable < 0) {
        enable = !(action->m_action & PetAction::AutocastFlags::AUTOCAST_ENABLED);
    }

    action->SetAutocast(enable != 0);

    for (uint32_t i = 0; i < NUM_PET_ACTION_SLOTS; i++) {
        if (!((action->m_action ^ CGPetInfo::m_actions[i].m_action) & PetAction::PackingMasks::IDENTITY_MASK)) {
            if (action->m_action & PetAction::AutocastFlags::AUTOCAST_ENABLED) {
                CGPetInfo::m_actions[i].m_action |= PetAction::AutocastFlags::AUTOCAST_ENABLED;
            } else {
                CGPetInfo::m_actions[i].m_action &= ~PetAction::AutocastFlags::AUTOCAST_ENABLED;
            }
        }
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_PET_SPELL_AUTOCAST));
    msg.Put(CGPetInfo::GetPet(0).m_guid);
    msg.Put(static_cast<uint32_t>(spellId));
    msg.Put(static_cast<uint8_t>((action->m_action & PetAction::AutocastFlags::AUTOCAST_ENABLED) != 0));
    msg.Finalize();
    ClientServices::Send2(&msg);

    FrameScript_SignalEvent(SCRIPT_EVENT_PET_BAR_UPDATE, nullptr);
}

void CGPetInfo::SetPetMode(uint32_t mode) {
    STORM_ASSERT(mode < 256);
    CGPetInfo::m_petMode = mode | (CGPetInfo::m_petMode & ~PET_MODE_MASK);
    FrameScript_SignalEvent(SCRIPT_EVENT_PET_BAR_UPDATE, nullptr);
}

void CGPetInfo::SetPetOrders(uint32_t orders) {
    STORM_ASSERT(orders < 256);
    CGPetInfo::m_petMode = (orders << PET_ORDERS_SHIFT) | (CGPetInfo::m_petMode & (PET_MODE_FLAG_UNKNOWN_27 | PET_MODE_MASK));
    FrameScript_SignalEvent(SCRIPT_EVENT_PET_BAR_UPDATE, nullptr);
}

bool CGPetInfo::PetActionsUsable(bool ignoreControl) {
    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

    if (!player || player->Fields().unitFieldCharmedby.m_guid) {
        return false;
    }

    if (player->GetFarSightGuid() && player->GetFarSightGuid() != CGPetInfo::GetPet(0).m_guid) {
        return false;
    }

    for (uint32_t i = 0; i < s_pets.m_count; i++) {
        CGUnit_C* pet = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(CGPetInfo::GetPet(i), TYPE_UNIT, __FILE__, __LINE__));

        if (!pet) {
            continue;
        }

        const WOWGUID& owner = pet->Fields().unitFieldCharmedby.m_guid ? pet->Fields().unitFieldCharmedby : pet->Fields().unitFieldSummonedby;

        if (owner == ClntObjMgrGetActivePlayer() && (ignoreControl || pet->IsControllable())) {
            if (!(CGPetInfo::m_petMode & CGPetInfo::PET_MODE_FLAG_UNKNOWN_27)) {
                return true;
            }

            if (player->GetTransportGUID() == pet->m_obj->m_guid.m_guid) {
                return true;
            }
        }
    }

    return false;
}

void CGPetInfo::SendPetAction(const PetAction& action, const WOWGUID& target, BOOL useGiven) {
    if (!CGGameUI::CanPerformAction(UI_ACTION::UI_ACTION_CAST_SPELL)) {
        return;
    }

    WOWGUID actionTarget = (useGiven || target.m_guid) ? target : CGGameUI::m_lockedTarget;

    switch ((action.m_action >> 24) & PetAction::PackingMasks::KIND_VALUE_MASK) {
        case PetAction::Kind::SPELL:
        case PetAction::Kind::UNKNOWN_8:
        case PetAction::Kind::UNKNOWN_9:
        case PetAction::Kind::UNKNOWN_10:
        case PetAction::Kind::UNKNOWN_11:
        case PetAction::Kind::UNKNOWN_12:
        case PetAction::Kind::UNKNOWN_13:
        case PetAction::Kind::UNKNOWN_14:
        case PetAction::Kind::UNKNOWN_15:
        case PetAction::Kind::UNKNOWN_16:
        case PetAction::Kind::UNKNOWN_17: {
            if (!CGPetInfo::PetActionsUsable(true)) {
                return;
            }

            SpellRec spell;

            if (!g_spellDB.GetRecord(action.m_action & PetAction::PackingMasks::ID_MASK, &spell)) {
                return;
            }

            CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

            if (!player) {
                return;
            }

            CGUnit_C* pet = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(CGPetInfo::GetPet(0), TYPE_UNIT, __FILE__, __LINE__));

            if (Spell_C_IsActiveSpell(&spell, pet)) {
                if (!Spell_C_WasSpellRecentlyUsed(spell.m_ID, 1)) {
                    Spell_C_CancelAura(&spell, pet, -1);
                }

                return;
            }

            uint32_t pacified = 0;
            uint32_t silenced = 0;
            uint32_t disarmed = 0;

            if (s_pets.m_count) {
                for (uint32_t i = 0; i < s_pets.m_count; i++) {
                    CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(CGPetInfo::GetPet(i), TYPE_UNIT, __FILE__, __LINE__));

                    if (!unit) {
                        return;
                    }

                    if (!(spell.m_attributesExE & SPELL_ATTR5::SPELL_ATTR5_ALLOW_WHILE_STUNNED) && (unit->Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_STUNNED)) {
                        pacified++;
                    } else if (!(spell.m_attributesExE & SPELL_ATTR5::SPELL_ATTR5_ALLOW_WHILE_FLEEING) && (unit->Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_FLEEING)) {
                        silenced++;
                    } else if (!(spell.m_attributesExE & SPELL_ATTR5::SPELL_ATTR5_ALLOW_WHILE_CONFUSED) && (unit->Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_CONFUSED)) {
                        disarmed++;
                    }
                }

                if ((pacified && pacified == s_pets.m_count) || (silenced && silenced == s_pets.m_count) || (disarmed && disarmed == s_pets.m_count)) {
                    return;
                }
            }

            if (!(spell.m_attributesExD & SPELL_ATTR4::SPELL_ATTR4_ALLOW_CLIENT_TARGETING) && player->GetPossessedUnit() != pet) {
                Spell_C_StartSpellCooldown(&spell, pet);
                break;
            }

            Spell_C_CastSpell(pet, spell.m_ID, nullptr, actionTarget, nullptr, false);
            return;
        }

        case PetAction::Kind::MODE:
            if (!CGPetInfo::PetActionsUsable(false)) {
                return;
            }

            CGPetInfo::SetPetMode(action.m_action & PetAction::PackingMasks::ID_MASK);
            break;

        case PetAction::Kind::ORDER: {
            if (!CGPetInfo::PetActionsUsable(false)) {
                return;
            }

            int32_t orders = action.m_action & PetAction::PackingMasks::ID_MASK;

            if (orders <= PET_ORDER_FOLLOW) {
                CGPetInfo::SetPetOrders(orders);
                break;
            }

            if (orders != PET_ORDER_ATTACK) {
                break;
            }

            for (uint32_t i = 0; i < s_pets.m_count; i++) {
                CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(CGPetInfo::GetPet(i), TYPE_UNIT, __FILE__, __LINE__));

                if (unit && unit->VerifyAttackIconPressed(&actionTarget, useGiven, 1, true, false)) {
                    CGPetInfo::m_attackingTarget = 1;
                }
            }

            if (!CGPetInfo::m_attackingTarget) {
                return;
            }

            FrameScript_SignalEvent(SCRIPT_EVENT_PET_BAR_UPDATE, nullptr);
            break;
        }

        default:
            if (!CGPetInfo::PetActionsUsable(false)) {
                return;
            }

            break;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_PET_ACTION));
    msg.Put(CGPetInfo::GetPet(0).m_guid);
    msg.Put(action.m_action);
    msg.Put(actionTarget.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void CGPetInfo::PlaceAction(const PetAction& action, uint32_t index) {
    PetAction* current = GetPetAction(index);
    PetAction previous;
    previous.m_action = current ? current->m_action : 0;

    if (CGPetInfo::SetAction(index, action, 1)) {
        CGGameUI::SetCursorPetAction(&previous);
    }
}

void CGPetInfo::PickupAction(uint32_t index, int32_t sendToServer) {
    if (index < NUM_PET_ACTION_SLOTS) {
        PetAction action;
        action.m_action = CGPetInfo::m_actions[index].m_action & PetAction::PackingMasks::ATTRIBUTES_MASK;
        CGPetInfo::SetAction(index, action, sendToServer);
    }
}

void CGPetInfo::PlaceCursorAction(PetAction action, uint32_t index) {
    CGPetInfo::PlaceAction(action, index);
}

void CGPetInfo::FindPossessedSpell() {
    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

    if (!player) {
        return;
    }

    int32_t onCharmVehicle = 0;

    if (player->GetTransportGUID()) {
        const WOWGUID& charm = player->Fields().unitFieldCharm.m_guid ? player->Fields().unitFieldCharm : player->Fields().unitFieldSummon;

        if (player->GetTransportGUID() == charm.m_guid) {
            onCharmVehicle = 1;
        }
    }

    SpellRec spell;

    for (uint32_t i = 0; i < player->GetAuraCount(); i++) {
        AuraData* aura = i < player->GetAuraCount() ? &player->State().m_auras->m_data[i] : nullptr;

        if ((aura->m_flags & AURA_FLAG_HARMFUL) || !g_spellDB.GetRecord(aura->m_spellId, &spell)) {
            continue;
        }

        for (uint32_t j = 0; j < NUM_SPELL_EFFECTS; j++) {
            int32_t auraType = spell.m_effectAura[j];

            if (auraType == SPELL_AURA_MOD_POSSESS || auraType == SPELL_AURA_MOD_POSSESS_PET || auraType == SPELL_AURA_MOD_CHARM || (auraType == SPELL_AURA_CONTROL_VEHICLE && onCharmVehicle)) {
                CGPetInfo::SetPossessedSpell(aura->m_spellId);
                return;
            }
        }

        for (uint32_t j = 0; j < NUM_SPELL_EFFECTS; j++) {
            if (spell.m_effect[j] != SPELL_EFFECT_SUMMON) {
                continue;
            }

            SummonPropertiesRec* properties = g_summonPropertiesDB.GetRecord(spell.m_effectMiscValueB[j]);

            if (properties && properties->m_control == SUMMON_CONTROL_POSSESSED) {
                CGPetInfo::SetPossessedSpell(aura->m_spellId);
                return;
            }
        }
    }
}

int32_t Packet_SMSG_PET_SPELLS(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    for (uint32_t i = 0; i < NUM_PET_ACTION_SLOTS; i++) {
        CGPetInfo::m_actions[i].m_action = 0;
    }

    s_petSpellActions.SetCount(0);
    Spell_C_ClearPetCooldowns();

    uint32_t expiration = 0;
    uint16_t family = 0;
    uint64_t pet;
    msg->Get(pet);

    if (pet) {
        msg->Get(family);
        msg->Get(expiration);
        uint32_t mode;
        msg->Get(mode);
        CGPetInfo::m_petMode = mode;

        for (uint32_t i = 0; i < NUM_PET_ACTION_SLOTS; i++) {
            uint32_t action;
            msg->Get(action);
            PetAction value;
            value.m_action = action;
            CGPetInfo::SetAction(i, value, 0);

            if (((action >> 24) & PetAction::PackingMasks::KIND_VALUE_MASK) >= PetAction::Kind::UNKNOWN_8 && ((action >> 24) & PetAction::PackingMasks::KIND_VALUE_MASK) <= PetAction::Kind::UNKNOWN_17) {
                CGSpellBook::AddSpellToNameCache(action & PetAction::PackingMasks::ID_MASK, 1);
            }
        }

        uint8_t count = msg->heldCount<uint8_t>(1);
        s_petSpellActions.SetCount(count);
        ClearPetSpellInfo();

        for (uint32_t i = 0; i < count; i++) {
            uint32_t action;
            msg->Get(action);
            s_petSpellActions.m_data[i].m_action = action;
            CGSpellBook::AddPetSpell(action & PetAction::PackingMasks::ID_MASK);
        }

        msg->Get(count);
        count = msg->clampCount(count, 1);

        for (uint32_t i = 0; i < count; i++) {
            uint32_t spellId;
            msg->Get(spellId);
            uint16_t category;
            msg->Get(category);
            uint32_t cooldown;
            msg->Get(cooldown);
            uint32_t categoryCooldown;
            msg->Get(categoryCooldown);
            bool onHold = static_cast<int32_t>(categoryCooldown) < 0;
            categoryCooldown &= ~0x80000000;
            Spell_C_SetCooldownLeft(spellId, 0, category, cooldown, categoryCooldown, onHold, 1);
        }
    } else {
        ClearPetSpellInfo();
    }

    CGPetInfo::SetPet(WOWGUID{ pet }, expiration, family);
    CGSpellBook::UpdateSpells(0, 1, 0);
    CGClassTrainer::RefreshList();
    return 1;
}

int32_t Packet_SMSG_PET_BROKEN(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    CGGameUI::DisplayError(ERR_PET_BROKEN);
    return 1;
}

int32_t Packet_SMSG_PET_RENAMEABLE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    FrameScript_SignalEvent(SCRIPT_EVENT_PET_RENAMEABLE, nullptr);
    return 1;
}

static int32_t PetTempActionBarCallback(uint32_t index, const void* data) {
    return index < NUM_PET_ACTION_SLOTS ? index | CGActionBar::ACTION_TAG_PET_ACTION : 0;
}

void CGPetInfo::SetComboPoints(WOWGUID target, uint8_t points) {
    CGPetInfo::m_comboTarget = target;
    CGPetInfo::m_comboPoints = points;
    CGSpellBook::UpdateUsable();
    Script_SendUnitSignal(CGPetInfo::GetPet(0), SCRIPT_EVENT_UNIT_COMBO_POINTS);
    FrameScript_SignalEvent(SCRIPT_EVENT_PET_BAR_UPDATE_USABLE, nullptr);
}

void CGPetInfo::PetDismiss() {
    if (!CGPetInfo::PetActionsUsable(false)) {
        return;
    }

    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

    if (CGPetInfo::GetPet(0) == CGUnit_C::s_activeMover && player && CGPetInfo::GetPet(0).m_guid == player->GetTransportGUID()) {
        CGUnit_C* mover = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(CGUnit_C::s_activeMover, TYPE_UNIT, __FILE__, __LINE__));

        if (mover) {
            uint8_t seat = static_cast<uint8_t>(player->State().m_movement->m_transportSeat);

            if (mover->State().m_vehicle) {
                VehicleSeatRec* seatRec = mover->State().m_vehicle->GetVehicleSeatRec(seat);

                if (seatRec && (seatRec->m_flags & VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_CAN_EXIT)) {
                    if (player->State().m_vehiclePassenger) {
                        player->State().m_vehiclePassenger->StopMovement();
                    }

                    mover->OnDismissControlledVehicleLocal(FrameTime::s_curTimeMs);
                }
            }

            return;
        }
    }

    CGUnit_C* pet = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(CGPetInfo::GetPet(0), TYPE_UNIT, __FILE__, __LINE__));
    SummonPropertiesRec* properties;

    if (pet && (properties = pet->GetSummonProperties()) && (properties->m_flags & SUMMON_PROPERTIES_FLAG_CANNOT_DISMISS_PET)) {
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_PET_ACTION));
    msg.Put(CGPetInfo::GetPet(0).m_guid);
    msg.Put(static_cast<uint32_t>(PetAction::PackedKind::PACKED_ORDER | PET_ORDER_DISMISS));
    msg.Put(static_cast<uint64_t>(0));
    msg.Finalize();
    ClientServices::Send2(&msg);
    FrameScript_SignalEvent(SCRIPT_EVENT_PET_DISMISS_START, "%d", 10000);
}

void CGPetInfo::PetAbandon() {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_PET_ABANDON));
    msg.Put(CGPetInfo::GetPet(0).m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);

    if (CGStableInfo::m_stableMaster) {
        CDataStore list;
        list.Put(static_cast<uint32_t>(MSG_LIST_STABLED_PETS));
        list.Put(CGStableInfo::m_stableMaster.m_guid);
        list.Finalize();
        ClientServices::Send2(&list);
    }
}

void CGPetInfo::PetRename(const char* name, const char* declinedNames) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_PET_RENAME));
    msg.Put(CGPetInfo::GetPet(0).m_guid);
    msg.PutString(name);

    if (declinedNames) {
        msg.Put(static_cast<uint8_t>(1));

        for (uint32_t i = 0; i < NUM_DECLINED_NAME_CASES; i++) {
            msg.PutString(declinedNames);
            declinedNames += 96;
        }
    } else {
        msg.Put(static_cast<uint8_t>(0));
    }

    msg.Finalize();
    ClientServices::Send2(&msg);
}

void CGPetInfo::UpdatePetTempBar() {
    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();
    int32_t active = 0;

    if (player && player->IsActivePlayer() && player->m_player->m_playerFarsight.m_guid && player->GetFarSightGuid() == CGPetInfo::GetPet(0).m_guid && CGPetInfo::IsPetBarUsed()) {
        active = 1;
        CVehicle_C* vehicle;
        VehicleSeatRec* seat;

        if (!s_pets.m_count || !s_pets.m_data[0].m_guid || player->GetTransportGUID() != s_pets.m_data[0].m_guid || !(vehicle = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(CGPetInfo::GetPet(0), TYPE_UNIT, __FILE__, __LINE__))->State().m_vehicle) || !(seat = vehicle->GetVehicleSeatRec(static_cast<uint8_t>(player->State().m_movement->m_transportSeat))) || (active = seat->m_vehicleAbilityDisplay == 1) != 0) {
            CGActionBar::UpdateTemporaryActionBar(PetTempActionBarCallback, nullptr);
        }
    }

    CGActionBar::SetTemporaryActionBarFlags(CGActionBar::TEMP_PAGE_PET, active);
    CGActionBar::UpdateBonusBar();
    FrameScript_SignalEvent(SCRIPT_EVENT_PET_BAR_UPDATE, nullptr);
}

int32_t Packet_SMSG_PET_GUIDS(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t count = msg->heldCount<uint32_t>(8);
    CGPetInfo::SetPetCount(count);

    for (uint32_t i = 0; i < count; i++) {
        WOWGUID guid;
        msg->Get(guid.m_guid);

        if (i < s_pets.m_count) {
            s_pets.m_data[i] = guid;
        }
    }

    return 1;
}

void CGPetInfo::SetPet(WOWGUID pet, uint32_t expiration, int32_t family) {
    BOOL changed = CGPetInfo::m_pet != pet;
    CGPetInfo::m_pet = pet;

    if (pet) {
        uint32_t index = 0;

        if (s_pets.m_count) {
            for (index = 0; index < s_pets.m_count; index++) {
                if (s_pets.m_data[index] == pet) {
                    break;
                }
            }

            if (index) {
                WOWGUID first = s_pets.m_data[0];
                s_pets.m_data[0] = pet;

                if (index < s_pets.m_count) {
                    s_pets.m_data[index] = first;
                }
            }
        }

        if (index == s_pets.m_count) {
            CGPetInfo::SetPetCount(1);

            if (s_pets.m_count) {
                s_pets.m_data[0] = pet;
            }
        }
    } else {
        CGPetInfo::SetPetCount(0);
    }

    CGPetInfo::m_expirationTime = expiration ? expiration + OsGetAsyncTimeMs() : 0;

    if (changed) {
        CGPetInfo::m_petBarState = 0;
        CGPetInfo::m_attackingTarget = 0;

        if (s_pets.m_count && s_pets.m_data[0]) {
            CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(s_pets.m_data[0], TYPE_UNIT, __FILE__, __LINE__));

            if (unit) {
                CGPetInfo::m_attackingTarget = unit->IsInCombat() != 0;

                if (unit->CanGainXP()) {
                    FrameScript_SignalEvent(SCRIPT_EVENT_PET_UI_CLOSE, nullptr);
                }
            }

            CGTalentInfo::UpdatePetTabInfo(family);
        } else {
            CGPetInfo::SetComboPoints(WOWGUID(), 0);
            CGTalentInfo::UpdatePetTabInfo(0);
        }

        FrameScript_SignalEvent(SCRIPT_EVENT_UNIT_PET_2, "%s", "player");
    }

    CGPetInfo::UpdatePetTempBar();

    if (Spell_C_IsModal(CGPetInfo::GetPet(0)) && (changed || !s_pets.m_count || !s_pets.m_data[0])) {
        Spell_C_CancelSpellByCaster(pet);
    }

    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

    if (player && changed && player->Fields().unitFieldHealth <= 0) {
        if (s_pets.m_count && s_pets.m_data[0]) {
            FrameScript_SignalEvent(SCRIPT_EVENT_RAISED_AS_GHOUL, nullptr);
        } else {
            CGGameUI::UpdateActivePlayer();
        }
    }
}

void CGPetInfo::PetAttackTarget(const WOWGUID& target, BOOL useGiven) {
    PetAction action;
    action.m_action = 0x7000002;
    CGPetInfo::SendPetAction(action, target, useGiven);
}

int32_t Packet_SMSG_PET_MODE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    WOWGUID pet;
    uint32_t mode;
    msg->Get(pet.m_guid);
    msg->Get(mode);

    if (pet == CGPetInfo::GetPet(0)) {
        CGPetInfo::m_petMode = mode;
        FrameScript_SignalEvent(SCRIPT_EVENT_PET_BAR_UPDATE, nullptr);
    }

    return 1;
}

int32_t Packet_SMSG_PET_UPDATE_COMBO_POINTS(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    SmartGUID pet;
    SmartGUID target;
    uint8_t points;
    *msg >> pet;
    *msg >> target;
    msg->Get(points);

    if (pet == CGPetInfo::GetPet(0)) {
        CGPetInfo::SetComboPoints(target, points);
    }

    return 1;
}

void CGPetInfo::SetIsAttackingTarget(int32_t attacking) {
    if (attacking) {
        FrameScript_SignalEvent(SCRIPT_EVENT_PET_ATTACK_START, nullptr);
        CGPetInfo::m_attackingTarget = attacking;
    } else {
        FrameScript_SignalEvent(SCRIPT_EVENT_PET_ATTACK_STOP, nullptr);
        CGPetInfo::m_attackingTarget = 0;
    }
}

void CGPetInfo::ShutdownGame() {
    ClientServices::ClearMessageHandler(SMSG_PET_SPELLS_MESSAGE);
    ClientServices::ClearMessageHandler(SMSG_PET_LEARNED_SPELLS);
    ClientServices::ClearMessageHandler(SMSG_PET_UNLEARNED_SPELLS);
    ClientServices::ClearMessageHandler(SMSG_PET_MODE);
    ClientServices::ClearMessageHandler(SMSG_PET_ACTION_FEEDBACK);
    ClientServices::ClearMessageHandler(SMSG_PET_BROKEN);
    ClientServices::ClearMessageHandler(SMSG_PET_RENAMEABLE);
    ClientServices::ClearMessageHandler(SMSG_PET_UPDATE_COMBO_POINTS);
    ClientServices::ClearMessageHandler(SMSG_PET_GUIDS);
}

void CGPetInfo::LeaveWorld() {
    int32_t possessSpell = CGPetInfo::m_possessSpell;
    CGPetInfo::m_possessSpell = 0;

    if (possessSpell) {
        FrameScript_SignalEvent(SCRIPT_EVENT_UPDATE_BONUS_ACTIONBAR, nullptr);
    }
}

static int32_t Script_GetPetActionInfo(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: GetPetActionInfo(index)");
        return 0;
    }

    uint32_t index = static_cast<uint32_t>(lua_tonumber(L, 1)) - 1;
    const PetAction* action = GetPetAction(index);

    if (!action || !action->m_action) {
        for (uint32_t i = 0; i < 7; i++) {
            lua_pushnil(L);
        }

        return 7;
    }

    uint32_t id = action->m_action & PetAction::PackingMasks::ID_MASK;
    bool autoCastEnabled = false;
    char buffer[64];

    switch ((action->m_action >> 24) & PetAction::PackingMasks::KIND_VALUE_MASK) {
        case PetAction::Kind::SPELL:
        case PetAction::Kind::UNKNOWN_8:
        case PetAction::Kind::UNKNOWN_9:
        case PetAction::Kind::UNKNOWN_10:
        case PetAction::Kind::UNKNOWN_11:
        case PetAction::Kind::UNKNOWN_12:
        case PetAction::Kind::UNKNOWN_13:
        case PetAction::Kind::UNKNOWN_14:
        case PetAction::Kind::UNKNOWN_15:
        case PetAction::Kind::UNKNOWN_16:
        case PetAction::Kind::UNKNOWN_17: {
            SpellRec spell;
            int32_t found = g_spellDB.GetRecord(id, &spell);

            if (found) {
                lua_pushstring(L, spell.m_name_lang);
                lua_pushstring(L, spell.m_nameSubtext_lang);
                CGUnit_C* pet = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(CGPetInfo::GetPet(0), TYPE_UNIT, __FILE__, __LINE__));
                SpellIconRec* icon = g_spellIconDB.GetRecord(Spell_C_IsActiveSpell(&spell, pet) && spell.m_activeIconID ? spell.m_activeIconID : spell.m_spellIconID);

                if (icon) {
                    lua_pushstring(L, icon->m_textureFilename);
                } else {
                    lua_pushnil(L);
                }
            } else {
                lua_pushnil(L);
                lua_pushnil(L);
                lua_pushnil(L);
            }

            lua_pushnil(L);
            lua_pushnil(L);
            bool autoCastAllowed = found && (action->m_action & PetAction::AutocastFlags::AUTOCAST_ALLOWED);
            autoCastEnabled = found && (action->m_action & PetAction::AutocastFlags::AUTOCAST_ENABLED);

            if (autoCastAllowed) {
                lua_pushnumber(L, 1.0);
            } else {
                lua_pushnil(L);
            }

            break;
        }
        case PetAction::Kind::MODE: {
            SStrPrintf(buffer, sizeof(buffer), "PET_MODE_%s", CGPetInfo::GetModeToken(id));
            lua_pushstring(L, buffer);
            lua_pushnil(L);
            SStrPrintf(buffer, sizeof(buffer), "PET_%s_TEXTURE", CGPetInfo::GetModeToken(id));
            lua_pushstring(L, buffer);
            lua_pushnumber(L, 1.0);

            if (CGPetInfo::GetPetMode() == id) {
                lua_pushnumber(L, 1.0);
            } else {
                lua_pushnil(L);
            }

            lua_pushnil(L);
            break;
        }
        case PetAction::Kind::ORDER: {
            SStrPrintf(buffer, sizeof(buffer), "PET_ACTION_%s", CGPetInfo::GetOrdersToken(id));
            lua_pushstring(L, buffer);
            lua_pushnil(L);
            SStrPrintf(buffer, sizeof(buffer), "PET_%s_TEXTURE", CGPetInfo::GetOrdersToken(id));
            lua_pushstring(L, buffer);
            lua_pushnumber(L, 1.0);

            if (id == PET_ORDER_ATTACK ? CGPetInfo::m_attackingTarget != 0 : (CGPetInfo::m_petMode >> CGPetInfo::PET_ORDERS_SHIFT) == id) {
                lua_pushnumber(L, 1.0);
            } else {
                lua_pushnil(L);
            }

            lua_pushnil(L);
            break;
        }
        default:
            STORM_ASSERT(!"Unknown pet action type");
            lua_pushnil(L);
            break;
    }

    if (autoCastEnabled) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 7;
}

static int32_t Script_PetStopAttack(lua_State* L) {
    CGPetInfo::PetClearTarget();
    return 0;
}

static int32_t Script_IsPetAttackActive(lua_State* L) {
    lua_pushboolean(L, CGPetInfo::m_attackingTarget);
    return 1;
}

static int32_t Script_GetPetTimeRemaining(lua_State* L) {
    uint32_t expiration = CGPetInfo::GetExpirationTime();

    if (!expiration) {
        lua_pushnil(L);
        return 1;
    }

    uint32_t remaining = expiration == OsGetAsyncTimeMs() ? 0 : expiration - OsGetAsyncTimeMs();
    lua_pushnumber(L, remaining);
    return 1;
}

static int32_t Script_PetCanBeAbandoned(lua_State* L) {
    CGUnit_C* pet = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(CGPetInfo::GetPet(0), TYPE_UNIT, __FILE__, __LINE__));

    if (pet && pet->Fields().unitFieldSummonedby == ClntObjMgrGetActivePlayer() && (pet->Fields().petFlags & UNIT_PET_FLAG_CAN_BE_ABANDONED)) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_PetCanBeDismissed(lua_State* L) {
    CGUnit_C* pet = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(CGPetInfo::GetPet(0), TYPE_UNIT, __FILE__, __LINE__));
    SummonPropertiesRec* properties;

    if (pet && pet->Fields().unitFieldCreatedby == ClntObjMgrGetActivePlayer() && (properties = pet->GetSummonProperties()) && (properties->m_flags & SUMMON_PROPERTIES_FLAG_CANNOT_DISMISS_PET)) {
        lua_pushnil(L);
    } else {
        lua_pushnumber(L, 1.0);
    }

    return 1;
}

static int32_t Script_PetCanBeRenamed(lua_State* L) {
    CGUnit_C* pet = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(CGPetInfo::GetPet(0), TYPE_UNIT, __FILE__, __LINE__));

    if (pet && pet->Fields().unitFieldSummonedby == ClntObjMgrGetActivePlayer() && (pet->Fields().petFlags & UNIT_PET_FLAG_CAN_BE_RENAMED)) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_GetPetIcon(lua_State* L) {
    CGUnit_C* pet = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(CGPetInfo::GetPet(0), TYPE_UNIT, __FILE__, __LINE__));
    CreatureFamilyRec* family;

    if (pet && pet->CanGainXP() && (family = g_creatureFamilyDB.GetRecord(pet->GetCreatureFamily()))) {
        lua_pushstring(L, family->m_iconFile);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_HasPetUI(lua_State* L) {
    CGUnit_C* pet = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(CGPetInfo::GetPet(0), TYPE_UNIT, __FILE__, __LINE__));

    if (pet && !(pet->m_obj->m_type & TYPE_PLAYER) && pet->Fields().unitFieldPetnumber) {
        lua_pushnumber(L, 1.0);

        if (pet->CanGainXP()) {
            lua_pushnumber(L, 1.0);
        } else {
            lua_pushnil(L);
        }

        return 2;
    }

    lua_pushnil(L);
    lua_pushnil(L);
    return 2;
}

static int32_t Script_GetPetExperience(lua_State* L) {
    CGUnit_C* pet = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(CGPetInfo::GetPet(0), TYPE_UNIT, __FILE__, __LINE__));

    if (pet && pet->CanGainXP()) {
        lua_pushnumber(L, pet->Fields().unitFieldPetexperience);
        lua_pushnumber(L, pet->Fields().unitFieldPetnextlevelexp);
    } else {
        lua_pushnumber(L, 0.0);
        lua_pushnumber(L, 0.0);
    }

    return 2;
}

static int32_t Script_IsPetAttackAction(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: IsPetAttackAction(index)");
        return 0;
    }

    lua_pushboolean(L, CGPetInfo::IsAttackAction(lua_tointeger(L, 1) - 1));
    return 1;
}

static int32_t Script_GetPetActionCooldown(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: GetPetActionCooldown(index)");
        return 0;
    }

    uint32_t index = static_cast<uint32_t>(lua_tonumber(L, 1)) - 1;
    const PetAction* action = GetPetAction(index);
    uint32_t start = 0;
    uint32_t duration = 0;
    uint32_t enable = 0;

    if (action && action->m_action) {
        uint32_t kind = (action->m_action >> 24) & PetAction::PackingMasks::KIND_VALUE_MASK;

        if (kind == PetAction::Kind::SPELL || kind - PetAction::Kind::UNKNOWN_8 <= (PetAction::Kind::UNKNOWN_17 - PetAction::Kind::UNKNOWN_8)) {
            Spell_C_GetSpellCooldown(action->m_action & PetAction::PackingMasks::ID_MASK, 1, &duration, &start, &enable);
        }
    }

    lua_pushnumber(L, start * 0.001);
    lua_pushnumber(L, duration * 0.001);
    lua_pushnumber(L, enable);
    return 3;
}

static int32_t Script_PetHasActionBar(lua_State* L) {
    if (s_pets.Count() && s_pets.m_data[0] && !(CGActionBar::GetTemporaryActionBarFlags() & CGActionBar::TEMP_PAGE_PET) && CGPetInfo::IsPetBarUsed()) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_GetPossessInfo(lua_State* L) {
    if (lua_tonumber(L, 1) == 0.0) {
        luaL_error(L, "Usage: GetPossessInfo(index)");
        return 0;
    }

    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (player && CGPetInfo::m_possessSpell) {
        int64_t index = static_cast<int64_t>(lua_tonumber(L, 1));

        if (index == 1) {
            SpellRec spell;

            if (g_spellDB.GetRecord(CGPetInfo::m_possessSpell, &spell)) {
                SpellIconRec* icon = g_spellIconDB.GetRecord(spell.m_activeIconID ? spell.m_activeIconID : spell.m_spellIconID);

                if (icon) {
                    lua_pushstring(L, icon->m_textureFilename);
                } else {
                    lua_pushnil(L);
                }

                lua_pushstring(L, spell.m_name_lang);
                lua_pushboolean(L, 1);
                return 3;
            }
        } else if (index == 2) {
            SpellIconRec* icon = g_spellIconDB.GetRecord(SPELL_ICON_ID_SACRIFICIAL_SHIELD);

            if (icon) {
                lua_pushstring(L, icon->m_textureFilename);
            } else {
                lua_pushnil(L);
            }

            BOOL enabled = 1;
            SpellRec spell;

            if (g_spellDB.GetRecord(CGPetInfo::m_possessSpell, &spell) && (spell.m_attributes & SPELL_ATTR0::SPELL_ATTR0_NO_AURA_CANCEL)) {
                enabled = 0;
            }

            lua_pushstring(L, spell.m_name_lang);
            lua_pushboolean(L, enabled);
            return 3;
        }
    }

    lua_pushnil(L);
    lua_pushnil(L);
    lua_pushnil(L);
    return 3;
}

static int32_t Script_GetPetHappiness(lua_State* L) {
    CGUnit_C* pet = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(CGPetInfo::GetPet(0), TYPE_UNIT, __FILE__, __LINE__));
    PetPersonalityRec* personality;

    if (pet && (personality = pet->GetPetPersonality())) {
        uint32_t index = pet->GetHappinessIndex();
        lua_pushnumber(L, static_cast<int32_t>(index + 1));
        lua_pushnumber(L, personality->m_happinessDamage[index] * 100.0);
        return 2;
    }

    lua_pushnil(L);
    lua_pushnumber(L, 100.0);
    return 2;
}

static int32_t Script_GetPetFoodTypes(lua_State* L) {
    int32_t count = 0;
    CGUnit_C* pet = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(CGPetInfo::GetPet(0), TYPE_UNIT, __FILE__, __LINE__));

    if (!pet || !pet->CanGainXP()) {
        return 0;
    }

    CreatureFamilyRec* family = g_creatureFamilyDB.GetRecord(pet->GetCreatureFamily());

    if (!family) {
        return 0;
    }

    for (int32_t i = 0; i < g_itemPetFoodDB.GetNumRecords(); i++) {
        ItemPetFoodRec* food = g_itemPetFoodDB.GetRecordByIndex(i);

        if (food && ((1 << (food->m_id - 1)) & family->m_petFoodMask)) {
            lua_checkstack(L, 1);
            lua_pushstring(L, food->m_name);
            count++;
        }
    }

    return count;
}

static int32_t Script_GetPetTalentTree(lua_State* L) {
    CGUnit_C* pet = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(CGPetInfo::GetPet(0), TYPE_UNIT, __FILE__, __LINE__));
    CreatureFamilyRec* family;

    if (pet && pet->CanGainXP() && (family = g_creatureFamilyDB.GetRecord(pet->GetCreatureFamily())) && family->m_petTalentType >= 0) {
        for (int32_t i = 0; i < g_talentTabDB.GetNumRecords(); i++) {
            TalentTabRec* tab = g_talentTabDB.GetRecordByIndex(i);

            if (tab->m_categoryEnumID && ((1 << family->m_petTalentType) & tab->m_categoryEnumID)) {
                lua_pushstring(L, tab->m_name);
                return 1;
            }
        }
    }

    lua_pushnil(L);
    return 1;
}

static int32_t Script_GetPetActionsUsable(lua_State* L) {
    if (CGPetInfo::PetActionsUsable(false)) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_GetPetActionSlotUsable(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: GetPetActionSlotsUsable(index)");
        return 0;
    }

    if (CGPetInfo::PetActionSlotUsable(GetPetAction(static_cast<int32_t>(lua_tonumber(L, 1)) - 1))) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_PetPassiveMode(lua_State* L) {
    WOWGUID target = WOWGUID();
    PetAction action;
    action.m_action = PetAction::PackedKind::PACKED_MODE | PET_MODE_PASSIVE;
    CGPetInfo::SendPetAction(action, target, 0);
    return 0;
}

static int32_t Script_PetDefensiveMode(lua_State* L) {
    WOWGUID target = WOWGUID();
    PetAction action;
    action.m_action = PetAction::PackedKind::PACKED_MODE | PET_MODE_DEFENSIVE;
    CGPetInfo::SendPetAction(action, target, 0);
    return 0;
}

static int32_t Script_PetAggressiveMode(lua_State* L) {
    WOWGUID target = WOWGUID();
    PetAction action;
    action.m_action = PetAction::PackedKind::PACKED_MODE | PET_MODE_AGGRESSIVE;
    CGPetInfo::SendPetAction(action, target, 0);
    return 0;
}

static int32_t Script_PetWait(lua_State* L) {
    WOWGUID target = WOWGUID();
    PetAction action;
    action.m_action = PetAction::PackedKind::PACKED_ORDER | PET_ORDER_WAIT;
    CGPetInfo::SendPetAction(action, target, 0);
    return 0;
}

static int32_t Script_PetFollow(lua_State* L) {
    WOWGUID target = WOWGUID();
    PetAction action;
    action.m_action = PetAction::PackedKind::PACKED_ORDER | PET_ORDER_FOLLOW;
    CGPetInfo::SendPetAction(action, target, 0);
    return 0;
}

static int32_t Script_PetAttack(lua_State* L) {
    BOOL useGiven = 0;
    WOWGUID target = WOWGUID();
    const char* token = lua_tolstring(L, 1, nullptr);

    if (token && *token) {
        if (!Script_GetGUIDFromToken(token, target, false)) {
            target = CGGameUI::ClosestObjectMatch(token, 8, UNIT_TARGET_ENEMY, StringToBOOL(L, 2, 0), FLT_MAX, 1);
        }

        useGiven = 1;
    }

    PetAction action;
    action.m_action = PetAction::PackedKind::PACKED_ORDER | PET_ORDER_ATTACK;
    CGPetInfo::SendPetAction(action, target, useGiven);
    return 0;
}

static int32_t Script_PetAbandon(lua_State* L) {
    CGPetInfo::PetAbandon();
    return 0;
}

static int32_t Script_PetDismiss(lua_State* L) {
    CGPetInfo::PetDismiss();
    return 0;
}

static int32_t Script_PetRename(lua_State* L) {
    const char* name = lua_tolstring(L, 1, nullptr);
    CGUnit_C* pet = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(CGPetInfo::GetPet(0), TYPE_UNIT, __FILE__, __LINE__));

    if (!pet) {
        CGGameUI::DisplayError(ERR_NO_PET);
        return 0;
    }

    if (pet->Fields().unitFieldSummonedby != ClntObjMgrGetActivePlayer()) {
        CGGameUI::DisplayError(ERR_NOTYOURPET);
        return 0;
    }

    if (!(pet->Fields().petFlags & UNIT_PET_FLAG_CAN_BE_RENAMED)) {
        CGGameUI::DisplayError(ERR_PET_NOT_RENAMEABLE);
        return 0;
    }

    if (!name || !*name) {
        CGGameUI::DisplayNameError(NAME_NO_NAME);
        return 0;
    }

    VALIDATE_NAME_RESULT error = ValidatePetName(s_locale, name, true, true, true, true, 0);

    if (error) {
        CGGameUI::DisplayNameError(error);
        return 0;
    }

    if (!NameNeedsDeclensions(s_locale, name)) {
        CGPetInfo::PetRename(name, nullptr);
        return 0;
    }

    char declinedNames[NUM_DECLINED_NAME_CASES][96];

    for (int32_t i = 0; i < NUM_DECLINED_NAME_CASES; i++) {
        const char* declined = lua_tolstring(L, i + 2, nullptr);

        if (!declined || !*declined) {
            FrameScript_SignalEvent(SCRIPT_EVENT_PET_FORCE_NAME_DECLENSION, "%s", name);
            return 0;
        }

        SStrCopy(declinedNames[i], declined, 96);
    }

    CGPetInfo::PetRename(name, declinedNames[0]);
    return 0;
}

static int32_t Script_PickupPetAction(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: PickupPetAction(index)");
        return 0;
    }

    uint32_t slot = static_cast<int32_t>(lua_tonumber(L, 1)) - 1;

    // Original client bug: accepts slot NUM_PET_ACTION_SLOTS, one past the last slot.
    if (slot > NUM_PET_ACTION_SLOTS) {
        luaL_error(L, "Invalid slot in PickupPetAction");
        return 0;
    }

    if (!CGGameUI::CanPerformAction(UI_ACTION::UI_ACTION_ACTION_MANIPULATION)) {
        return 0;
    }

    CGUnit_C* pet = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(CGPetInfo::GetPet(0), TYPE_UNIT, __FILE__, __LINE__));

    if (!pet || (pet->Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_POSSESSED)) {
        return 0;
    }

    PetAction cursorAction = CGGameUI::m_cursorPetAction;
    CGGameUI::ClearCursor(1, 1);

    if (cursorAction.m_action) {
        CGPetInfo::PlaceCursorAction(cursorAction, slot);
        return 0;
    }

    PetAction* action = GetPetAction(slot);

    if (action) {
        CGGameUI::SetCursorPetAction(action);

        if (((action->m_action >> 24) & PetAction::PackingMasks::KIND_VALUE_MASK) == PetAction::Kind::SPELL) {
            CGPetInfo::PickupAction(slot, 1);
        }
    }

    return 0;
}

static int32_t Script_TogglePetAutocast(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: TogglePetAutocast(index)");
        return 0;
    }

    uint32_t slot = static_cast<int32_t>(lua_tonumber(L, 1)) - 1;

    // Original client bug: accepts slot NUM_PET_ACTION_SLOTS, one past the last slot.
    if (slot > NUM_PET_ACTION_SLOTS) {
        luaL_error(L, "Invalid slot in TogglePetAutocast");
        return 0;
    }

    PetAction cursorAction = CGGameUI::m_cursorPetAction;
    CGGameUI::ClearCursor(1, 1);

    if (cursorAction.m_action) {
        CGPetInfo::PlaceAction(cursorAction, slot);
    } else {
        CGPetInfo::SetAutocast(slot, -1);
    }

    return 0;
}

static int32_t Script_CastPetAction(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: CastPetAction(index, target)");
        return 0;
    }

    uint32_t slot = static_cast<int32_t>(lua_tonumber(L, 1)) - 1;

    // Original client bug: accepts slot NUM_PET_ACTION_SLOTS, one past the last slot.
    if (slot > NUM_PET_ACTION_SLOTS) {
        luaL_error(L, "Invalid slot in CastPetAction");
        return 0;
    }

    CGUnit_C* pet = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(CGPetInfo::GetPet(0), TYPE_UNIT, __FILE__, __LINE__));

    if (pet && !(pet->Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_POSSESSED)) {
        PetAction cursorAction = CGGameUI::m_cursorPetAction;
        CGGameUI::ClearCursor(1, 1);

        if (cursorAction.m_action) {
            CGPetInfo::PlaceCursorAction(cursorAction, slot);
            return 0;
        }
    }

    PetAction* action = GetPetAction(slot);

    if (action) {
        WOWGUID target;

        if (Script_GetGUIDFromToken(lua_tolstring(L, 2, nullptr), target, true)) {
            CGPetInfo::SendPetAction(*action, target, 0);
            SI2::PlaySoundKit("GAMEABILITYACTIVATE", nullptr, nullptr, nullptr);
        }
    }

    return 0;
}

static FrameScript_Method s_ScriptFunctions[] = {
    { "PetHasActionBar", &Script_PetHasActionBar },
    { "GetPetActionInfo", &Script_GetPetActionInfo },
    { "GetPetActionCooldown", &Script_GetPetActionCooldown },
    { "GetPetActionsUsable", &Script_GetPetActionsUsable },
    { "GetPetActionSlotUsable", &Script_GetPetActionSlotUsable },
    { "IsPetAttackActive", &Script_IsPetAttackActive },
    { "PickupPetAction", &Script_PickupPetAction },
    { "TogglePetAutocast", &Script_TogglePetAutocast },
    { "CastPetAction", &Script_CastPetAction },
    { "PetPassiveMode", &Script_PetPassiveMode },
    { "PetDefensiveMode", &Script_PetDefensiveMode },
    { "PetAggressiveMode", &Script_PetAggressiveMode },
    { "PetWait", &Script_PetWait },
    { "PetFollow", &Script_PetFollow },
    { "PetAttack", &Script_PetAttack },
    { "PetStopAttack", &Script_PetStopAttack },
    { "PetAbandon", &Script_PetAbandon },
    { "PetDismiss", &Script_PetDismiss },
    { "PetRename", &Script_PetRename },
    { "PetCanBeAbandoned", &Script_PetCanBeAbandoned },
    { "PetCanBeDismissed", &Script_PetCanBeDismissed },
    { "PetCanBeRenamed", &Script_PetCanBeRenamed },
    { "GetPetTimeRemaining", &Script_GetPetTimeRemaining },
    { "HasPetUI", &Script_HasPetUI },
    { "GetPetExperience", &Script_GetPetExperience },
    { "GetPetHappiness", &Script_GetPetHappiness },
    { "GetPetFoodTypes", &Script_GetPetFoodTypes },
    { "GetPetIcon", &Script_GetPetIcon },
    { "GetPetTalentTree", &Script_GetPetTalentTree },
    { "GetPossessInfo", &Script_GetPossessInfo },
    { "IsPetAttackAction", &Script_IsPetAttackAction },
};

void PetInfoRegisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_ScriptFunctions) / sizeof(s_ScriptFunctions[0]); i++) {
        FrameScript_RegisterFunction(s_ScriptFunctions[i].name, s_ScriptFunctions[i].method);
    }
}

void PetInfoUnregisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_ScriptFunctions) / sizeof(s_ScriptFunctions[0]); i++) {
        FrameScript_UnregisterFunction(s_ScriptFunctions[i].name);
    }
}
