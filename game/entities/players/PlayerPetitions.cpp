#include "game/entities/players/PlayerPetitions.h"
#include <cstdint>
#include <cstring>
#include <iterator>
#include <malloc.h>
#include <windows.h>
#include "engine/base/CDataStore.h"
#include "engine/console/IConsole.h"
#include "engine/storm/storm.h"
#include "engine/ui/script/FrameScript.h"
#include "game/data/cache/CGPetition.h"
#include "game/data/cache/DBCacheInstances.h"
#include "game/data/names/NameCache.h"
#include "game/entities/appearance/Types.h"
#include "game/entities/items/Bag_C.h"
#include "game/entities/items/Item.h"
#include "game/entities/items/Items.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/network/Types.h"
#include "game/network/client-services/ClientServices.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/Types.h"
#include "game/ui/guild/GuildRegistrar.h"
#include "game/ui/guild/PetitionInfo.h"
#include "game/ui/guild/PetitionVendor.h"
#include "game/ui/social/FriendList.h"

int32_t Players::s_turnInArenaCharter;

int32_t Players::OnPetitionShowSignatures(CDataStore* msg) {
    WOWGUID petition;
    WOWGUID owner;
    uint32_t id;
    uint8_t count;
    msg->Get(petition.m_guid);
    msg->Get(owner.m_guid);
    msg->Get(id);
    msg->Get(count);
    WOWGUID* guids = static_cast<WOWGUID*>(alloca(sizeof(WOWGUID) * count));
    uint32_t* choices = static_cast<uint32_t*>(alloca(sizeof(uint32_t) * count));

    for (uint8_t i = 0; i < count; i++) {
        msg->Get(guids[i].m_guid);
        msg->Get(choices[i]);
    }

    if (!FriendList::s_friendList->IsIgnored(owner, true)) {
        CGPetitionInfo::SetPetition(petition, id, owner);
        CGPetitionInfo::SetSignatures(count, guids, choices);
    }

    return 1;
}

void Players::RequestPetitionSignatures(WOWGUID petition) {
    if (!petition) {
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_PETITION_SHOW_SIGNATURES));
    msg.Put(petition.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

int32_t Players::OnPetitionShowList(CDataStore* msg) {
    static GuildPetitionInfo petitionList[10];
    WOWGUID vendor;
    uint8_t count = 0;
    msg->Get(vendor.m_guid);
    msg->Get(count);
    memset(petitionList, 0, sizeof(petitionList));

    // The list has ten places: what the packet holds past them stays unread.
    if (count > std::size(petitionList)) {
        count = static_cast<uint8_t>(std::size(petitionList));
    }

    for (uint32_t i = 0; i < count; i++) {
        msg->Get(petitionList[i].m_index);
        msg->Get(petitionList[i].m_itemID);
        msg->Get(petitionList[i].m_displayID);
        msg->Get(petitionList[i].m_cost);
        msg->Get(petitionList[i].m_charterType);
        msg->Get(petitionList[i].m_requiredSignatures);
    }

    Unit unit = Unit::Find(vendor);

    if (!unit) {
        return 1;
    }

    if ((unit.Fields().unitNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_PETITIONER) && (unit.Fields().unitNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_TABARD_DESIGNER)) {
        CGGuildRegistrar::SetRegistrar(vendor, petitionList);
        return 1;
    }

    CGPetitionVendorInfo::ShowPetitionList(vendor, petitionList, count);
    return 1;
}

void Players::BuyPetition(const WOWGUID& vendor, CGPetition* petition) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_PETITION_BUY));
    msg.Put(vendor.m_guid);
    petition->Pack(&msg);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

int32_t Players::OnPetitionDecline(CDataStore* msg) {
    WOWGUID guid;
    msg->Get(guid.m_guid);
    WOWGUID none = WOWGUID();
    NameCache* name = g_nameDBCache.GetRecord(guid.m_guid, none, nullptr, nullptr, false);

    if (name) {
        CGGameUI::DisplayError(ERR_PETITION_DECLINED_S, name->m_name);
    }

    return 1;
}

int32_t Players::OnTurnInPetitionResults(CDataStore* msg) {
    uint32_t result;
    msg->Get(result);

    switch (static_cast<PETITION_TURNIN_RESULT>(result)) {
        case PETITION_TURNIN_SUCCESS: {
            FrameScript_SignalEvent(SCRIPT_EVENT_GUILD_REGISTRAR_CLOSED, nullptr);
            break;
        }

        case PETITION_TURNIN_IN_GUILD: {
            CGGameUI::DisplayError(ERR_PETITION_IN_GUILD);
            break;
        }

        case PETITION_TURNIN_NOT_ENOUGH_SIGNATURES: {
            CGGameUI::DisplayError(ERR_PETITION_NOT_ENOUGH_SIGNATURES);
            break;
        }

        case PETITION_TURNIN_GUILD_PERMISSIONS: {
            CGGameUI::DisplayError(ERR_GUILD_PERMISSIONS);
            break;
        }

        default: {
            ConsoleWrite("Petition error", DEFAULT_COLOR);
            break;
        }
    }

    return 1;
}

