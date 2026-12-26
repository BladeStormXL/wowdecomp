#include "game/entities/players/PlayerGuild.h"
#include <cstdint>
#include <cstring>
#include <iterator>
#include "engine/base/CDataStore.h"
#include "engine/console/ConsoleVar.h"
#include "engine/storm/storm.h"
#include "engine/ui/script/FrameScript.h"
#include "game/data/cache/DBCacheInstances.h"
#include "game/data/cache/GuildStats.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/names/ValidateName.h"
#include "game/data/records/ItemDisplayInfoRec.h"
#include "game/entities/appearance/CharacterComponent.h"
#include "game/entities/appearance/Types.h"
#include "game/entities/effects/CDrawBowString.h"
#include "game/entities/items/Bag_C.h"
#include "game/entities/items/Items.h"
#include "game/entities/items/VisibleItem_C.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/players/Players.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAppearance.h"
#include "game/entities/units/UnitNames.h"
#include "game/entities/units/UnitWeapons.h"
#include "game/network/Types.h"
#include "game/network/client-services/ClientServices.h"
#include "game/ui/calendar/Calendar.h"
#include "game/ui/chat/CGAutoCompleteName.h"
#include "game/ui/chat/ChatFrame.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/ScriptEvents.h"
#include "game/ui/framework/Types.h"
#include "game/ui/guild/CGTabardCreationFrame.h"
#include "game/ui/guild/GuildBankFrame.h"
#include "game/ui/guild/GuildInfo.h"
#include "game/ui/social/FriendList.h"
#include "game/world/time/WowTime.h"

uint8_t Players::s_tabardSavePending;

static const UIErrors s_guildEmblemErrors[6] = { ERR_GUILDEMBLEM_SUCCESS, ERR_GUILDEMBLEM_INVALID_TABARD_COLORS, ERR_GUILDEMBLEM_NOGUILD, ERR_GUILDEMBLEM_NOTGUILDMASTER, ERR_GUILDEMBLEM_NOTENOUGHMONEY, ERR_MAX_VALUE };

void Players::TurnOnGuildTabardPurchase(Player player) {
    if (player.State().m_appearance->m_characterComponent) {
        player.State().m_appearance->m_characterComponent->m_flags |= CCharacterComponent::FLAGS::TABARD_PREVIEW_AND_GEOSETS;
        player.State().m_appearance->m_characterComponent->RenderPrep(1);
    }

    WOWGUID guid = player->m_obj->m_guid;
    CGGameUI::UnitModelUpdate(guid, UI_MODEL_UPDATE_ALL);
}

void Players::AcceptGuild() {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_GUILD_ACCEPT));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::DeclineGuild() {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_GUILD_DECLINE_INVITATION));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

int32_t Packet_SMSG_GUILD_INVITE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    char guild[96];
    char inviter[48];
    msg->GetString(inviter, sizeof(inviter));
    msg->GetString(guild, sizeof(guild));
    CGGameUI::OpenGuildInvite(inviter, guild);
    CGGameUI::DisplayError(ERR_INVITED_TO_GUILD_SSS, inviter, inviter, guild);
    return 1;
}

