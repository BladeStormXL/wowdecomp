#include "game/entities/players/PlayerTalk.h"
#include <cstdint>
#include <vector>
#include "engine/base/CDataStore.h"
#include "engine/console/IConsole.h"
#include "engine/math/C3Vector.h"
#include "engine/ui/script/FrameScript.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/AreaTableRec.h"
#include "game/data/records/SpellShapeshiftFormRec.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerItems.h"
#include "game/entities/players/PlayerTravel.h"
#include "game/entities/players/Players.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAnimation.h"
#include "game/entities/units/UnitInteraction.h"
#include "game/entities/units/UnitReactions.h"
#include "game/entities/units/UnitSpellRules.h"
#include "game/entities/units/UnitTracking.h"
#include "game/entities/units/UnitWeapons.h"
#include "game/entities/units/Units.h"
#include "game/network/Types.h"
#include "game/network/client-services/ClientServices.h"
#include "game/ui/abilities/ClassTrainerFrame.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/Types.h"
#include "game/ui/guild/CGTabardCreationFrame.h"
#include "game/ui/guild/GuildBankFrame.h"
#include "game/ui/quests/GossipInfo.h"
#include "game/ui/support/Tutorial.h"
#include "game/ui/trade/MerchantFrame.h"

WOWGUID Players::s_lastVendorListReceived;

WOWGUID Players::s_lastBinderGuid;

static WOWGUID s_lastTrainerRequest;

static MerchantItem s_vendorItems[MAX_MERCHANT_ITEMS];

static WOWGUID s_spiritHealer;

static WOWGUID s_talentMaster;

static WOWGUID s_binder;

int32_t Players::CheckSpiritHealerDistance(Player player) {
    Unit unit = Unit::Find(s_spiritHealer);

    if (!unit) {
        return 0;
    }

    C3Vector position = player->GetPosition();
    C3Vector unitPosition = unit->GetPosition();
    float dx = unitPosition.x - position.x;
    float dy = unitPosition.y - position.y;
    float dz = unitPosition.z - position.z;
    float range = unit.Fields().unitFieldCombatreach + NPC_INTERACT_DISTANCE;

    return dy * dy + dx * dx + dz * dz <= range * range;
}

int32_t Players::CheckTalentMasterDistance(Player player) {
    Unit unit = Unit::Find(s_talentMaster);

    if (!unit) {
        return 0;
    }

    C3Vector position = player->GetPosition();
    C3Vector unitPosition = unit->GetPosition();
    float dx = unitPosition.x - position.x;
    float dy = unitPosition.y - position.y;
    float dz = unitPosition.z - position.z;
    float range = unit.Fields().unitFieldCombatreach + NPC_INTERACT_DISTANCE;

    return dy * dy + dx * dx + dz * dz <= range * range;
}

int32_t Players::CheckBinderDistance(Player player) {
    Unit unit = Unit::Find(s_binder);

    if (!unit) {
        return 0;
    }

    C3Vector position = player->GetPosition();
    C3Vector unitPosition = unit->GetPosition();
    float dx = unitPosition.x - position.x;
    float dy = unitPosition.y - position.y;
    float dz = unitPosition.z - position.z;
    float range = unit.Fields().unitFieldCombatreach + NPC_INTERACT_DISTANCE;

    return dy * dy + dx * dx + dz * dz <= range * range;
}