int32_t Players::OnPetitionRename(CDataStore* msg) {
    WOWGUID guid;
    char name[96];
    msg->Get(guid.m_guid);
    msg->GetString(name, sizeof(name));

    if (!name[0]) {
        return 1;
    }

    Item item = Item::Find(guid);

    if (!item || !Items::IsPetition(item) || !item.Fields().m_itemFieldEnchantment[CGItemData::ENCHANTMENT_SLOT::PETITION].id) {
        return 1;
    }

    WOWGUID none = WOWGUID();
    int32_t id = Items::IsPetition(item) ? item.Fields().m_itemFieldEnchantment[CGItemData::ENCHANTMENT_SLOT::PETITION].id : 0;
    CGPetition* petition = g_petitionCache.GetRecord(id, none, nullptr, nullptr, false);

    if (petition) {
        SStrCopy(petition->m_title, name, sizeof(petition->m_title));
        FrameScript_SignalEvent(SCRIPT_EVENT_PETITION_SHOW, nullptr);
    }

    return 1;
}

void GuildCharterTurnInCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    if (!success) {
        return;
    }

    Player player = ClntObjMgrGetActivePlayerObj();

    if (player) {
        Players::TurnInGuildCharter(player);
    }
}

void Players::TurnInGuildCharter(Player player) {
    for (uint32_t i = BACKPACK_FIRST; i <= BACKPACK_LAST; i++) {
        WOWGUID guid = WOWGUID{ player.State().m_items.m_bag.GetItemGuid(i) };

        if (!guid) {
            continue;
        }

        Item item = Item::Find(guid);

        if (!item || !Items::IsPetition(item)) {
            continue;
        }

        int32_t id = Items::IsPetition(item) ? item.Fields().m_itemFieldEnchantment[CGItemData::ENCHANTMENT_SLOT::PETITION].id : 0;
        CGPetition* petition = g_petitionCache.GetRecord(id, guid, GuildCharterTurnInCallback, nullptr, false);

        if (!petition) {
            return;
        }

        if (!petition->m_staticType) {
            CDataStore msg;
            msg.Put(static_cast<uint32_t>(CMSG_TURN_IN_PETITION));
            msg.Put(item.Guid().m_guid);
            msg.Finalize();
            ClientServices::Send2(&msg);
            return;
        }
    }

    for (uint32_t i = INVSLOT_BAG0; i <= INVSLOT_BAG3; i++) {
        WOWGUID bagGuid = WOWGUID{ player.State().m_items.m_bag.GetItemGuid(i) };
        Item container = Item::Find(bagGuid);

        if (!container) {
            continue;
        }

        for (uint32_t j = 0; j < static_cast<uint32_t>(container.Bag()->m_numSlots); j++) {
            CGBag_C* bag = container.Bag();
            WOWGUID guid = WOWGUID{ bag->GetItemGuid(j) };

            if (!guid) {
                continue;
            }

            Item item = Item::Find(guid);

            if (!item || !Items::IsPetition(item)) {
                continue;
            }

            int32_t id = Items::IsPetition(item) ? item.Fields().m_itemFieldEnchantment[CGItemData::ENCHANTMENT_SLOT::PETITION].id : 0;
            CGPetition* petition = g_petitionCache.GetRecord(id, guid, GuildCharterTurnInCallback, nullptr, false);

            if (!petition) {
                return;
            }

            if (!petition->m_staticType) {
                CDataStore msg;
                msg.Put(static_cast<uint32_t>(CMSG_TURN_IN_PETITION));
                msg.Put(item.Guid().m_guid);
                msg.Finalize();
                ClientServices::Send2(&msg);
                return;
            }
        }
    }

    CGGameUI::DisplayError(ERR_NO_GUILD_CHARTER);
}

void ArenaCharterTurnInCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    if (!success) {
        return;
    }

    Player player = ClntObjMgrGetActivePlayerObj();

    if (player && Players::TurnInArenaCharter(player, Players::s_turnInArenaCharter)) {
        FrameScript_SignalEvent(SCRIPT_EVENT_PETITION_VENDOR_UPDATE, nullptr);
    }
}