int32_t Packet_SMSG_GUILD_INFO(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    WowTime created;
    char name[96];
    uint32_t numMembers;
    uint32_t numAccounts;
    msg->GetString(name, sizeof(name));
    *msg >> created;
    msg->Get(numMembers);
    msg->Get(numAccounts);
    char buffer[3000];
    SStrPrintf(buffer, sizeof(buffer), FrameScript_GetFormat("GUILD_NAME_TEMPLATE", -1, GENDER_NOT_APPLICABLE), name);
    CGChat::AddChatMessage(buffer, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
    SStrPrintf(buffer, sizeof(buffer), FrameScript_GetFormat("GUILD_INFO_TEMPLATE", -1, GENDER_NOT_APPLICABLE), created.m_month + 1, created.m_monthDay + 1, created.m_year + 2000, numMembers, numAccounts);
    CGChat::AddChatMessage(buffer, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
    return 1;
}

int32_t Packet_MSG_TABARDVENDOR_ACTIVATE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    WOWGUID vendor;
    msg->Get(vendor.m_guid);
    CGTabardCreationFrame::Open(vendor);
    return 1;
}

int32_t Packet_SMSG_GUILD_COMMAND_RESULT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    GUILD_COMMAND_TYPE command;
    char name[96];
    GUILD_COMMAND_RESULT result;
    msg->Get(reinterpret_cast<uint32_t&>(command));
    msg->GetString(name, sizeof(name));
    msg->Get(reinterpret_cast<uint32_t&>(result));

    if (result == GUILD_COMMAND_RESULT::GUILD_RESULT_SUCCESS) {
        switch (command) {
            case GUILD_COMMAND_CREATE: {
                CGGameUI::DisplayError(ERR_GUILD_CREATE_S, name);
                break;
            }

            case GUILD_COMMAND_INVITE: {
                CGGameUI::DisplayError(ERR_GUILD_INVITE_S, name);
                break;
            }

            case GUILD_COMMAND_QUIT: {
                CGAutoCompleteName::RemoveFlagsFromAllNodes(AUTOCOMPLETE_FLAG_IN_GUILD);
                CGGameUI::DisplayError(ERR_GUILD_QUIT_S, name);
                WOWGUID none = WOWGUID();
                CGGuildBankInfo::SetGuildBanker(none);
                break;
            }

            case GUILD_COMMAND_FOUNDER: {
                CGGameUI::DisplayError(ERR_GUILD_FOUNDER_S, name);
                break;
            }

            case GUILD_COMMAND_UNKNOWN_19:
            case GUILD_COMMAND_UNKNOWN_20: {
                UpdateGuildRoster(1);
                break;
            }
        }

        return 1;
    }

    switch (result) {
        case GUILD_COMMAND_RESULT::GUILD_RESULT_INTERNAL: {
            CGGameUI::DisplayError(ERR_GUILD_INTERNAL);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_ALREADY_IN_GUILD: {
            CGGameUI::DisplayError(ERR_ALREADY_IN_GUILD);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_PLAYER_ALREADY_IN_GUILD: {
            CGGameUI::DisplayError(ERR_ALREADY_IN_GUILD_S, name);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_ALREADY_INVITED: {
            CGGameUI::DisplayError(ERR_INVITED_TO_GUILD);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_PLAYER_ALREADY_INVITED: {
            CGGameUI::DisplayError(ERR_ALREADY_INVITED_TO_GUILD_S, name);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_NAME_INVALID: {
            CGGameUI::DisplayNameError(NAME_FAILURE);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_NAME_EXISTS: {
            CGGameUI::DisplayError(ERR_GUILD_NAME_EXISTS_S, name);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_LEADER_CANNOT_LEAVE_OR_NO_PERMISSION: {
            if (command == GUILD_COMMAND_QUIT) {
                CGGameUI::DisplayError(ERR_GUILD_LEADER_LEAVE);
            } else {
                CGGameUI::DisplayError(ERR_GUILD_PERMISSIONS);
            }

            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_NOT_IN_GUILD: {
            CGGameUI::DisplayError(ERR_GUILD_PLAYER_NOT_IN_GUILD);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_PLAYER_NOT_IN_GUILD: {
            CGGameUI::DisplayError(ERR_GUILD_PLAYER_NOT_IN_GUILD_S, name);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_PLAYER_NOT_FOUND: {
            CGGameUI::DisplayError(ERR_GUILD_PLAYER_NOT_FOUND_S, name);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_NOT_ALLIED: {
            CGGameUI::DisplayError(ERR_GUILD_NOT_ALLIED);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_RANK_TOO_HIGH: {
            CGGameUI::DisplayError(ERR_GUILD_RANK_TOO_HIGH_S, name);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_RANK_TOO_LOW: {
            CGGameUI::DisplayError(ERR_GUILD_RANK_TOO_LOW_S, name);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_RANKS_LOCKED: {
            CGGameUI::DisplayError(ERR_GUILD_RANKS_LOCKED);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_RANK_IN_USE: {
            CGGameUI::DisplayError(ERR_GUILD_RANK_IN_USE);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_IGNORING_YOU: {
            CGGameUI::DisplayError(ERR_IGNORING_YOU_S, name);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_REFRESH_ROSTER: {
            if (command == GUILD_COMMAND_UNKNOWN_5) {
                UpdateGuildRoster(1);
            }

            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_WITHDRAW_LIMIT: {
            CGGameUI::DisplayError(ERR_GUILD_WITHDRAW_LIMIT);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_NOT_ENOUGH_MONEY: {
            CGGameUI::DisplayError(ERR_GUILD_NOT_ENOUGH_MONEY);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_BANK_FULL: {
            CGGameUI::DisplayError(ERR_GUILD_BANK_FULL);
            break;
        }

        case GUILD_COMMAND_RESULT::GUILD_RESULT_ITEM_NOT_FOUND: {
            CGGameUI::DisplayError(ERR_ITEM_NOT_FOUND);
            break;
        }
    }

    return 1;
}

int32_t Packet_SMSG_GUILD_DECLINE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    char name[48];
    msg->GetString(name, sizeof(name));
    CGGameUI::DisplayError(ERR_GUILD_DECLINE_S, name);
    return 1;
}

bool Players::CanSaveTabardNow() {
    Player player = ClntObjMgrGetActivePlayerObj();

    if (!player) {
        return false;
    }

    WOWGUID none = WOWGUID();

    if (g_guildInfoCache.GetRecord(player.PlayerData().playerGuildid, none, nullptr, nullptr, false) && !Players::s_tabardSavePending) {
        return true;
    }

    return false;
}

void PlayerNameGuildCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    if (!success) {
        return;
    }

    Unit unit = Unit::Find(guid);

    if (unit) {
        Units::UpdateUnitNameText(unit);
    }
}

const char* Players::GetPlayerGuildNameText(Player player) {
    if (!player.PlayerData().playerGuildid) {
        return nullptr;
    }

    WOWGUID guid = player->m_obj->m_guid;
    GuildStats_C* stats = g_guildInfoCache.GetRecord(player.PlayerData().playerGuildid, guid, PlayerNameGuildCallback, player.Object(), false);

    if (!stats) {
        return nullptr;
    }

    return stats->m_name;
}

bool Players::OnGuildChanged(Player player, int32_t guildIdChanged) {
    Units::UpdateUnitNameText(player);
    FrameScript_SignalEvent(SCRIPT_EVENT_TABARD_CANSAVE_CHANGED, nullptr);
    WOWGUID guid = player->m_obj->m_guid;
    Script_SendUnitSignal(guid, SCRIPT_EVENT_PLAYER_GUILD_UPDATE);

    if (guildIdChanged && ClntObjMgrGetActivePlayer() == player->m_obj->m_guid) {
        CGCalendar::GuildChanged();
    }

    VisibleItem_C* tabard = &player.PlayerData().playerVisibleItems[INVSLOT_TABARD];

    if (!tabard || tabard->GetInventoryType() != INVTYPE_TABARD) {
        return false;
    }

    int32_t displayId = tabard->GetDisplayID();

    if (!displayId) {
        return false;
    }

    if (Units::CanEquipItemsInThisForm(player)) {
        Players::LoadGuildTextures(player, displayId);
    }

    return true;
}

void Players::SaveTabard(Player player, int32_t emblemStyle, int32_t emblemColor, int32_t borderStyle, int32_t borderColor, int32_t background, WOWGUID npc) {
    if (emblemStyle < 0 || emblemColor < 0 || borderStyle < 0 || borderColor < 0 || background < 0 || emblemStyle >= 170 || emblemColor >= 17 || borderStyle >= 6 || borderColor >= 17 || background >= 51) {
        CGGameUI::DisplayError(ERR_GUILDEMBLEM_INVALID_TABARD_COLORS);
        return;
    }

    WOWGUID none = WOWGUID();
    GuildStats_C* stats = g_guildInfoCache.GetRecord(player.PlayerData().playerGuildid, none, nullptr, nullptr, false);

    if (!stats) {
        CGGameUI::DisplayError(ERR_GUILDEMBLEM_NOGUILD);
        return;
    }

    if (emblemStyle == stats->m_emblemStyle && emblemColor == stats->m_emblemColor && borderStyle == stats->m_borderStyle && borderColor == stats->m_borderColor && background == stats->m_background) {
        CGGameUI::DisplayError(ERR_GUILDEMBLEM_SAME);
        return;
    }

    if (player.PlayerData().playerGuildrank) {
        CGGameUI::DisplayError(ERR_GUILDEMBLEM_NOTGUILDMASTER);
        return;
    }

    if (Players::GetCoinage(player) < GuildGetTabardCost()) {
        CGGameUI::DisplayError(ERR_NOT_ENOUGH_MONEY);
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(MSG_SAVE_GUILD_EMBLEM));
    msg.Put(npc.m_guid);
    msg.Put(static_cast<uint32_t>(emblemStyle));
    msg.Put(static_cast<uint32_t>(emblemColor));
    msg.Put(static_cast<uint32_t>(borderStyle));
    msg.Put(static_cast<uint32_t>(borderColor));
    msg.Put(static_cast<uint32_t>(background));
    msg.Finalize();
    ClientServices::Send2(&msg);
    Players::s_tabardSavePending = 1;
    FrameScript_SignalEvent(SCRIPT_EVENT_TABARD_SAVE_PENDING, nullptr);
}

bool Players::LoadGuildTextures(Player player, int32_t displayId) {
    ItemDisplayInfoRec rec;

    if (!player.State().m_appearance->m_characterComponent || !g_itemDisplayInfoDB.GetRecord(displayId, &rec) || (player.State().m_appearance->m_characterComponent->m_flags & CCharacterComponent::FLAGS::TABARD_PREVIEW)) {
        return false;
    }

    player.State().m_appearance->m_characterComponent->AddItemBySlot(INVSLOT_TABARD, displayId, 0);

    if (rec.m_flags & ItemDisplayInfoRec::DISPLAY_FLAGS::GUILD_TABARD) {
        int32_t emblemStyle;
        int32_t emblemColor;
        int32_t borderStyle;
        int32_t borderColor;
        int32_t background;

        if (!GuildGetGuildTabard(player->m_obj->m_guid, player.PlayerData().playerGuildid, Players::TabardDrawCallback, player.Object(), emblemStyle, emblemColor, borderStyle, borderColor, background)) {
            return false;
        }

        player.State().m_appearance->m_characterComponent->ApplyGuildColor(emblemStyle, emblemColor, borderStyle, borderColor, background);
    }

    return true;
}

int32_t Packet_MSG_SAVE_GUILD_EMBLEM(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t result;
    msg->Get(result);

    if (result > 5) {
        return 1;
    }

    if (s_guildEmblemErrors[result] != ERR_MAX_VALUE) {
        CGGameUI::DisplayError(s_guildEmblemErrors[result]);
    }

    Players::s_tabardSavePending = 0;

    if (result) {
        FrameScript_SignalEvent(SCRIPT_EVENT_TABARD_SAVE_PENDING, nullptr);
        return 1;
    }

    Player player = ClntObjMgrGetActivePlayerObj();

    if (player) {
        g_guildInfoCache.Invalidate(player.PlayerData().playerGuildid);
    }

    FrameScript_SignalEvent(SCRIPT_EVENT_GUILDTABARD_UPDATE, nullptr);
    return 1;
}

int32_t Packet_SMSG_GUILD_EVENT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint8_t event = 0;
    uint8_t numStrings;
    // The texts the packet does not give are empty, and those past the third are read and dropped.
    char strings[3][1024] = {};
    msg->Get(event);
    msg->Get(numStrings);

    for (uint8_t i = 0; i < numStrings; i++) {
        char extra[1024];
        char* string = i < 3 ? strings[i] : extra;
        msg->GetString(string, sizeof(strings[0]));
        TruncateNewLines(string);
    }

    UIErrors error;
    WOWGUID guid;

    switch (static_cast<GUILD_EVENT>(event)) {
        case GUILD_EVENT_PROMOTION:
            error = ERR_GUILD_PROMOTE_SSS;
            break;

        case GUILD_EVENT_DEMOTION:
            error = ERR_GUILD_DEMOTE_SSS;
            break;

        case GUILD_EVENT_MOTD:
            FrameScript_SignalEvent(SCRIPT_EVENT_GUILD_MOTD, "%s", strings[0]);
            CGGuildInfo::SetMOTD(strings[0]);
            UpdateGuildRoster(1);
            return 1;

        case GUILD_EVENT_JOINED:
            error = ERR_GUILD_JOIN_S;
            msg->Get(guid.m_guid);
            CGAutoCompleteName::AddFlags(guid, AUTOCOMPLETE_FLAG_IN_GUILD | AUTOCOMPLETE_FLAG_ONLINE, 0, strings[0]);
            break;

        case GUILD_EVENT_LEFT:
            error = ERR_GUILD_LEAVE_S;
            msg->Get(guid.m_guid);
            CGAutoCompleteName::RemoveFlags(guid, AUTOCOMPLETE_FLAG_IN_GUILD);
            break;

        case GUILD_EVENT_REMOVED:
            error = ERR_GUILD_REMOVE_SS;
            CGAutoCompleteName::RemoveFlagsByName(strings[0], AUTOCOMPLETE_FLAG_IN_GUILD, true, false);

            if (!SStrCmpUTF8I(ClientServices::GetCharacterName(), strings[0], STORM_MAX_STR)) {
                CGAutoCompleteName::RemoveFlagsFromAllNodes(AUTOCOMPLETE_FLAG_IN_GUILD);
            }

            break;

        case GUILD_EVENT_LEADER_IS:
            error = ERR_GUILD_LEADER_IS_S;
            break;

        case GUILD_EVENT_LEADER_CHANGED:
            error = ERR_GUILD_LEADER_CHANGED_SS;
            break;

        case GUILD_EVENT_DISBANDED:
            error = ERR_GUILD_DISBANDED;
            CGAutoCompleteName::RemoveFlagsFromAllNodes(AUTOCOMPLETE_FLAG_IN_GUILD);
            CGGuildBankInfo::SetGuildBanker(WOWGUID());
            memset(CGGuildBankInfo::m_guildBankTabInfo, 0, sizeof(CGGuildBankInfo::m_guildBankTabInfo));
            break;

        case GUILD_EVENT_RANK_UPDATED: {
            Player player = ClntObjMgrGetActivePlayerObj();

            if (!player) {
                return 1;
            }

            WOWGUID none = WOWGUID();
            GuildStats_C* stats = g_guildInfoCache.GetRecord(player.PlayerData().playerGuildid, none, nullptr, nullptr, false);

            if (!stats) {
                return 1;
            }

            uint32_t rank = SStrToInt(strings[0]);
            char name[64];
            SStrCopy(name, strings[1], sizeof(name));

            if (rank < std::size(stats->m_rankNames)) {
                ScrubString(name, stats->m_rankNames[rank], 16, sizeof(stats->m_rankNames[rank]), SCRUB_FLAG_TRUNCATE_NEWLINES);
            }

            stats->m_numRanks = SStrToInt(strings[2]);
            UpdateGuildRoster(1);

            if (player.PlayerData().playerGuildrank != rank) {
                return 1;
            }

            CGGuildInfo::QueryPermissions();

            if (CGGuildBankInfo::m_banker == WOWGUID()) {
                return 1;
            }

            SendGuildBankQueryTabOpcode(CGGuildBankInfo::m_currentTab);
            return 1;
        }

        case GUILD_EVENT_RANK_COUNT_UPDATED: {
            Player player = ClntObjMgrGetActivePlayerObj();

            if (!player) {
                return 1;
            }

            WOWGUID none = WOWGUID();
            GuildStats_C* stats = g_guildInfoCache.GetRecord(player.PlayerData().playerGuildid, none, nullptr, nullptr, false);

            if (!stats) {
                return 1;
            }

            stats->m_numRanks = SStrToInt(strings[0]);
            UpdateGuildRoster(1);
            return 1;
        }

        case GUILD_EVENT_SIGNED_ON:
            msg->Get(guid.m_guid);
            CGAutoCompleteName::AddFlags(guid, AUTOCOMPLETE_FLAG_ONLINE, 0, strings[0]);

            if (!g_guildMemberNotifyCVar->m_intValue || !SStrCmp(ClientServices::GetCharacterName(), strings[0], STORM_MAX_STR) || FriendList::s_friendList->IsFriend(guid)) {
                return 1;
            }

            CGGameUI::DisplayError(ERR_FRIEND_ONLINE_SS, strings[0], strings[0]);
            return 1;

        case GUILD_EVENT_SIGNED_OFF:
            msg->Get(guid.m_guid);
            CGAutoCompleteName::RemoveFlags(guid, AUTOCOMPLETE_FLAG_ONLINE);

            if (!g_guildMemberNotifyCVar->m_intValue || !SStrCmp(ClientServices::GetCharacterName(), strings[0], STORM_MAX_STR) || FriendList::s_friendList->IsFriend(guid)) {
                return 1;
            }

            CGGameUI::DisplayError(ERR_FRIEND_OFFLINE_S, strings[0]);
            return 1;

        case GUILD_EVENT_BANK_BAG_SLOTS_CHANGED:
            SendGuildBankQueryTabOpcode(CGGuildBankInfo::m_currentTab);
            FrameScript_SignalEvent(SCRIPT_EVENT_GUILDBANKBAGSLOTS_CHANGED, nullptr);
            return 1;

        case GUILD_EVENT_BANK_TAB_ADDED:
            if (CGGuildBankInfo::m_numTabs < MAX_GUILDBANK_TABS) {
                CGGuildBankInfo::m_numTabs++;
            }

            FrameScript_SignalEvent(SCRIPT_EVENT_GUILDBANK_UPDATE_TABS, nullptr);
            return 1;

        case GUILD_EVENT_BANK_TAB_UPDATED:
            CGGuildBankInfo::UpdateTabInfo(static_cast<uint8_t>(SStrToInt(strings[0])), strings[1], strings[2]);
            return 1;

        case GUILD_EVENT_BANK_MONEY_SET: {
            uint64_t money = 0;
            sscanf(strings[0], "%016I64X", &money);
            CGGuildBankInfo::m_money = money;
            CDataStore query;
            query.Put(static_cast<uint32_t>(MSG_GUILD_BANK_MONEY_WITHDRAWN));
            query.Finalize();
            ClientServices::Send2(&query);
            FrameScript_SignalEvent(SCRIPT_EVENT_GUILDBANK_UPDATE_MONEY, nullptr);
            return 1;
        }

        case GUILD_EVENT_BANK_REFRESH: {
            SendGuildBankQueryTabOpcode(CGGuildBankInfo::m_currentTab);
            CDataStore query;
            query.Put(static_cast<uint32_t>(MSG_GUILD_BANK_MONEY_WITHDRAWN));
            query.Finalize();
            ClientServices::Send2(&query);
            return 1;
        }

        case GUILD_EVENT_BANK_TEXT_CHANGED: {
            int32_t tab = atol(strings[0]);
            CGGuildBankInfo::SetTextUpdate(tab, 1);
            FrameScript_SignalEvent(SCRIPT_EVENT_GUILDBANK_TEXT_CHANGED, "%d", tab + 1);
            return 1;
        }

        default:
            error = ERR_GUILD_INTERNAL;
            break;
    }

    // All three texts, whatever the count: the message of the event decides how many it prints.
    CGGameUI::DisplayError(error, strings[0], strings[1], strings[2]);
    UpdateGuildRoster(1);
    return 1;
}

void Players::TabardDrawCallback(int32_t guildID, const WOWGUID& guid, void* param, bool success) {
    if (!guildID || !success) {
        return;
    }

    WOWGUID none = WOWGUID();

    if (!g_guildInfoCache.GetRecord(guildID, none, nullptr, nullptr, false)) {
        return;
    }

    Player player = Player::Find(guid);

    if (!player) {
        return;
    }

    int32_t emblemStyle;
    int32_t emblemColor;
    int32_t borderStyle;
    int32_t borderColor;
    int32_t background;

    if (GuildGetGuildTabard(guid, guildID, nullptr, nullptr, emblemStyle, emblemColor, borderStyle, borderColor, background) && player.State().m_appearance->m_characterComponent) {
        player.State().m_appearance->m_characterComponent->ApplyGuildColor(emblemStyle, emblemColor, borderStyle, borderColor, background);
    }
}

void Players::TurnOffGuildTabardPurchase(Player player) {
    if (player.State().m_appearance->m_characterComponent) {
        player.State().m_appearance->m_characterComponent->TurnOffGuildTabardPurchase();
    }

    CGBag_C* bag = player->GetBag();

    if (!bag) {
        SErrDisplayAppFatalMessage("", "", 0);
    }

    WOWGUID tabard = bag->m_numSlots > INVSLOT_TABARD ? bag->m_slots[INVSLOT_TABARD] : WOWGUID();
    Item item = Item::Find(tabard);

    if (item && Items::GetInventoryType(item) == INVTYPE_TABARD) {
        int32_t displayId = Items::GetDisplayID(item);

        if (displayId) {
            Players::LoadGuildTextures(player, displayId);
        }
    }

    CGGameUI::UnitModelUpdate(player->m_obj->m_guid, UI_MODEL_UPDATE_ALL);
}