void Players::TalkToBanker(const WOWGUID& guid) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_BANKER_ACTIVATE));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::TalkToPetitionVendor(const WOWGUID& guid) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_PETITION_SHOW_LIST));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::TalkToBattleMaster(const WOWGUID& guid) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_BATTLEMASTER_HELLO));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::TalkToAuctioneer(const WOWGUID& guid) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(MSG_AUCTION_HELLO));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::TalkToStableMaster(const WOWGUID& guid) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(MSG_LIST_STABLED_PETS));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::TalkToSpellClick(const WOWGUID& guid) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_SPELL_CLICK));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::TalkToRideVehicle(const WOWGUID& guid) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_PLAYER_VEHICLE_ENTER));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::SellItem(WOWGUID vendor, WOWGUID item, uint32_t count) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_SELL_ITEM));
    msg.Put(vendor.m_guid);
    msg.Put(item.m_guid);
    msg.Put(count);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::TalkToGossip(const WOWGUID& guid) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_GOSSIP_HELLO));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::TalkToQuestUnit(const WOWGUID& guid) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_QUEST_GIVER_HELLO));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::TalkToTrainer(const WOWGUID& guid) {
    s_lastTrainerRequest = guid;
    WOWGUID none = { 0 };
    CGClassTrainer::SetTrainer(none, TRAINER_TYPE_GENERAL);

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_TRAINER_LIST));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::TalkToBinder(Player player, const WOWGUID& guid) {
    Unit unit = Unit::Find(guid ? guid : s_binder);

    if (!unit) {
        return;
    }

    C3Vector position = player->GetPosition();
    C3Vector unitPosition = unit->GetPosition();
    float dx = unitPosition.x - position.x;
    float dy = unitPosition.y - position.y;
    float dz = unitPosition.z - position.z;
    float range = unit.Fields().unitFieldCombatreach + NPC_INTERACT_DISTANCE;

    if (dy * dy + dx * dx + dz * dz > range * range) {
        return;
    }

    if (guid) {
        s_binder = guid;
        AreaTableRec* area = CGGameUI::GetCurrentSubzoneRec();
        const char* name = area ? area->m_AreaName_lang : FrameScript_GetText("HOME_INN", -1, GENDER_NOT_APPLICABLE);
        FrameScript_SignalEvent(SCRIPT_EVENT_CONFIRM_BINDER, "%s", name);
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_BINDER_ACTIVATE));
    msg.Put(s_binder.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::TalkToGuildBanker(const WOWGUID& guid) {
    if (CGGuildBankInfo::m_banker && CGGuildBankInfo::m_banker == guid) {
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_GUILD_BANK_ACTIVATE));
    msg.Put(guid.m_guid);
    msg.Put(static_cast<uint8_t>(CGGuildBankInfo::m_guildBankTabInfo[0].m_needsFullUpdate != 0));
    msg.Finalize();
    ClientServices::Send2(&msg);
    CGGuildBankInfo::m_pendingBanker = guid;
}