int32_t Players::TurnInArenaCharter(Player player, int32_t turnIn) {
    BOOL found = 0;
    Item charter;
    uint32_t teamSize = CGPetitionVendorInfo::m_arenaTeamSize;
    uint32_t background = CGPetitionVendorInfo::m_arenaBackgroundColor;
    uint32_t emblemStyle = CGPetitionVendorInfo::m_arenaEmblemStyle;
    uint32_t emblemColor = CGPetitionVendorInfo::m_arenaEmblemColor;
    uint32_t borderStyle = CGPetitionVendorInfo::m_arenaBorderStyle;
    uint32_t borderColor = CGPetitionVendorInfo::m_arenaBorderColor;
    Players::s_turnInArenaCharter = turnIn;

    for (uint32_t i = BACKPACK_FIRST; i <= BACKPACK_LAST && !found; i++) {
        WOWGUID guid = WOWGUID{ player.State().m_items.m_bag.GetItemGuid(i) };

        if (!guid) {
            continue;
        }

        Item item = Item::Find(guid);
        charter = item;

        if (!item || !Items::IsPetition(item)) {
            continue;
        }

        int32_t id = Items::IsPetition(item) ? item.Fields().m_itemFieldEnchantment[CGItemData::ENCHANTMENT_SLOT::PETITION].id : 0;
        CGPetition* petition = g_petitionCache.GetRecord(id, guid, ArenaCharterTurnInCallback, nullptr, false);

        if (petition && petition->m_staticType == CGPetition::STATIC_TYPE_ARENA && (!turnIn || petition->m_minSignatures == teamSize - 1)) {
            found = 1;
        }
    }

    for (uint32_t i = INVSLOT_BAG0; i <= INVSLOT_BAG3 && !found; i++) {
        WOWGUID bagGuid = WOWGUID{ player.State().m_items.m_bag.GetItemGuid(i) };
        Item container = Item::Find(bagGuid);

        if (!container) {
            continue;
        }

        for (uint32_t j = 0; j < static_cast<uint32_t>(container.Bag()->m_numSlots); j++) {
            CGBag_C* bag = container.Bag();
            WOWGUID guid = WOWGUID{ bag->GetItemGuid(j) };

            if (!guid) {
                continue;
            }

            Item item = Item::Find(guid);

            if (!item) {
                continue;
            }

            charter = item;

            if (!Items::IsPetition(item)) {
                continue;
            }

            int32_t id = Items::IsPetition(item) ? item.Fields().m_itemFieldEnchantment[CGItemData::ENCHANTMENT_SLOT::PETITION].id : 0;
            CGPetition* petition = g_petitionCache.GetRecord(id, guid, ArenaCharterTurnInCallback, nullptr, false);

            if (petition && petition->m_staticType == CGPetition::STATIC_TYPE_ARENA && (!turnIn || petition->m_minSignatures == teamSize - 1)) {
                found = 1;
                break;
            }
        }
    }

    if (!turnIn) {
        return found;
    }

    if (!found) {
        CGGameUI::DisplayError(ERR_NO_ARENA_CHARTER);
        return 0;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_TURN_IN_PETITION));
    msg.Put(charter.Guid().m_guid);
    msg.Put(background);
    msg.Put(emblemStyle);
    msg.Put(emblemColor);
    msg.Put(borderStyle);
    msg.Put(borderColor);
    msg.Finalize();
    ClientServices::Send2(&msg);
    return 1;
}

int32_t Players::OnSignedResults(Player player, CDataStore* msg) {
    WOWGUID petition;
    msg->Get(petition.m_guid);
    WOWGUID signer;
    msg->Get(signer.m_guid);
    uint32_t result;
    msg->Get(result);

    if (signer != player->m_obj->m_guid) {
        CGPetitionInfo::AddSignature(petition, signer);
        return 1;
    }

    switch (static_cast<PETITION_SIGN_RESULT>(result)) {
        case PETITION_SIGN_SUCCESS:
            CGGameUI::DisplayError(ERR_PETITION_SIGNED);
            FrameScript_SignalEvent(SCRIPT_EVENT_PETITION_CLOSED, nullptr);
            break;
        case PETITION_SIGN_ALREADY_SIGNED:
            CGGameUI::DisplayError(ERR_PETITION_ALREADY_SIGNED);
            break;
        case PETITION_SIGN_IN_GUILD:
            CGGameUI::DisplayError(ERR_PETITION_IN_GUILD);
            break;
        case PETITION_SIGN_CREATOR:
            CGGameUI::DisplayError(ERR_PETITION_CREATOR);
            break;
        case PETITION_SIGN_NOT_SAME_SERVER:
            CGGameUI::DisplayError(ERR_PETITION_NOT_SAME_SERVER);
            break;
        case PETITION_SIGN_FULL:
            CGGameUI::DisplayError(ERR_PETITION_FULL);
            break;
        case PETITION_SIGN_ALREADY_SIGNED_OTHER:
            CGGameUI::DisplayError(ERR_PETITION_ALREADY_SIGNED_OTHER);
            break;
        case PETITION_SIGN_RESTRICTED_ACCOUNT:
            CGGameUI::DisplayError(ERR_PETITION_RESTRICTED_ACCOUNT);
            break;
        default:
            ConsoleWrite("Petition error", DEFAULT_COLOR);
            break;
    }

    return 1;
}