void Players::TalkToTabardVendor(Player player, const WOWGUID& guid) {
    if (CGTabardCreationFrame::m_vendor == guid) {
        return;
    }

    if (!Units::CanEquipItemsInThisForm(player)) {
        CGGameUI::DisplayError(ERR_EMBLEMERROR_NOTABARDGEOSET);
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(MSG_TABARDVENDOR_ACTIVATE));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::ShopFromMerchant(const WOWGUID& guid) {
    WOWGUID item = CGGameUI::GetCursorItem();

    if (item) {
        Players::SellItem(guid, item, 0);
        WOWGUID none = { 0 };
        CGGameUI::SetCursorItem(none, none, 0, 0, 0, 1);
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_LIST_INVENTORY));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::TalkToSpiritHealer(Player player, const WOWGUID& guid) {
    if (!(player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_GHOST)) {
        return;
    }

    Unit unit = Unit::Find(guid ? guid : s_spiritHealer);

    if (!unit) {
        return;
    }

    C3Vector position = player->GetPosition();
    C3Vector unitPosition = unit->GetPosition();
    float dx = unitPosition.x - position.x;
    float dy = unitPosition.y - position.y;
    float dz = unitPosition.z - position.z;
    float range = unit.Fields().unitFieldCombatreach + NPC_INTERACT_DISTANCE;

    if (dy * dy + dx * dx + dz * dz > range * range) {
        return;
    }

    if (guid) {
        s_spiritHealer = guid;
        FrameScript_SignalEvent(SCRIPT_EVENT_CONFIRM_XP_LOSS, "%d", static_cast<int32_t>(static_cast<int32_t>(Players::GetNextLevelXP(player)) * 0.05f));
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_SPIRIT_HEALER_ACTIVATE));
    msg.Put(s_spiritHealer.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::TalkToSpiritGuide(Player player, const WOWGUID& guid) {
    if (player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_GHOST) {
        WOWGUID none = { 0 };
        CGGameUI::SetAreaSpiritHealer(none);
        CGGameUI::SetAreaSpiritHealer(guid);
    }
}

void Players::HandleOnRightClick(Player player, Unit unit, bool autoInteract) {
    if (Units::IsShapeShifted(player)) {
        SpellShapeshiftFormRec* form = g_spellShapeshiftFormDB.GetRecord(Units::GetShapeshiftForm(player));

        if (!form || !(form->m_flags & SPELL_SHAPESHIFT_FORM_FLAG_CAN_INTERACT)) {
            if (!Units::CanAutoUnshift(player)) {
                CGGameUI::DisplayError(ERR_CANT_INTERACT_SHAPESHIFTED);
                return;
            }

            Units::CancelShapeshift(player);
        }
    }

    C3Vector unitPosition = unit->GetPosition();
    C3Vector position = player->GetPosition();
    float dx = position.x - unitPosition.x;
    float dy = position.y - unitPosition.y;
    float dz = position.z - unitPosition.z;
    float distanceSq = dz * dz + dy * dy + dx * dx;

    if (autoInteract) {
        float reach = unit.Fields().unitFieldCombatreach + NPC_INTERACT_DISTANCE;

        if (reach * reach < distanceSq) {
            WOWGUID guid = unit->m_obj->m_guid;

            if (Units::SetTrackingTarget(player, guid, TRACKTYPE_INTERACT)) {
                return;
            }
        }
    }

    float reach = unit.Fields().unitFieldCombatreach + NPC_INTERACT_DISTANCE;

    if (reach * reach < distanceSq) {
        if (!autoInteract) {
            CGGameUI::DisplayError(ERR_TOO_FAR_TO_INTERACT);
        }

        return;
    }

    if (unit->m_obj->m_guid == CGGameUI::m_interactTarget) {
        return;
    }

    if (unit->m_questStatus == QUEST_GIVER_STATUS::QUEST_GIVER_UNKNOWN_1) {
        CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_UNAVAILABLE_QUEST_GIVERS);
    }

    WOWGUID guid = unit->m_obj->m_guid;

    if (unit->m_interactIconType == CGObject_C::INTERACT_ICON_GREEN) {
        Players::EnableTaxiNode(guid);

        if (!Units::UnitCanGossip(unit)) {
            return;
        }
    }

    if (unit.Fields().unitNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_GOSSIP) {
        Players::TalkToGossip(guid);
        Units::RequestTalkEmote(player, TALKANIM_TALK);
        return;
    }

    if (Units::UnitCanGossip(unit)) {
        Players::TalkToQuestUnit(guid);
        Units::RequestTalkEmote(player, TALKANIM_TALK);
        return;
    }

    uint32_t npcFlags = unit.Fields().unitNpcFlags;

    if (npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_FLIGHT_MASTER) {
        Players::QueryTaxiNodes(guid);
        Units::RequestTalkEmote(player, TALKANIM_TALK);
    } else if (npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_VENDOR) {
        Players::ShopFromMerchant(guid);
        Units::RequestTalkEmote(player, TALKANIM_TALK);
    } else if (npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_TRAINER) {
        Players::TalkToTrainer(guid);
        Units::RequestTalkEmote(player, TALKANIM_TALK);
    } else if (npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_SPIRIT_HEALER) {
        Players::TalkToSpiritHealer(player, guid);
        Units::RequestTalkEmote(player, TALKANIM_TALK);
    } else if (npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_SPIRIT_GUIDE) {
        Players::TalkToSpiritGuide(player, guid);
        Units::RequestTalkEmote(player, TALKANIM_TALK);
    } else if (npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_INNKEEPER) {
        Players::TalkToBinder(player, guid);
        Units::RequestTalkEmote(player, TALKANIM_TALK);
    } else if (npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_BANKER) {
        Players::TalkToBanker(guid);
        Units::RequestTalkEmote(player, TALKANIM_TALK);
    } else if (Units::IsGuildMaster(unit)) {
        Players::TalkToPetitionVendor(guid);
        Units::RequestTalkEmote(player, TALKANIM_TALK);
    } else if (npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_PETITIONER) {
        Players::TalkToPetitionVendor(guid);
        Units::RequestTalkEmote(player, TALKANIM_TALK);
    } else if (npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_TABARD_DESIGNER) {
        Players::TalkToTabardVendor(player, guid);
        Units::RequestTalkEmote(player, TALKANIM_TALK);
    } else if (npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_BATTLEMASTER) {
        Players::TalkToBattleMaster(guid);
        Units::RequestTalkEmote(player, TALKANIM_TALK);
    } else if (npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_AUCTIONEER) {
        Players::TalkToAuctioneer(guid);
        Units::RequestTalkEmote(player, TALKANIM_TALK);
    } else if (npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_STABLE_MASTER) {
        Players::TalkToStableMaster(guid);
        Units::RequestTalkEmote(player, TALKANIM_TALK);
    } else if (npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_GUILD_BANKER) {
        Players::TalkToGuildBanker(guid);
        Units::RequestTalkEmote(player, TALKANIM_TALK);
    } else if (Units::IsInPartyOrRaid(unit)) {
        Players::TalkToSpellClick(guid);
    } else if (Units::CanBeSpellClickedByLocalPlayer(unit, player)) {
        Players::TalkToRideVehicle(guid);
    } else if (unit.Fields().unitNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_MAILBOX) {
        Players::TalkToMailbox(unit->m_obj->m_guid);
    }
}

int32_t Players::OnListInventory(Player player, CDataStore* msg) {
    for (int32_t i = 0; i < MAX_MERCHANT_ITEMS; i++) {
        s_vendorItems[i].m_slot = 0;
    }

    WOWGUID vendor;
    msg->Get(vendor.m_guid);

    uint8_t count;
    msg->Get(count);

    // The list has MAX_MERCHANT_ITEMS places: the items past them stay unread.
    if (count > MAX_MERCHANT_ITEMS) {
        count = MAX_MERCHANT_ITEMS;
    }

    Players::s_lastVendorListReceived = vendor;
    uint8_t error = VENDOR_LIST_RESULT::VENDOR_LIST_RESULT_NOT_READ;

    if (count) {
        for (uint8_t i = 0; i < count; i++) {
            MerchantItem& item = s_vendorItems[i];
            msg->Get(reinterpret_cast<uint32_t&>(item.m_slot));
            msg->Get(reinterpret_cast<uint32_t&>(item.m_itemID));
            msg->Get(reinterpret_cast<uint32_t&>(item.m_displayID));
            msg->Get(reinterpret_cast<uint32_t&>(item.m_maxCount));
            msg->Get(reinterpret_cast<uint32_t&>(item.m_price));
            msg->Get(reinterpret_cast<uint32_t&>(item.m_durability));
            msg->Get(reinterpret_cast<uint32_t&>(item.m_buyCount));
            msg->Get(reinterpret_cast<uint32_t&>(item.m_extendedCostID));
        }
    } else {
        msg->Get(error);

        switch (error) {
            case VENDOR_LIST_RESULT::VENDOR_LIST_EMPTY:
                ConsoleWrite("Vendor has no inventory", DEFAULT_COLOR);
                break;

            case VENDOR_LIST_RESULT::VENDOR_LIST_VENDOR_DISLIKES_PLAYER:
                ConsoleWrite("I don't think he likes you very much", DEFAULT_COLOR);
                break;

            case VENDOR_LIST_RESULT::VENDOR_LIST_TOO_FAR:
                ConsoleWrite("You are too far away", DEFAULT_COLOR);
                break;

            case VENDOR_LIST_RESULT::VENDOR_LIST_VENDOR_DEAD:
                ConsoleWrite("Vendor is dead", DEFAULT_COLOR);
                break;

            case VENDOR_LIST_RESULT::VENDOR_LIST_PLAYER_DEAD:
                ConsoleWrite("You can't shop while dead.", DEFAULT_COLOR);
                break;

            default:
                break;
        }
    }

    if (count || !error) {
        Players::RequestAllItemPurchaseData(player);
        CGMerchantInfo::SetMerchant(vendor, s_vendorItems, count);
    }

    return 1;
}

void Players::BuyItem(WOWGUID vendor, const MerchantItem* item, uint32_t count, uint8_t unknown5) {
    if (!item) {
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_BUY_ITEM));
    msg.Put(vendor.m_guid);
    msg.Put(static_cast<uint32_t>(item->m_itemID));
    msg.Put(static_cast<uint32_t>(item->m_slot));
    msg.Put(count);
    msg.Put(unknown5);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::BuyItemInSlot(WOWGUID merchant, const MerchantItem* item, uint32_t count, WOWGUID bag, uint8_t slot) {
    if (!item) {
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_BUY_ITEM_IN_SLOT));
    msg.Put(merchant.m_guid);
    msg.Put(static_cast<uint32_t>(item->m_itemID));
    msg.Put(static_cast<uint32_t>(item->m_slot));
    msg.Put(bag.m_guid);
    msg.Put(slot);
    msg.Put(count);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

int32_t Players::OnBuyFailed(CDataStore* msg) {
    WOWGUID vendor;
    uint32_t itemId;
    uint8_t result;
    msg->Get(vendor.m_guid);
    msg->Get(itemId);
    msg->Get(result);

    if (result == VENDOR_BUY_RESULT::VENDOR_BUY_SOLD_OUT_REFRESH_STOCK && vendor == Players::s_lastVendorListReceived) {
        for (uint32_t i = 0; i < MAX_MERCHANT_ITEMS; i++) {
            if (s_vendorItems[i].m_slot == itemId) {
                s_vendorItems[i].m_maxCount = 0;
                CGMerchantInfo::UpdateItemQuantity(vendor, itemId, 0);
            }
        }
    }

    switch (result) {
        case VENDOR_BUY_RESULT::VENDOR_BUY_SOLD_OUT_REFRESH_STOCK:
        case VENDOR_BUY_RESULT::VENDOR_BUY_SOLD_OUT:
            CGGameUI::DisplayError(ERR_VENDOR_SOLD_OUT);
            break;

        case VENDOR_BUY_RESULT::VENDOR_BUY_NOT_ENOUGH_MONEY:
            CGGameUI::DisplayError(ERR_NOT_ENOUGH_MONEY);
            break;

        case VENDOR_BUY_RESULT::VENDOR_BUY_HOSTILE:
            CGGameUI::DisplayError(ERR_VENDOR_HATES_YOU);
            break;

        case VENDOR_BUY_RESULT::VENDOR_BUY_TOO_FAR:
            CGGameUI::DisplayError(ERR_VENDOR_TOO_FAR);
            break;

        case VENDOR_BUY_RESULT::VENDOR_BUY_NO_UI_ERROR:
            break;

        case VENDOR_BUY_RESULT::VENDOR_BUY_MAX_COUNT:
            CGGameUI::DisplayError(ERR_ITEM_MAX_COUNT);
            break;

        case VENDOR_BUY_RESULT::VENDOR_BUY_REQUIRES_RANK:
            CGGameUI::DisplayError(ERR_CANT_EQUIP_RANK);
            break;

        case VENDOR_BUY_RESULT::VENDOR_BUY_REQUIRES_REPUTATION:
            CGGameUI::DisplayError(ERR_CANT_EQUIP_REPUTATION);
            break;

        default:
            CGGameUI::DisplayError(ERR_ITEM_NOT_FOUND);
            break;
    }

    return 1;
}

int32_t Players::OnBuySucceeded(CDataStore* msg) {
    WOWGUID vendor;
    uint32_t slot;
    uint32_t quantity;
    uint32_t count;
    msg->Get(vendor.m_guid);
    msg->Get(slot);
    msg->Get(quantity);
    msg->Get(count);

    if (vendor == Players::s_lastVendorListReceived) {
        CGMerchantInfo::UpdateItemQuantity(vendor, slot, quantity);
    }

    return 1;
}

int32_t Players::OnSellResponse(CDataStore* msg) {
    WOWGUID vendor;
    WOWGUID item;
    uint8_t result;
    msg->Get(vendor.m_guid);
    msg->Get(item.m_guid);
    msg->Get(result);

    if (result == VENDOR_SELL_RESULT::VENDOR_SELL_SUCCESS) {
        return 1;
    }

    UIErrors error;

    switch (result) {
        case VENDOR_SELL_RESULT::VENDOR_SELL_ITEM_NOT_FOUND:
            error = ERR_ITEM_NOT_FOUND;
            break;

        case VENDOR_SELL_RESULT::VENDOR_SELL_NOT_INTERESTED:
            error = ERR_VENDOR_NOT_INTERESTED;
            break;

        case VENDOR_SELL_RESULT::VENDOR_SELL_HOSTILE:
            error = ERR_VENDOR_HATES_YOU;
            break;

        case VENDOR_SELL_RESULT::VENDOR_SELL_NOT_OWNER:
            error = ERR_NOT_OWNER;
            break;

        case VENDOR_SELL_RESULT::VENDOR_SELL_NONEMPTY_BAG:
            error = ERR_DESTROY_NONEMPTY_BAG;
            break;

        case VENDOR_SELL_RESULT::VENDOR_SELL_DOESNT_BUY:
            error = ERR_VENDOR_DOESNT_BUY;
            break;

        case VENDOR_SELL_RESULT::VENDOR_SELL_MUST_REPAIR:
            error = ERR_MUST_REPAIR_DURABILITY;
            break;

        case VENDOR_SELL_RESULT::VENDOR_SELL_INTERNAL_BAG_ERROR:
            error = ERR_INTERNAL_BAG_ERROR;
            break;

        default:
            error = ERR_MAX_VALUE;
            break;
    }

    if (error != ERR_MAX_VALUE) {
        Unit unit = Unit::Find(vendor);

        if (unit) {
            CGGameUI::AddErrorMessage(Units::GetFrameScriptText(unit, CGGameUI::GetErrorToken(error), -1), 1);
        }
    }

    if (item) {
        CGGameUI::UnlockItem(item);
    }

    return 1;
}

static uint32_t s_talentWipeCost;

int32_t Players::OnTrainerList(CDataStore* msg) {
    WOWGUID trainer;
    msg->Get(trainer.m_guid);
    uint32_t type;
    msg->Get(type);
    uint32_t count;
    msg->Get(count);

    // A service takes 38 bytes of the packet: a list that claims more of them than the packet holds is dropped.
    if (count > msg->clampCount(count, 38)) {
        msg->fail();
        return 1;
    }

    std::vector<int32_t> spellIds(count);
    std::vector<uint8_t> states(count);
    std::vector<int32_t> moneyCosts(count);
    std::vector<int32_t> talentCosts(count);
    std::vector<int32_t> professionCosts(count);
    std::vector<uint8_t> levelReqs(count);
    std::vector<int32_t> skillReqs(count);
    std::vector<int32_t> skillRankReqs(count);
    std::vector<int32_t> stepSpells(count);
    std::vector<int32_t> abilityReqs0(count);
    std::vector<int32_t> abilityReqs1(count);
    std::vector<int32_t> abilityReqs2(count);

    for (uint32_t i = 0; i < count; i++) {
        msg->Get(reinterpret_cast<uint32_t&>(spellIds[i]));
        msg->Get(states[i]);
        msg->Get(reinterpret_cast<uint32_t&>(moneyCosts[i]));
        msg->Get(reinterpret_cast<uint32_t&>(talentCosts[i]));
        msg->Get(reinterpret_cast<uint32_t&>(professionCosts[i]));
        msg->Get(levelReqs[i]);
        msg->Get(reinterpret_cast<uint32_t&>(skillReqs[i]));
        msg->Get(reinterpret_cast<uint32_t&>(skillRankReqs[i]));
        stepSpells[i] = 0;
        msg->Get(reinterpret_cast<uint32_t&>(abilityReqs0[i]));
        msg->Get(reinterpret_cast<uint32_t&>(abilityReqs1[i]));
        msg->Get(reinterpret_cast<uint32_t&>(abilityReqs2[i]));

        // The state of a service is counted in a table with one place for each state.
        if (states[i] >= NUM_TRAINER_SERVICE_TYPES) {
            msg->fail();
            return 1;
        }
    }

    char greeting[2048];
    msg->GetString(greeting, sizeof(greeting));
    const int32_t* pointCosts[2] = { talentCosts.data(), professionCosts.data() };
    const int32_t* abilityReqs[3] = { abilityReqs0.data(), abilityReqs1.data(), abilityReqs2.data() };

    if (trainer == s_lastTrainerRequest || trainer == CGGossipInfo::s_gossip) {
        CGClassTrainer::SetTrainer(trainer, static_cast<TRAINER_TYPE>(type));
        CGClassTrainer::AddServices(count, spellIds.data(), moneyCosts.data(), pointCosts, levelReqs.data(), skillReqs.data(), skillRankReqs.data(), stepSpells.data(), abilityReqs, states.data(), greeting);
    }

    return 1;
}

void Players::TalkToTalentMaster(Player player, const WOWGUID& guid, uint32_t cost) {
    WOWGUID target = guid ? guid : s_talentMaster;
    Unit unit = Unit::Find(target);

    if (!unit) {
        return;
    }

    C3Vector position = player->GetPosition();
    C3Vector unitPosition = unit->GetPosition();
    float dy = unitPosition.y - position.y;
    float dx = unitPosition.x - position.x;
    float reach = unit.Fields().unitFieldCombatreach + NPC_INTERACT_DISTANCE;

    if (reach * reach < dx * dx + dy * dy + (unitPosition.z - position.z) * (unitPosition.z - position.z)) {
        return;
    }

    if (guid) {
        s_talentMaster = guid;
        s_talentWipeCost = cost;
        FrameScript_SignalEvent(SCRIPT_EVENT_CONFIRM_TALENT_WIPE, "%d", cost);
    } else if (s_talentWipeCost <= Players::GetCoinage(player)) {
        CDataStore msg;
        msg.Put(static_cast<uint32_t>(MSG_TALENT_WIPE_CONFIRM));
        msg.Put(s_talentMaster.m_guid);
        msg.Finalize();
        ClientServices::Send2(&msg);
    } else {
        CGGameUI::DisplayError(ERR_NOT_ENOUGH_MONEY);
    }
}

uint32_t Players::GetBuybackPrice(Player player, uint32_t slot) {
    if (slot < 12) {
        return player.PlayerData().m_playerFieldBuybackPrice1[slot];
    }

    return 0;
}
