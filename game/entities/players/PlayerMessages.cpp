#include "game/entities/players/PlayerMessages.h"
#include <cstdint>
#include "engine/base/CDataStore.h"
#include "engine/console/ConsoleVar.h"
#include "engine/console/IConsole.h"
#include "engine/math/C2Vector.h"
#include "engine/math/C3Vector.h"
#include "engine/platform/TimeManager.h"
#include "engine/storm/storm.h"
#include "engine/ui/script/FrameScript.h"
#include "game/data/cache/DBCacheInstances.h"
#include "game/data/cache/QuestCache.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/names/NameCache.h"
#include "game/data/records/AreaTableRec.h"
#include "game/data/records/ChrRacesRec.h"
#include "game/data/records/ItemLimitCategoryRec.h"
#include "game/data/records/SoundEntriesRec.h"
#include "game/data/records/SpellEffectCameraShakesRec.h"
#include "game/entities/items/Bag_C.h"
#include "game/entities/items/Items.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerArenaTeams.h"
#include "game/entities/players/PlayerCombat.h"
#include "game/entities/players/PlayerCombatLog.h"
#include "game/entities/players/PlayerDeath.h"
#include "game/entities/players/PlayerGroup.h"
#include "game/entities/players/PlayerGuild.h"
#include "game/entities/players/PlayerItems.h"
#include "game/entities/players/PlayerLook.h"
#include "game/entities/players/PlayerLoot.h"
#include "game/entities/players/PlayerPetitions.h"
#include "game/entities/players/PlayerQuests.h"
#include "game/entities/players/PlayerSkills.h"
#include "game/entities/players/PlayerSpells.h"
#include "game/entities/players/PlayerStance.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/players/PlayerTalk.h"
#include "game/entities/players/PlayerTravel.h"
#include "game/entities/players/Players.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/UnitAnimation.h"
#include "game/entities/units/UnitCombatLog_C.h"
#include "game/entities/units/Units.h"
#include "game/network/Types.h"
#include "game/network/client-services/ClientServices.h"
#include "game/network/connection/WDataStore.h"
#include "game/sound/SoundInterface2.h"
#include "game/spells/Spell_C.h"
#include "game/ui/calendar/Calendar.h"
#include "game/ui/chat/CGAutoCompleteName.h"
#include "game/ui/chat/ChatFrame.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/Types.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/ui/inventory/CGBankInfo.h"
#include "game/ui/inventory/ContainerFrame.h"
#include "game/ui/loot/LootFrame.h"
#include "game/ui/map/MinimapFrame.h"
#include "game/ui/quests/GossipInfo.h"
#include "game/ui/quests/QuestLog.h"
#include "game/ui/social/FriendList.h"
#include "game/ui/support/Tutorial.h"
#include "game/ui/unit-frames/RuneInfo.h"
#include "game/world/camera/Camera.h"

int32_t OnSummonCancel(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    FrameScript_SignalEvent(SCRIPT_EVENT_CANCEL_SUMMON, nullptr);

    return 1;
}

int32_t Packet_SMSG_BATTLEGROUND_INFO_THROTTLED(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    CGGameUI::DisplayError(ERR_BATTLEGROUND_INFO_THROTTLED);
    return 1;
}

int32_t Packet_SMSG_PLAY_TIME_WARNING(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    int32_t flags;
    int32_t seconds;
    msg->Get(reinterpret_cast<uint32_t&>(flags));
    msg->Get(reinterpret_cast<uint32_t&>(seconds));
    char remaining[30];
    SStrPrintf(remaining, sizeof(remaining), "%2d:%02d", seconds / 60 / 60, seconds / 60 % 60);

    if (flags & PLAYER_FLAG_PARTIAL_PLAY_TIME) {
        CGGameUI::DisplayError(ERR_APPROACHING_PARTIAL_PLAY_TIME, remaining);
    } else if (flags & PLAYER_FLAG_UNKNOWN_30) {
        CGGameUI::DisplayError(ERR_APPROACHING_PARTIAL_PLAY_TIME_2, remaining);
    } else if (flags & PLAYER_FLAG_NO_PLAY_TIME) {
        CGGameUI::DisplayError(ERR_APPROACHING_NO_PLAY_TIME, remaining);
    } else if (flags & PLAYER_FLAG_UNKNOWN_29) {
        CGGameUI::DisplayError(ERR_APPROACHING_NO_PLAY_TIME_2, remaining);
    } else if (flags < 0) {
        CGGameUI::DisplayError(ERR_UNHEALTHY_TIME);
    }

    return 1;
}

int32_t Packet_SMSG_CALENDAR_COMMAND_RESULT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t command;
    char eventName[128];
    char name[48];
    uint32_t result;
    msg->Get(command);
    msg->GetString(eventName, sizeof(eventName));
    msg->GetString(name, sizeof(name));
    msg->Get(result);

    if (result == CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_SUCCESS) {
        return 1;
    }

    switch (result) {
        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_GUILD_EVENTS_EXCEEDED: {
            CGCalendar::CalendarError("CALENDAR_ERROR_GUILD_EVENTS_EXCEEDED", 100);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_EVENTS_EXCEEDED: {
            CGCalendar::CalendarError("CALENDAR_ERROR_EVENTS_EXCEEDED", 30);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_SELF_INVITES_EXCEEDED: {
            CGCalendar::CalendarError("CALENDAR_ERROR_SELF_INVITES_EXCEEDED", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_OTHER_INVITES_EXCEEDED: {
            CGCalendar::CalendarError("CALENDAR_ERROR_OTHER_INVITES_EXCEEDED", reinterpret_cast<uintptr_t>(name));
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_PERMISSIONS: {
            CGCalendar::CalendarError("CALENDAR_ERROR_PERMISSIONS", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_EVENT_INVALID: {
            CGCalendar::CalendarError("CALENDAR_ERROR_EVENT_INVALID", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_NOT_INVITED: {
            CGCalendar::CalendarError("CALENDAR_ERROR_NOT_INVITED", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_INTERNAL: {
            CGCalendar::CalendarError("CALENDAR_ERROR_INTERNAL", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_GUILD_PLAYER_NOT_IN_GUILD: {
            CGCalendar::CalendarError("ERR_GUILD_PLAYER_NOT_IN_GUILD", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_ALREADY_INVITED_TO_EVENT: {
            CGCalendar::CalendarError("CALENDAR_ERROR_ALREADY_INVITED_TO_EVENT_S", reinterpret_cast<uintptr_t>(name));
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_PLAYER_NOT_FOUND: {
            CGCalendar::CalendarError("PLAYER_NOT_FOUND", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_NOT_ALLIED: {
            CGCalendar::CalendarError("CALENDAR_ERROR_NOT_ALLIED", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_IGNORING_YOU: {
            CGCalendar::CalendarError("ERR_IGNORING_YOU_S", reinterpret_cast<uintptr_t>(name));
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_INVITES_EXCEEDED: {
            CGCalendar::CalendarError("CALENDAR_ERROR_INVITES_EXCEEDED", 100);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_INVALID_DATE: {
            CGCalendar::CalendarError("CALENDAR_ERROR_INVALID_DATE", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_INVALID_TIME: {
            CGCalendar::CalendarError("CALENDAR_ERROR_INVALID_TIME", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_NEEDS_TITLE: {
            CGCalendar::CalendarError("CALENDAR_ERROR_NEEDS_TITLE", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_EVENT_PASSED: {
            CGCalendar::CalendarError("CALENDAR_ERROR_EVENT_PASSED", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_EVENT_LOCKED: {
            CGCalendar::CalendarError("CALENDAR_ERROR_EVENT_LOCKED", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_DELETE_CREATOR_FAILED: {
            CGCalendar::CalendarError("CALENDAR_ERROR_DELETE_CREATOR_FAILED", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_SYSTEM_DISABLED: {
            CGCalendar::CalendarError("ERR_SYSTEM_DISABLED", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_RESTRICTED_ACCOUNT: {
            CGCalendar::CalendarError("ERR_RESTRICTED_ACCOUNT", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_ARENA_EVENTS_EXCEEDED: {
            CGCalendar::CalendarError("CALENDAR_ERROR_ARENA_EVENTS_EXCEEDED", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_RESTRICTED_LEVEL: {
            CGCalendar::CalendarError("CALENDAR_ERROR_RESTRICTED_LEVEL", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_USER_SQUELCHED: {
            CGCalendar::CalendarError("ERR_USER_SQUELCHED", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_NO_INVITE: {
            CGCalendar::CalendarError("CALENDAR_ERROR_NO_INVITE", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_EVENT_WRONG_SERVER: {
            CGCalendar::CalendarError("CALENDAR_ERROR_EVENT_WRONG_SERVER", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_INVITE_WRONG_SERVER: {
            CGCalendar::CalendarError("CALENDAR_ERROR_INVITE_WRONG_SERVER", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_NO_GUILD_INVITES: {
            CGCalendar::CalendarError("CALENDAR_ERROR_NO_GUILD_INVITES", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_INVALID_SIGNUP: {
            CGCalendar::CalendarError("CALENDAR_ERROR_INVALID_SIGNUP", 0);
            break;
        }

        case CALENDAR_COMMAND_RESULT::CALENDAR_RESULT_NO_MODERATOR: {
            CGCalendar::CalendarError("CALENDAR_ERROR_NO_MODERATOR", 0);
            break;
        }
    }

    return 1;
}

int32_t Packet_Group_19(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    return CombatLog::HandleSpellRemoveLog(msgId, msg, 0);
}

int32_t Packet_Group_12(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    WOWGUID activePlayer = ClntObjMgrGetActivePlayer();

    if (!activePlayer.m_guid || !ClntObjMgrObjectPtr(activePlayer, TYPE_PLAYER, __FILE__, __LINE__)) {
        return 0;
    }

    switch (msgId) {
        case SMSG_QUEST_GIVER_STATUS:
            return Players::OnQuestGiverStatus(msg);
        case SMSG_QUEST_GIVER_QUEST_LIST_MESSAGE:
            return Players::OnQuestGiverQuestList(msg);
        case SMSG_QUEST_GIVER_QUEST_DETAILS:
            return Players::OnQuestGiverQuestDetails(msg);
        case SMSG_QUEST_GIVER_REQUEST_ITEMS:
            return Players::OnQuestGiverRequestItems(msg);
        case SMSG_QUEST_GIVER_OFFER_REWARD_MESSAGE:
            return Players::OnQuestGiverOfferReward(msg);
        case SMSG_QUEST_GIVER_INVALID_QUEST:
            return Players::OnQuestGiverQuestInvalid(msg);
        case SMSG_QUEST_GIVER_QUEST_COMPLETE:
            return Players::OnQuestGiverQuestComplete(msg);
        case SMSG_QUEST_GIVER_QUEST_FAILED:
            return Players::OnQuestGiverQuestFailed(msg);
        case SMSG_QUEST_LOG_FULL:
            CGGameUI::DisplayError(ERR_QUEST_LOG_FULL);
            return 1;
        case SMSG_QUEST_GIVER_STATUS_MULTIPLE:
            return Players::OnQuestGiverStatusMultiple(msg);
        default:
            return 0;
    }
}

int32_t Packet_Group_17(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t questId;
    msg->Get(questId);
    int32_t expired = CGQuestLog::IsQuestExpiredByID(questId);

    if (!expired) {
        Player player = ClntObjMgrGetActivePlayerObj();

        if (!player) {
            return 1;
        }

        for (int32_t i = 0; i < MAX_QUESTLOG_QUESTS; i++) {
            PlayerQuestLogEntry* entry = i >= 0 && i <= MAX_QUESTLOG_QUESTS ? &player.PlayerData().playerQuestLog[i] : nullptr;

            if (entry && entry->m_questId == questId) {
                if (entry->m_state & QUEST_LOG_ENTRY_FAILED) {
                    expired = 1;
                }

                break;
            }
        }
    }

    WOWGUID none = WOWGUID();
    QuestCache* quest = g_questDBCache.GetRecord(questId, none, nullptr, nullptr, false);

    if (!quest) {
        ConsoleWriteA("Unknown questID (%d) in QuestUpdate", DEFAULT_COLOR, questId);
    }

    if (msgId == SMSG_QUEST_UPDATE_ADD_PVP_CREDIT) {
        uint32_t count;
        msg->Get(count);

        if (expired) {
            return 1;
        }

        if (!quest) {
            return 0;
        }

        CGGameUI::DisplayError(ERR_QUEST_ADD_PLAYER_KILL_SII, count, quest->m_requiredPlayersKilled);
        FrameScript_SignalEvent(SCRIPT_EVENT_QUEST_WATCH_UPDATE, "%d", CGQuestLog::GetQuestIndex(questId));
        return 1;
    }

    switch (msgId) {
        case SMSG_QUEST_UPDATE_FAILED:
        case SMSG_QUEST_UPDATE_FAILED_TIMER: {
            if (msgId == SMSG_QUEST_UPDATE_FAILED_TIMER) {
                CGQuestLog::SetQuestExpiredByID(questId);
            }

            if (quest && !expired) {
                CGGameUI::DisplayError(ERR_QUEST_FAILED_S, quest->m_name);
            }

            return 1;
        }

        case SMSG_QUEST_UPDATE_COMPLETE: {
            if (!quest || expired) {
                return 1;
            }

            if (!quest->m_endText[0]) {
                CGGameUI::DisplayError(ERR_QUEST_UNKNOWN_COMPLETE);
                return 1;
            }

            CGGameUI::DisplayError(ERR_QUEST_OBJECTIVE_COMPLETE_S, quest->m_endText);
            FrameScript_SignalEvent(SCRIPT_EVENT_QUEST_WATCH_UPDATE, "%d", CGQuestLog::GetQuestIndex(questId));
            return 1;
        }

        case SMSG_QUEST_UPDATE_ADD_KILL: {
            int32_t entry;
            uint32_t count;
            uint32_t required;
            WOWGUID guid;
            msg->Get(reinterpret_cast<uint32_t&>(entry));
            msg->Get(count);
            msg->Get(required);
            msg->Get(guid.m_guid);

            if (expired) {
                return 1;
            }

            if (quest) {
                for (uint32_t i = 0; i < QUEST_OBJECTIVES; i++) {
                    if (static_cast<int32_t>(quest->m_objectiveId[i]) == entry && quest->m_objectiveText[i][0]) {
                        CGGameUI::DisplayError(ERR_QUEST_ADD_FOUND_SII, quest->m_objectiveText[i], count, required);
                        FrameScript_SignalEvent(SCRIPT_EVENT_QUEST_WATCH_UPDATE, "%d", CGQuestLog::GetQuestIndex(questId));
                        return 1;
                    }
                }
            }

            if (entry >= 0) {
                WOWGUID requester = WOWGUID();
                CreatureStats_C* creature = g_creatureDBCache.GetRecord(entry, requester, nullptr, nullptr, false);

                if (creature) {
                    const char* name = creature->GetName(FrameScript_GetPluralIndex(required));
                    CGGameUI::DisplayError(ERR_QUEST_ADD_KILL_SII, name, count, required);
                    FrameScript_SignalEvent(SCRIPT_EVENT_QUEST_WATCH_UPDATE, "%d", CGQuestLog::GetQuestIndex(questId));
                }
            } else {
                WOWGUID requester = WOWGUID();
                GameObjectStats_C* gameObject = g_gameObjectDBCache.GetRecord(entry & 0x7FFFFFFF, requester, nullptr, nullptr, false);

                if (gameObject) {
                    const char* name = gameObject->GetName(FrameScript_GetPluralIndex(required));
                    CGGameUI::DisplayError(ERR_QUEST_ADD_FOUND_SII, name, count, required);
                    FrameScript_SignalEvent(SCRIPT_EVENT_QUEST_WATCH_UPDATE, "%d", CGQuestLog::GetQuestIndex(questId));
                }
            }

            return 1;
        }

        default: {
            return 0;
        }
    }
}

int32_t Packet_Group_13(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    WOWGUID activePlayer = ClntObjMgrGetActivePlayer();

    if (!activePlayer.m_guid || !ClntObjMgrObjectPtr(activePlayer, TYPE_PLAYER, __FILE__, __LINE__)) {
        return 0;
    }

    if (msgId == SMSG_TRAINER_LIST) {
        return Players::OnTrainerList(msg);
    }

    if (msgId != SMSG_TRAINER_BUY_FAILED) {
        return 0;
    }

    WOWGUID trainer;
    uint32_t service;
    uint32_t reason;
    msg->Get(trainer.m_guid);
    msg->Get(service);
    msg->Get(reason);

    if (reason == Players::TRAINER_BUY_FAILED_UNAVAILABLE) {
        ConsoleWriteA("Trainer service %d unavailable", DEFAULT_COLOR, service);
    } else if (reason == Players::TRAINER_BUY_FAILED_NOT_ENOUGH_MONEY) {
        ConsoleWriteA("Not enough money for trainer service %d", DEFAULT_COLOR, service);
    } else if (reason == Players::TRAINER_BUY_FAILED_NOT_ENOUGH_SKILL_POINTS) {
        ConsoleWriteA("Not enough skill points for trainer service %d", DEFAULT_COLOR, service);
    }

    return 1;
}

int32_t Packet_SMSG_SUMMON_REQUEST(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    WOWGUID summoner;
    uint32_t area;
    uint32_t timeout;
    msg->Get(summoner.m_guid);
    msg->Get(area);
    msg->Get(timeout);
    Player player = ClntObjMgrGetActivePlayerObj();

    if (!player) {
        return 1;
    }

    if (!Units::IsDeadOrGhost(player)) {
        CGGameUI::SetSummonRequest(summoner, area, timeout);
        return 1;
    }

    WDataStore response;
    response.Put(static_cast<uint32_t>(CMSG_SUMMON_RESPONSE));
    response.Put(summoner.m_guid);
    response.Put(static_cast<uint8_t>(0));
    response.Finalize();
    ClientServices::Send2(&response);
    return 0;
}

int32_t Packet_Group_14(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    if (ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__)) {
        Players::ReadItemResult(msgId, msg);
    }

    return 1;
}

int32_t Packet_SMSG_TIME_SYNC_REQ(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t counter = 0;
    msg->Get(counter);
    Player player = ClntObjMgrGetActivePlayerObj();

    if (player) {
        player.State().m_movement->OnTimeSyncRequest(OsGetAsyncTimeMs(), counter);
    }

    return 1;
}

int32_t Packet_Group_15(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    WOWGUID activePlayer = ClntObjMgrGetActivePlayer();

    if (!activePlayer.m_guid) {
        return 0;
    }

    Player player = Player::Find(activePlayer);

    if (!player) {
        return 0;
    }

    switch (msgId) {
        case SMSG_PETITION_SHOW_LIST:
            return Players::OnPetitionShowList(msg);
        case SMSG_PETITION_SHOW_SIGNATURES:
            return Players::OnPetitionShowSignatures(msg);
        case SMSG_PETITION_SIGN_RESULTS:
            return Players::OnSignedResults(player, msg);
        case MSG_PETITION_DECLINE:
            return Players::OnPetitionDecline(msg);
        case SMSG_TURN_IN_PETITION_RESULT:
            return Players::OnTurnInPetitionResults(msg);
        case MSG_PETITION_RENAME:
            return Players::OnPetitionRename(msg);
        default:
            return 0;
    }
}

int32_t Packet_Group_10(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    WOWGUID activePlayer = ClntObjMgrGetActivePlayer();

    if (!activePlayer.m_guid) {
        return 0;
    }

    Player player = Player::Find(activePlayer);

    if (!player) {
        return 0;
    }

    switch (msgId) {
        case SMSG_VENDOR_INVENTORY:
            return Players::OnListInventory(player, msg);
        case SMSG_SELL_ITEM:
            return Players::OnSellResponse(msg);
        case SMSG_BUY_SUCCEEDED:
            return Players::OnBuySucceeded(msg);
        case SMSG_BUY_FAILED:
            return Players::OnBuyFailed(msg);
        case SMSG_ITEM_REFUND_INFO_RESPONSE:
            return Players::OnRefundInfo(msg);
        case SMSG_ITEM_PURCHASE_REFUND_RESULT:
            return Players::OnItemRefundResult(player, msg);
        default:
            return 0;
    }
}

int32_t Packet_Group_18(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT_FATAL(msg);

    WOWGUID itemGuid;
    msg->Get(itemGuid.m_guid);
    Item item = Item::Find(itemGuid);

    switch (msgId) {
        case SMSG_ITEM_TIME_UPDATE: {
            uint32_t seconds;
            msg->Get(seconds);

            if (item) {
                Items::UpdateExpirationTime(item, seconds);
            }

            return 1;
        }
        case SMSG_ITEM_ENCHANT_TIME_UPDATE: {
            uint32_t slot;
            uint32_t seconds;
            WOWGUID playerGuid;
            msg->Get(slot);
            msg->Get(seconds);
            msg->Get(playerGuid.m_guid);

            if (item) {
                Items::UpdateEnchantmentTime(item, slot, seconds);
                return 1;
            }

            Player player = Player::Find(playerGuid);

            if (player || (player = ClntObjMgrGetActivePlayerObj())) {
                Players::QueueItemEnchantTime(player, itemGuid, slot, seconds);
            }

            return 1;
        }
        case SMSG_SOCKET_GEMS: {
            uint32_t gem1 = 0;
            msg->Get(gem1);
            uint32_t gem2 = 0;
            msg->Get(gem2);
            uint32_t gem3 = 0;
            msg->Get(gem3);
            uint32_t socketBonus = 0;
            msg->Get(socketBonus);

            if (item) {
                Items::UpdateSockets(item, gem1, gem2, gem3, socketBonus);
            }

            return 1;
        }
        default:
            return 0;
    }
}

int32_t Packet_SMSG_DEBUG_SERVER_GEO(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    return 1;
}

void Players::PlayerInitializeMessageHandlers() {
    ClientServices::SetMessageHandler(SMSG_MOUNT_RESULT, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_DISMOUNT_RESULT, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_INVENTORY_CHANGE_FAILURE, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_OPEN_CONTAINER, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_ITEM_PUSH_RESULT, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_VENDOR_INVENTORY, Packet_Group_10, nullptr);
    ClientServices::SetMessageHandler(SMSG_BUY_FAILED, Packet_Group_10, nullptr);
    ClientServices::SetMessageHandler(SMSG_BUY_SUCCEEDED, Packet_Group_10, nullptr);
    ClientServices::SetMessageHandler(SMSG_SELL_ITEM, Packet_Group_10, nullptr);
    ClientServices::SetMessageHandler(SMSG_ITEM_REFUND_INFO_RESPONSE, Packet_Group_10, nullptr);
    ClientServices::SetMessageHandler(SMSG_ITEM_PURCHASE_REFUND_RESULT, Packet_Group_10, nullptr);
    ClientServices::SetMessageHandler(SMSG_LOOT_RESPONSE, PH_LOOT_OPCODES, nullptr);
    ClientServices::SetMessageHandler(SMSG_LOOT_RELEASE, PH_LOOT_OPCODES, nullptr);
    ClientServices::SetMessageHandler(SMSG_LOOT_REMOVED, PH_LOOT_OPCODES, nullptr);
    ClientServices::SetMessageHandler(SMSG_LOOT_SLOT_CHANGED, PH_LOOT_OPCODES, nullptr);
    ClientServices::SetMessageHandler(SMSG_LOOT_MONEY_NOTIFY, PH_LOOT_OPCODES, nullptr);
    ClientServices::SetMessageHandler(SMSG_LOOT_ITEM_NOTIFY, PH_LOOT_OPCODES, nullptr);
    ClientServices::SetMessageHandler(SMSG_LOOT_CLEAR_MONEY, PH_LOOT_OPCODES, nullptr);
    ClientServices::SetMessageHandler(SMSG_LEARNED_SPELL, Packet_SMSG_LEARNED_SPELL, nullptr);
    ClientServices::SetMessageHandler(SMSG_UNLEARNED_SPELLS, Packet_SMSG_REMOVED_SPELL, nullptr);
    ClientServices::SetMessageHandler(SMSG_SUPERCEDED_SPELLS, Packet_SMSG_SUPERCEDED_SPELL, nullptr);
    ClientServices::SetMessageHandler(SMSG_SEND_KNOWN_SPELLS, Packet_SMSG_INITIAL_SPELLS, nullptr);
    ClientServices::SetMessageHandler(SMSG_UPDATE_ACTION_BUTTONS, Packet_SMSG_ACTION_BUTTONS, nullptr);
    ClientServices::SetMessageHandler(SMSG_GROUP_INVITE, Packet_SMSG_GROUP_INVITE, nullptr);
    ClientServices::SetMessageHandler(SMSG_GROUP_CANCEL, Packet_SMSG_GROUP_CANCEL, nullptr);
    ClientServices::SetMessageHandler(SMSG_GROUP_DECLINE, Packet_SMSG_GROUP_DECLINE, nullptr);
    ClientServices::SetMessageHandler(SMSG_GROUP_UNINVITE, Packet_SMSG_GROUP_UNINVITE, nullptr);
    ClientServices::SetMessageHandler(SMSG_GROUP_SET_LEADER, Packet_SMSG_GROUP_SET_LEADER, nullptr);
    ClientServices::SetMessageHandler(SMSG_GROUP_DESTROYED, Packet_SMSG_GROUP_DESTROYED, nullptr);
    ClientServices::SetMessageHandler(SMSG_PARTY_COMMAND_RESULT, Packet_SMSG_PARTY_COMMAND_RESULT, nullptr);
    ClientServices::SetMessageHandler(SMSG_GROUP_LIST, Packet_SMSG_GROUP_LIST, nullptr);
    ClientServices::SetMessageHandler(SMSG_REAL_GROUP_UPDATE, Packet_SMSG_REAL_GROUP_UPDATE, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_GIVER_QUEST_LIST_MESSAGE, Packet_Group_12, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_GIVER_INVALID_QUEST, Packet_Group_12, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_GIVER_QUEST_DETAILS, Packet_Group_12, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_GIVER_REQUEST_ITEMS, Packet_Group_12, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_GIVER_OFFER_REWARD_MESSAGE, Packet_Group_12, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_GIVER_QUEST_COMPLETE, Packet_Group_12, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_GIVER_QUEST_FAILED, Packet_Group_12, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_GIVER_STATUS, Packet_Group_12, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_GIVER_STATUS_MULTIPLE, Packet_Group_12, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_LOG_FULL, Packet_Group_12, nullptr);
    ClientServices::SetMessageHandler(SMSG_TRAINER_LIST, Packet_Group_13, nullptr);
    ClientServices::SetMessageHandler(SMSG_TRAINER_BUY_FAILED, Packet_Group_13, nullptr);
    ClientServices::SetMessageHandler(SMSG_SET_PROFICIENCY, Packet_SMSG_SET_PROFICIENCY, nullptr);
    ClientServices::SetMessageHandler(SMSG_RESURRECT_REQUEST, Packet_SMSG_RESURRECT_REQUEST, nullptr);
    ClientServices::SetMessageHandler(SMSG_PLAYER_SKINNED, Packet_SMSG_PLAYER_SKINNED, nullptr);
    ClientServices::SetMessageHandler(SMSG_INSPECT_RESULTS_UPDATE, Packet_SMSG_INSPECT, nullptr);
    ClientServices::SetMessageHandler(SMSG_INSPECT_TALENT, Packet_SMSG_INSPECT_TALENT, nullptr);
    ClientServices::SetMessageHandler(SMSG_READ_ITEM_RESULT_OK, Packet_Group_14, nullptr);
    ClientServices::SetMessageHandler(SMSG_READ_ITEM_RESULT_FAILED, Packet_Group_14, nullptr);
    ClientServices::SetMessageHandler(SMSG_CANCEL_COMBAT, Packet_SMSG_CANCEL_COMBAT, nullptr);
    ClientServices::SetMessageHandler(SMSG_TAXI_NODE_STATUS, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_SHOW_TAXI_NODES, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_ACTIVATE_TAXI_REPLY, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_GUILD_INVITE, Packet_SMSG_GUILD_INVITE, nullptr);
    ClientServices::SetMessageHandler(SMSG_GUILD_DECLINE, Packet_SMSG_GUILD_DECLINE, nullptr);
    ClientServices::SetMessageHandler(SMSG_GUILD_INFO, Packet_SMSG_GUILD_INFO, nullptr);
    ClientServices::SetMessageHandler(SMSG_GUILD_EVENT, Packet_SMSG_GUILD_EVENT, nullptr);
    ClientServices::SetMessageHandler(SMSG_GUILD_COMMAND_RESULT, Packet_SMSG_GUILD_COMMAND_RESULT, nullptr);
    ClientServices::SetMessageHandler(MSG_SAVE_GUILD_EMBLEM, Packet_MSG_SAVE_GUILD_EMBLEM, nullptr);
    ClientServices::SetMessageHandler(MSG_TABARDVENDOR_ACTIVATE, Packet_MSG_TABARDVENDOR_ACTIVATE, nullptr);
    ClientServices::SetMessageHandler(SMSG_PETITION_SHOW_LIST, Packet_Group_15, nullptr);
    ClientServices::SetMessageHandler(SMSG_PETITION_SHOW_SIGNATURES, Packet_Group_15, nullptr);
    ClientServices::SetMessageHandler(SMSG_PETITION_SIGN_RESULTS, Packet_Group_15, nullptr);
    ClientServices::SetMessageHandler(MSG_PETITION_DECLINE, Packet_Group_15, nullptr);
    ClientServices::SetMessageHandler(SMSG_TURN_IN_PETITION_RESULT, Packet_Group_15, nullptr);
    ClientServices::SetMessageHandler(MSG_PETITION_RENAME, Packet_Group_15, nullptr);
    ClientServices::SetMessageHandler(SMSG_BIND_POINT_UPDATE, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_BINDZONEREPLY, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_EMOTE, Packet_SMSG_EMOTE, nullptr);
    ClientServices::SetMessageHandler(SMSG_PLAYER_BOUND, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_PLAYERBINDERROR, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_NEW_TAXI_PATH, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_PET_NAME_INVALID, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_EXPLORATION_EXPERIENCE, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_PARTY_MEMBER_STATS, Packet_HandlePartyMemberStats, nullptr);
    ClientServices::SetMessageHandler(SMSG_PARTY_MEMBER_STATS_FULL, Packet_HandlePartyMemberStats, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_UPDATE_FAILED, Packet_Group_17, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_UPDATE_FAILED_TIMER, Packet_Group_17, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_UPDATE_COMPLETE, Packet_Group_17, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_UPDATE_ADD_KILL, Packet_Group_17, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_UPDATE_ADD_PVP_CREDIT, Packet_Group_17, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_CONFIRM_ACCEPT, Packet_SMSG_QUEST_CONFIRM_ACCEPT, nullptr);
    ClientServices::SetMessageHandler(SMSG_SHOW_BANK, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_BUY_BANK_SLOT_RESULT, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_LEVEL_UP_INFO, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(MSG_MINIMAP_PING, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_TRIGGER_CINEMATIC, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_ITEM_TIME_UPDATE, Packet_Group_18, nullptr);
    ClientServices::SetMessageHandler(SMSG_ITEM_ENCHANT_TIME_UPDATE, Packet_Group_18, nullptr);
    ClientServices::SetMessageHandler(MSG_RANDOM_ROLL, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_FISH_NOT_HOOKED, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_FISH_ESCAPED, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_FORCEACTIONSHOW, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_GOD_MODE, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_PETGODMODE, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_IGNORE_REQUIREMENTS_CHEAT, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_IGNORE_DIMINISHING_RETURNS_CHEAT, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_CLEAR_FAR_SIGHT_IMMEDIATE, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_CHAT_WRONG_FACTION, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_CHAT_PLAYER_NOTFOUND, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_CHAT_RESTRICTED, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_CHAT_NOT_IN_PARTY, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_GM_TICKET_GET_SYSTEM_STATUS, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_SPIRIT_HEALER_CONFIRM, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(MSG_TALENT_WIPE_CONFIRM, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_BINDER_CONFIRM, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_SPELL_EXECUTE_LOG, Packet_SMSG_SPELLLOGEXECUTE, nullptr);
    ClientServices::SetMessageHandler(SMSG_SPELL_MISS_LOG, Packet_SMSG_SPELLLOGMISS, nullptr);
    ClientServices::SetMessageHandler(SMSG_SPELL_DAMAGE_SHIELD, Packet_SMSG_SPELLDAMAGESHIELD, nullptr);
    ClientServices::SetMessageHandler(SMSG_SPELL_INSTAKILL_LOG, Packet_SMSG_SPELLINSTAKILLLOG, nullptr);
    ClientServices::SetMessageHandler(SMSG_SPELL_NON_MELEE_DAMAGE_LOG, Packet_SMSG_SPELLNONMELEEDAMAGELOG, nullptr);
    ClientServices::SetMessageHandler(SMSG_SPELL_HEAL_LOG, Packet_SMSG_SPELLHEALLOG, nullptr);
    ClientServices::SetMessageHandler(SMSG_SPELL_ENERGIZE_LOG, Packet_SMSG_SPELLENERGIZELOG, nullptr);
    ClientServices::SetMessageHandler(SMSG_SPELL_DISPELL_LOG, Packet_Group_19, nullptr);
    ClientServices::SetMessageHandler(SMSG_SPELL_STEAL_LOG, Packet_Group_19, nullptr);
    ClientServices::SetMessageHandler(SMSG_SPELL_BREAK_LOG, Packet_Group_19, nullptr);
    ClientServices::SetMessageHandler(SMSG_RESURRECT_FAILED, Packet_SMSG_RESURRECT_FAILED, nullptr);
    ClientServices::SetMessageHandler(SMSG_SPELL_OR_DAMAGE_IMMUNE, Packet_SMSG_SPELLORDAMAGE_IMMUNE, nullptr);
    ClientServices::SetMessageHandler(MSG_QUEST_PUSH_RESULT, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_DAMAGE_CALC_LOG, Packet_SMSG_DAMAGE_CALC_LOG, nullptr);
    ClientServices::SetMessageHandler(SMSG_RAID_GROUP_ONLY, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_INSTANCE_LOCK_WARNING_QUERY, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_LOOT_START_ROLL, PH_LOOT_OPCODES, nullptr);
    ClientServices::SetMessageHandler(SMSG_LOOT_ALL_PASSED, PH_LOOT_OPCODES, nullptr);
    ClientServices::SetMessageHandler(SMSG_LOOT_ROLL_WON, PH_LOOT_OPCODES, nullptr);
    ClientServices::SetMessageHandler(SMSG_LOOT_ROLL, PH_LOOT_OPCODES, nullptr);
    ClientServices::SetMessageHandler(SMSG_LOOT_MASTER_LIST, PH_LOOT_OPCODES, nullptr);
    ClientServices::SetMessageHandler(SMSG_TEST_DROP_RATE_RESULT, PH_LOOT_OPCODES, nullptr);
    ClientServices::SetMessageHandler(SMSG_SUMMON_REQUEST, Packet_SMSG_SUMMON_REQUEST, nullptr);
    ClientServices::SetMessageHandler(SMSG_SUMMON_CANCEL, OnSummonCancel, nullptr);
    ClientServices::SetMessageHandler(SMSG_PLAY_TIME_WARNING, Packet_SMSG_PLAY_TIME_WARNING, nullptr);
    ClientServices::SetMessageHandler(SMSG_ARENA_TEAM_INVITE, Packet_SMSG_ARENA_TEAM_INVITE, nullptr);
    ClientServices::SetMessageHandler(SMSG_ARENA_TEAM_EVENT, Packet_SMSG_ARENA_TEAM_EVENT, nullptr);
    ClientServices::SetMessageHandler(SMSG_ARENA_TEAM_COMMAND_RESULT, Packet_SMSG_ARENA_TEAM_COMMAND_RESULT, nullptr);
    ClientServices::SetMessageHandler(SMSG_ARENA_ERROR, Packet_SMSG_ARENA_ERROR, nullptr);
    ClientServices::SetMessageHandler(SMSG_DEATH_RELEASE_LOC, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_FORCED_DEATH_UPDATE, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_TIME_SYNC_REQUEST, Packet_SMSG_TIME_SYNC_REQ, nullptr);
    ClientServices::SetMessageHandler(SMSG_CROSSED_INEBRIATION_THRESHOLD, Packet_SMSG_CROSSED_INEBRIATION_THRESHOLD, nullptr);
    ClientServices::SetMessageHandler(SMSG_COMPLAINT_RESULT, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_FEATURE_SYSTEM_STATUS, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_CALENDAR_COMMAND_RESULT, Packet_SMSG_CALENDAR_COMMAND_RESULT, nullptr);
    ClientServices::SetMessageHandler(SMSG_REPORT_PVP_AFK_RESULT, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_GROUP_ACTION_THROTTLED, Packet_SMSG_GROUPACTION_THROTTLED, nullptr);
    ClientServices::SetMessageHandler(SMSG_SEND_UNLEARN_SPELLS, Packet_SMSG_SEND_UNLEARN_SPELLS, nullptr);
    ClientServices::SetMessageHandler(SMSG_CONVERT_RUNE, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_RESYNC_RUNES, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_ADD_RUNE_POWER, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_BATTLEGROUND_INFO_THROTTLED, Packet_SMSG_BATTLEGROUND_INFO_THROTTLED, nullptr);
    ClientServices::SetMessageHandler(SMSG_UPDATE_TALENT_DATA, Packet_SMSG_TALENTS_INFO, nullptr);
    ClientServices::SetMessageHandler(SMSG_ARENA_TEAM_CHANGE_FAILED_QUEUED, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_POI_QUERY_RESPONSE, Packet_SMSG_QUEST_POI_QUERY_RESPONSE, nullptr);
    ClientServices::SetMessageHandler(SMSG_TOGGLE_XP_GAIN, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_DEBUG_SERVER_GEO, Packet_SMSG_DEBUG_SERVER_GEO, nullptr);
    ClientServices::SetMessageHandler(SMSG_QUEST_FORCE_REMOVED, Packet_SMSG_QUEST_FORCE_REMOVE, nullptr);
    ClientServices::SetMessageHandler(SMSG_CAMERA_SHAKE, Packet_Group_9, nullptr);
    ClientServices::SetMessageHandler(SMSG_SOCKET_GEMS, Packet_Group_18, nullptr);
    ClientServices::SetMessageHandler(SMSG_COMBAT_LOG_MULTIPLE, Packet_SMSG_COMBAT_LOG_MULTIPLE, nullptr);
}

static const UIErrors s_mountResultErrors[] = { ERR_MOUNT_INVALIDMOUNTEE, ERR_MOUNT_TOOFARAWAY, ERR_MOUNT_ALREADYMOUNTED, ERR_MOUNT_NOTMOUNTABLE, ERR_MOUNT_NOTYOURPET, ERR_MOUNT_OTHER, ERR_MOUNT_LOOTING, ERR_MOUNT_RACECANTMOUNT, ERR_MOUNT_SHAPESHIFTED, ERR_MOUNT_FORCEDDISMOUNT, ERR_MAX_VALUE };

static const UIErrors s_dismountResultErrors[] = { ERR_DISMOUNT_NOPET, ERR_DISMOUNT_NOTMOUNTED, ERR_DISMOUNT_NOTYOURPET, ERR_MAX_VALUE };

// SMSG_REPORT_PVP_AFK_RESULT results the client acts on, named after the text each one prints.
enum PVP_REPORT_AFK_RESULT : uint8_t {
    PVP_REPORT_AFK_SYSTEM_ENABLED = 5,
    PVP_REPORT_AFK_SYSTEM_DISABLED = 6,
};

static const UIErrors s_buyBankSlotErrors[] = { ERR_BANKSLOT_FAILED_TOO_MANY, ERR_BANKSLOT_INSUFFICIENT_FUNDS, ERR_BANKSLOT_NOTBANKER };

static void __stdcall DisplayMountResult(uint32_t result) {
    if (result < 11) {
        CGGameUI::DisplayError(s_mountResultErrors[result]);
    }
}

static void __stdcall DisplayDismountResult(uint32_t result) {
    if (result < 4) {
        CGGameUI::DisplayError(s_dismountResultErrors[result]);
    }
}

static void RandomRollNameQueryCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    uint32_t* roll = static_cast<uint32_t*>(param);

    if (!roll) {
        SErrDisplayAppFatalMessage("", "", 0);
    }

    if (success) {
        WOWGUID requester = WOWGUID();
        NameCache* name = g_nameDBCache.GetRecord(guid.m_guid, requester, nullptr, nullptr, false);

        if (name) {
            char text[3000];
            SStrPrintf(text, sizeof(text), FrameScript_GetFormat("RANDOM_ROLL_RESULT", -1, GENDER_NOT_APPLICABLE), name->m_name, roll[2], roll[0], roll[1]);
            CGChat::AddChatMessage(text, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
        }
    }

    operator delete(roll);
}

int32_t Packet_Group_9(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT_FATAL(msg);

    switch (msgId) {
        case SMSG_FORCEACTIONSHOW: {
            uint32_t unknown1;
            uint32_t unknown2;
            msg->Get(unknown1);
            msg->Get(unknown2);
            return 1;
        }

        case SMSG_PETGODMODE: {
            uint8_t enabled = 0;
            msg->Get(enabled);
            ConsoleWrite(enabled ? "Pet Godmode enabled" : "Pet Godmode disabled", DEFAULT_COLOR);
            return 1;
        }

        case SMSG_GOD_MODE: {
            uint8_t enabled = 0;
            msg->Get(enabled);
            ConsoleWrite(enabled ? "Godmode enabled" : "Godmode disabled", DEFAULT_COLOR);
            return 1;
        }

        case SMSG_TRIGGER_CINEMATIC: {
            uint32_t cinematic;
            msg->Get(cinematic);

            if (ClientServices::Connection()->m_inGame) {
                CGGameUI::StartCinematic(cinematic);
            } else {
                Players::s_pendingMovie = cinematic;
            }

            return 1;
        }

        case SMSG_INVENTORY_CHANGE_FAILURE: {
            uint8_t result = BAG_OK;
            msg->Get(result);

            if (!result) {
                return 1;
            }

            UIErrors error = static_cast<UIErrors>(GetDisplayErrorByInventoryError(result));
            WOWGUID item;
            WOWGUID item2;
            uint8_t bag;
            msg->Get(item.m_guid);
            msg->Get(item2.m_guid);
            msg->Get(bag);
            Player player = ClntObjMgrGetActivePlayerObj();

            switch (result) {
                case BAG_CANT_EQUIP_LEVEL_I:
                case BAG_PURCHASE_LEVEL_TOO_LOW: {
                    uint32_t requiredLevel = 0;
                    msg->Get(requiredLevel);
                    CGGameUI::DisplayError(error, requiredLevel);
                    break;
                }

                case BAG_WRONG_BAG_TYPE_2: {
                    Player activePlayer = ClntObjMgrGetActivePlayerObj();

                    if (!activePlayer || !Players::ReportBagItemSubtypeMismatch(activePlayer, bag)) {
                        CGGameUI::DisplayError(error);
                    }

                    break;
                }

                case BAG_AUTOEQUIP_BIND_CONFIRM: {
                    uint64_t srcContainer = 0;
                    uint32_t srcSlot = 0;
                    uint64_t dstContainer = 0;
                    msg->Get(srcContainer);
                    msg->Get(srcSlot);
                    msg->Get(dstContainer);

                    if (player) {
                        Players::ServerBindConfirm(item, srcContainer, srcSlot, dstContainer, bag);
                    }

                    break;
                }

                case BAG_ITEM_MAX_LIMIT_CATEGORY_COUNT_EXCEEDED_IS:
                case BAG_ITEM_MAX_LIMIT_CATEGORY_SOCKETED_EXCEEDED_IS:
                case BAG_ITEM_MAX_LIMIT_CATEGORY_EQUIPPED_EXCEEDED_IS: {
                    uint32_t category = 0;
                    msg->Get(category);
                    ItemLimitCategoryRec* rec = g_itemLimitCategoryDB.GetRecord(category);

                    // A category the client does not know has no text to show.
                    if (rec) {
                        CGGameUI::DisplayError(error, rec->m_quantity, rec->m_name);
                    }

                    break;
                }

                default:
                    CGGameUI::DisplayError(error);
                    break;
            }

            if (item) {
                if (player) {
                    if (item == player.State().m_looting.m_lootTarget) {
                        CGGameUI::CloseLoot(true, false, false);
                        Units::UpdateBaseAnimation(player, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
                    }

                    Spell_C_CancelSpellByCaster(item);
                }

                CGGameUI::UnlockItem(item);
            }

            if (item2) {
                CGGameUI::UnlockItem(item2);
            }

            if (CGLootInfo::m_lootObj && player && player.State().m_looting.m_autoLoot) {
                FrameScript_SignalEvent(SCRIPT_EVENT_LOOT_OPENED, "%d", 1);
            }

            return 1;
        }

        case SMSG_OPEN_CONTAINER: {
            WOWGUID guid;
            msg->Get(guid.m_guid);
            CGContainerInfo::OpenContainer(guid);
            return 1;
        }

        case SMSG_INSTANCE_LOCK_WARNING_QUERY: {
            uint32_t lockTime = 0;
            msg->Get(lockTime);
            uint32_t completedMask = 0;
            msg->Get(completedMask);
            uint8_t extending = 0;
            msg->Get(extending);
            CGGameUI::SetInstanceLockTime(lockTime, completedMask, extending);
            return 1;
        }

        case SMSG_BIND_POINT_UPDATE:
            Players::SaveBindPoint(msg);
            return 1;

        case SMSG_BINDZONEREPLY: {
            uint32_t unknown1;
            uint32_t unknown2;
            msg->Get(unknown1);
            msg->Get(unknown2);
            return 1;
        }

        case SMSG_PLAYER_BOUND: {
            WOWGUID binder;
            uint32_t areaId;
            msg->Get(binder.m_guid);
            msg->Get(areaId);
            Players::s_lastBinderGuid = binder;
            SI2::PlaySoundKit(SOUND_ENTRY_ID_DEATHBIND, nullptr, nullptr, nullptr, 0, nullptr, 1, 0);
            AreaTableRec* area = g_areaTableDB.GetRecord(areaId);

            if (area) {
                CGGameUI::DisplayError(ERR_DEATHBIND_SUCCESS_S, area->m_AreaName_lang);
            }

            return 1;
        }

        case SMSG_ITEM_PUSH_RESULT: {
            WOWGUID guid;
            uint32_t received;
            uint32_t created;
            uint32_t showInChat;
            uint8_t bag;
            uint32_t slot;
            uint32_t itemId;
            uint32_t suffixFactor;
            uint32_t randomPropertyId;
            uint32_t count;
            uint32_t totalCount;
            msg->Get(guid.m_guid);
            msg->Get(received);
            msg->Get(created);
            msg->Get(showInChat);
            msg->Get(bag);
            msg->Get(slot);
            msg->Get(itemId);
            msg->Get(suffixFactor);
            msg->Get(randomPropertyId);
            msg->Get(count);
            msg->Get(totalCount);
            OnItemPushResult(guid, bag, slot, itemId, suffixFactor, randomPropertyId, received, created, showInChat, count);
            Player player = Player::Find(guid);

            if (player) {
                Players::CheckForQuestItemLoot(player, itemId, count, totalCount);
            }

            return 1;
        }

        case SMSG_MOUNT_RESULT:
            if (ClntObjMgrGetActivePlayerObj()) {
                uint32_t result = 0;
                msg->Get(result);
                DisplayMountResult(result);
            }

            return 1;

        case SMSG_DISMOUNT_RESULT:
            if (ClntObjMgrGetActivePlayerObj()) {
                uint32_t result = 0;
                msg->Get(result);
                DisplayDismountResult(result);
            }

            return 1;

        case SMSG_PET_NAME_INVALID: {
            uint32_t error;
            msg->Get(error);
            CGGameUI::DisplayNameError(static_cast<VALIDATE_NAME_RESULT>(error));
            char name[80];
            msg->GetString(name, sizeof(name));
            uint8_t declined;
            msg->Get(declined);

            if (declined) {
                char declensions[NUM_DECLENSIONS][96];

                for (uint32_t i = 0; i < NUM_DECLENSIONS; i++) {
                    msg->GetString(declensions[i], sizeof(declensions[i]));
                }

                FrameScript_SignalEvent(SCRIPT_EVENT_PET_FORCE_NAME_DECLENSION, "%s%s%s%s%s%s", name, declensions[0], declensions[1], declensions[2], declensions[3], declensions[4]);
            }

            return 1;
        }

        case SMSG_SHOW_TAXI_NODES:
            if (ClntObjMgrGetActivePlayerObj()) {
                Players::ShowTaxiNodes(msg);
            }

            return 1;

        case SMSG_TAXI_NODE_STATUS:
            if (ClntObjMgrGetActivePlayerObj()) {
                Players::OnTaxiNodeStatus(msg);
            }

            return 1;

        case SMSG_ACTIVATE_TAXI_REPLY:
            if (ClntObjMgrGetActivePlayerObj()) {
                uint32_t reply = 0;
                msg->Get(reply);
                Players::HandleActivateTaxiReply(reply);
            }

            return 1;

        case SMSG_NEW_TAXI_PATH:
            CGGameUI::DisplayError(ERR_NEWTAXIPATH);
            CGGossipInfo::SetGossip(WOWGUID());
            return 1;

        case SMSG_PLAYERBINDERROR:
            CGGameUI::DisplayError(ERR_DEATHBINDALREADYBOUND);
            return 1;

        case SMSG_SHOW_BANK: {
            WOWGUID banker;
            msg->Get(banker.m_guid);
            CGBankInfo::SetBanker(banker);
            return 1;
        }

        case SMSG_BUY_BANK_SLOT_RESULT: {
            uint32_t result;
            msg->Get(result);

            if (result < 3) {
                CGGameUI::DisplayError(s_buyBankSlotErrors[result]);
            }

            return 1;
        }

        case SMSG_FISH_NOT_HOOKED:
            CGGameUI::DisplayError(ERR_FISH_NOT_HOOKED);
            return 1;

        case SMSG_FISH_ESCAPED:
            CGGameUI::DisplayError(ERR_FISH_ESCAPED);
            return 1;

        case SMSG_LEVEL_UP_INFO: {
            uint32_t level;
            uint32_t health;
            uint32_t power[NUM_POWER_TYPES];
            uint32_t stats[5];
            msg->Get(level);
            msg->Get(health);

            for (uint32_t i = 0; i < NUM_POWER_TYPES; i++) {
                msg->Get(power[i]);
            }

            for (uint32_t i = 0; i < 5; i++) {
                msg->Get(stats[i]);
            }

            if (!ClntObjMgrGetActivePlayerObj()) {
                return 1;
            }

            int32_t talentPoints = level >= 10;

            if (level >= 2) {
                CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_LEVEL_UP);
            }

            if (level >= 4) {
                CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_SKILLS);
            }

            if (level >= 6) {
                CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_CHATTING);
            }

            if (level >= 7) {
                CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_FRIENDS);
                CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_PROFESSIONS);
            }

            if (level >= 8) {
                CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_JUMPING);
            }

            if (level >= 10) {
                CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_TALENTS);
            }

            if (level >= 12) {
                CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_GROUPS);
            }

            if (level >= 15) {
                CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_DUNGEON_FINDER);
            }

            FrameScript_SignalEvent(SCRIPT_EVENT_PLAYER_LEVEL_UP, "%d%d%d%d%d%d%d%d%d", level, health, power[0], talentPoints, stats[0], stats[1], stats[2], stats[3], stats[4]);
            return 1;
        }

        case MSG_MINIMAP_PING: {
            WOWGUID guid;
            C2Vector position(0.0f, 0.0f);
            msg->Get(guid.m_guid);
            msg->Get(position.x);
            msg->Get(position.y);
            CGMinimapFrame::SetPingPosition(guid, position);
            return 1;
        }

        case SMSG_EXPLORATION_EXPERIENCE: {
            uint32_t areaId;
            int32_t experience;
            msg->Get(areaId);
            msg->Get(reinterpret_cast<uint32_t&>(experience));
            AreaTableRec* area = g_areaTableDB.GetRecord(areaId);

            if (!area) {
                return 1;
            }

            CGGameUI::DisplayError(ERR_ZONE_EXPLORED, area->m_AreaName_lang);
            Player player = ClntObjMgrGetActivePlayerObj();

            if (experience > 0) {
                if (!player) {
                    return 1;
                }

                if (!(player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_NO_XP_GAIN)) {
                    CGGameUI::DisplayError(ERR_ZONE_EXPLORED_XP, area->m_AreaName_lang, experience);
                }
            }

            if (!player) {
                return 1;
            }

            ChrRacesRec* race = g_chrRacesDB.GetRecord(player.Fields().raceID);

            if (race && race->m_explorationSoundID) {
                SI2::PlaySoundKit(race->m_explorationSoundID, nullptr, nullptr, nullptr, 0, nullptr, 1, 0);
            }

            return 1;
        }

        case MSG_RANDOM_ROLL: {
            uint32_t* roll = static_cast<uint32_t*>(SMemAlloc(3 * sizeof(uint32_t), __FILE__, __LINE__, 0));
            msg->Get(roll[0]);
            msg->Get(roll[1]);
            msg->Get(roll[2]);
            WOWGUID guid;
            msg->Get(guid.m_guid);

            if (!FriendList::s_friendList || !FriendList::s_friendList->IsIgnored(guid, true)) {
                NameCache* name = g_nameDBCache.GetRecord(guid.m_guid, guid, RandomRollNameQueryCallback, roll, false);

                if (!name) {
                    return 1;
                }

                char text[3000];
                SStrPrintf(text, sizeof(text), FrameScript_GetFormat("RANDOM_ROLL_RESULT", -1, GENDER_NOT_APPLICABLE), name->m_name, roll[2], roll[0], roll[1]);
                CGChat::AddChatMessage(text, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
            }

            operator delete(roll);
            return 1;
        }

        case SMSG_CLEAR_FAR_SIGHT_IMMEDIATE: {
            Player player = ClntObjMgrGetActivePlayerObj();

            if (player) {
                Players::ClearFarSight(player);
            }

            return 1;
        }

        case SMSG_CHAT_WRONG_FACTION:
            CGGameUI::DisplayError(ERR_CHAT_WRONG_FACTION);
            return 1;

        case SMSG_GM_TICKET_GET_SYSTEM_STATUS: {
            uint32_t status;
            msg->Get(status);
            FrameScript_SignalEvent(SCRIPT_EVENT_UPDATE_GM_STATUS, "%d", status);
            return 1;
        }

        case SMSG_SPIRIT_HEALER_CONFIRM: {
            WOWGUID guid;
            msg->Get(guid.m_guid);
            Player player = ClntObjMgrGetActivePlayerObj();

            if (player) {
                Players::TalkToSpiritHealer(player, guid);
            }

            return 1;
        }

        case MSG_QUEST_PUSH_RESULT: {
            WOWGUID guid;
            uint8_t result;
            msg->Get(guid.m_guid);
            msg->Get(result);
            WOWGUID requester = WOWGUID();
            NameCache* name = g_nameDBCache.GetRecord(guid.m_guid, requester, nullptr, nullptr, false);

            if (!name) {
                return 1;
            }

            switch (result) {
                case Players::QUEST_PUSH_RESULT::QP_RESULT_UI_SUCCESS:
                    CGGameUI::DisplayError(ERR_QUEST_PUSH_SUCCESS_S, name->m_name);
                    break;

                case Players::QUEST_PUSH_RESULT::QP_RESULT_UI_INVALID:
                    CGGameUI::DisplayError(ERR_QUEST_PUSH_INVALID_S, name->m_name);
                    break;

                case Players::QUEST_PUSH_RESULT::QP_RESULT_UI_ACCEPTED:
                    CGGameUI::DisplayError(ERR_QUEST_PUSH_ACCEPTED_S, name->m_name);
                    break;

                case Players::QUEST_PUSH_RESULT::QP_RESULT_UI_DECLINED:
                    CGGameUI::DisplayError(ERR_QUEST_PUSH_DECLINED_S, name->m_name);
                    break;

                case Players::QUEST_PUSH_RESULT::QP_RESULT_UI_BUSY:
                    CGGameUI::DisplayError(ERR_QUEST_PUSH_BUSY_S, name->m_name);
                    break;

                case Players::QUEST_PUSH_RESULT::QP_RESULT_UI_LOG_FULL:
                    CGGameUI::DisplayError(ERR_QUEST_PUSH_LOG_FULL_S, name->m_name);
                    break;

                case Players::QUEST_PUSH_RESULT::QP_RESULT_UI_ON_QUEST:
                    CGGameUI::DisplayError(ERR_QUEST_PUSH_ONQUEST_S, name->m_name);
                    break;

                case Players::QUEST_PUSH_RESULT::QP_RESULT_UI_ALREADY_DONE:
                    CGGameUI::DisplayError(ERR_QUEST_PUSH_ALREADY_DONE_S, name->m_name);
                    break;

                case Players::QUEST_PUSH_RESULT::QP_RESULT_UI_NOT_DAILY:
                    CGGameUI::DisplayError(ERR_QUEST_PUSH_NOT_DAILY_S, name->m_name);
                    break;

                case Players::QUEST_PUSH_RESULT::QP_RESULT_UI_TIMER_EXPIRED:
                    CGGameUI::DisplayError(ERR_QUEST_PUSH_TIMER_EXPIRED_S, name->m_name);
                    break;

                case Players::QUEST_PUSH_RESULT::QP_RESULT_UI_NOT_IN_PARTY:
                    CGGameUI::DisplayError(ERR_QUEST_PUSH_NOT_IN_PARTY_S, name->m_name);
                    break;

                case Players::QUEST_PUSH_RESULT::QP_RESULT_UI_DIFFERENT_SERVER_DAILY:
                    CGGameUI::DisplayError(ERR_QUEST_PUSH_DIFFERENT_SERVER_DAILY_S, name->m_name);
                    break;
            }

            return 1;
        }

        case SMSG_RAID_GROUP_ONLY: {
            uint32_t bootTime;
            uint32_t reason = 0;
            msg->Get(bootTime);
            msg->Get(reason);

            if (!bootTime) {
                switch (reason) {
                    case Players::RAID_GROUP_ONLY_REASON::RG_REASON_UI_LOW_LEVEL:
                        CGGameUI::DisplayError(ERR_RAID_GROUP_LOWLEVEL);
                        break;

                    case Players::RAID_GROUP_ONLY_REASON::RG_REASON_UI_RAID_GROUP_ONLY:
                        CGGameUI::DisplayError(ERR_RAID_GROUP_ONLY);
                        break;

                    case Players::RAID_GROUP_ONLY_REASON::RG_REASON_UI_GROUP_FULL:
                        CGGameUI::DisplayError(ERR_RAID_GROUP_FULL);
                        break;

                    case Players::RAID_GROUP_ONLY_REASON::RG_REASON_UI_REQUIREMENTS_UNMATCH:
                        CGGameUI::DisplayError(ERR_RAID_GROUP_REQUIREMENTS_UNMATCH);
                        break;
                }
            }

            CGGameUI::SetInstanceBootTime(bootTime);
            return 1;
        }

        case SMSG_CHAT_NOT_IN_PARTY: {
            uint32_t type;
            msg->Get(type);

            if (type == CHAT_MSG_PARTY || type == CHAT_MSG_PARTY_LEADER) {
                CGGameUI::DisplayError(ERR_NOT_IN_GROUP);
            } else if (type == CHAT_MSG_RAID || type == CHAT_MSG_RAID_LEADER || type == CHAT_MSG_RAID_WARNING) {
                CGGameUI::DisplayError(ERR_NOT_IN_RAID);
            }

            return 1;
        }

        case SMSG_CHAT_PLAYER_NOTFOUND: {
            char name[305];
            msg->GetString(name, sizeof(name));
            CGGameUI::DisplayError(ERR_CHAT_PLAYER_NOT_FOUND_S, name);
            CGAutoCompleteName::RemoveFlagsByName(name, AUTOCOMPLETE_FLAG_ONLINE, true, false);
            return 1;
        }

        case MSG_TALENT_WIPE_CONFIRM: {
            WOWGUID guid;
            uint32_t cost;
            msg->Get(guid.m_guid);
            msg->Get(cost);

            if (guid) {
                Player player = ClntObjMgrGetActivePlayerObj();

                if (player) {
                    Players::TalkToTalentMaster(player, guid, cost);
                }
            } else {
                CGGameUI::DisplayError(ERR_TALENT_WIPE_ERROR);
            }

            return 1;
        }

        case SMSG_BINDER_CONFIRM: {
            WOWGUID guid;
            msg->Get(guid.m_guid);
            Player player = ClntObjMgrGetActivePlayerObj();

            if (player) {
                Players::TalkToBinder(player, guid);
            }

            return 1;
        }

        case SMSG_CHAT_RESTRICTED: {
            CHAT_RESTRICTION_TYPE type;
            msg->Get(reinterpret_cast<uint8_t&>(type));

            switch (type) {
                case CHAT_RESTRICTION_RESTRICTED:
                    CGGameUI::DisplayError(ERR_CHAT_RESTRICTED);
                    break;

                case CHAT_RESTRICTION_THROTTLED:
                    CGGameUI::DisplayError(ERR_CHAT_THROTTLED);
                    break;

                case CHAT_RESTRICTION_SQUELCHED:
                    CGGameUI::DisplayError(ERR_USER_SQUELCHED);
                    break;

                case CHAT_RESTRICTION_YELL_RESTRICTED:
                    CGGameUI::DisplayError(ERR_YELL_RESTRICTED);
                    break;
            }

            return 1;
        }

        case SMSG_CHAT_PLAYER_AMBIGUOUS: {
            char name[305];
            msg->GetString(name, sizeof(name));
            CGGameUI::DisplayError(ERR_CHAT_PLAYER_AMBIGUOUS_S, name);
            return 1;
        }

        case SMSG_DEATH_RELEASE_LOC: {
            int32_t mapId;
            C3Vector position(0.0f, 0.0f, 0.0f);
            Player player = ClntObjMgrGetActivePlayerObj();
            msg->Get(reinterpret_cast<uint32_t&>(mapId));
            msg->Get(position.x);
            msg->Get(position.y);
            msg->Get(position.z);

            if (!player || (player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_GHOST)) {
                position = C3Vector(0.0f, 0.0f, 0.0f);
                CGGameUI::SetDeathReleaseLocation(-1, position);
            } else {
                CGGameUI::SetDeathReleaseLocation(mapId, position);
            }

            return 1;
        }

        case SMSG_FORCED_DEATH_UPDATE: {
            Player player = ClntObjMgrGetActivePlayerObj();

            // Without a character there is nothing to update: the packet is dropped.
            if (!player) {
                return 1;
            }

            Players::UpdateRepopTimer(player);
            CGGameUI::UpdateActivePlayer();
            return 1;
        }

        case SMSG_COMPLAINT_RESULT: {
            uint8_t result;
            uint8_t reason;
            msg->Get(result);
            msg->Get(reason);

            if (result == 1) {
                CGChat::m_complaintsSystemStatus = 0;
            }

            if (reason == 12) {
                CGCalendar::CalendarError("COMPLAINT_ADDED", 0);
                return 1;
            }

            CGChat::AddChatMessage(FrameScript_GetText("COMPLAINT_ADDED", -1, GENDER_NOT_APPLICABLE), CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
            return 1;
        }

        case SMSG_FEATURE_SYSTEM_STATUS: {
            uint8_t status;
            msg->Get(status);
            CGChat::m_complaintsSystemStatus = status;
            msg->Get(status);
            return 1;
        }

        case SMSG_REPORT_PVP_AFK_RESULT: {
            uint8_t result;
            uint8_t unknown1;
            uint8_t unknown2;
            WOWGUID guid;
            msg->Get(result);
            msg->Get(unknown1);
            msg->Get(unknown2);
            msg->Get(guid.m_guid);
            const char* text;

            if (result == PVP_REPORT_AFK_SYSTEM_ENABLED) {
                if (g_enablePVPNotifyAFKCVar->m_intValue) {
                    return 1;
                }

                g_enablePVPNotifyAFKCVar->Set(1, true, false, false, true);
                text = FrameScript_GetText("PVP_REPORT_AFK_SYSTEM_ENABLED", -1, GENDER_NOT_APPLICABLE);
            } else {
                if (result != PVP_REPORT_AFK_SYSTEM_DISABLED || !g_enablePVPNotifyAFKCVar->m_intValue) {
                    return 1;
                }

                g_enablePVPNotifyAFKCVar->Set(0, true, false, false, true);
                text = FrameScript_GetText("PVP_REPORT_AFK_SYSTEM_DISABLED", -1, GENDER_NOT_APPLICABLE);
            }

            CGChat::AddChatMessage(text, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
            return 1;
        }

        case SMSG_CONVERT_RUNE: {
            uint8_t rune;
            uint8_t type;
            msg->Get(rune);
            msg->Get(type);
            CGRuneInfo::ConvertRune(rune, type);
            return 1;
        }

        case SMSG_RESYNC_RUNES:
            CGRuneInfo::ResyncRunes(msg);
            return 1;

        case SMSG_ADD_RUNE_POWER:
            CGRuneInfo::AddRunePower(msg);
            return 1;

        case SMSG_ARENA_TEAM_CHANGE_FAILED_QUEUED: {
            uint32_t failed = 0;
            msg->Get(failed);

            if (failed) {
                CGGameUI::DisplayError(ERR_ARENA_TEAM_CHANGE_FAILED_QUEUED);
            }

            return 1;
        }

        case SMSG_TOGGLE_XP_GAIN: {
            uint8_t enabled = 0;
            msg->Get(enabled);
            ConsoleWrite(enabled ? "XP Gain Enabled" : "XP Gain Disabled", DEFAULT_COLOR);
            return 1;
        }

        case SMSG_CAMERA_SHAKE: {
            uint32_t shakeId;
            uint32_t soundId;
            msg->Get(shakeId);
            msg->Get(soundId);
            Player player = ClntObjMgrGetActivePlayerObj();

            // Without a character or a camera there is nothing to shake: the packet is dropped.
            if (!player || !CGWorldFrame::GetActiveCamera()) {
                return 1;
            }

            C3Vector position = player->GetPosition();
            SpellEffectCameraShakesRec* rec = g_spellEffectCameraShakesDB.GetRecord(shakeId);

            if (rec) {
                for (uint32_t i = 0; i < 3; i++) {
                    CGWorldFrame::GetActiveCamera()->AddShakeById(rec->m_CameraShake[i], &position);
                }
            }

            if (soundId) {
                SI2::PlaySoundKit(soundId, &position, nullptr, nullptr, 0, nullptr, 1, 0);
            }

            return 1;
        }

        default:
            return 0;
    }
}

void Players::PlayerShutdownMessageHandlers() {
    ClientServices::ClearMessageHandler(SMSG_MOUNT_RESULT);
    ClientServices::ClearMessageHandler(SMSG_DISMOUNT_RESULT);
    ClientServices::ClearMessageHandler(SMSG_INVENTORY_CHANGE_FAILURE);
    ClientServices::ClearMessageHandler(SMSG_OPEN_CONTAINER);
    ClientServices::ClearMessageHandler(SMSG_ITEM_PUSH_RESULT);
    ClientServices::ClearMessageHandler(SMSG_VENDOR_INVENTORY);
    ClientServices::ClearMessageHandler(SMSG_BUY_FAILED);
    ClientServices::ClearMessageHandler(SMSG_BUY_SUCCEEDED);
    ClientServices::ClearMessageHandler(SMSG_SELL_ITEM);
    ClientServices::ClearMessageHandler(SMSG_ITEM_REFUND_INFO_RESPONSE);
    ClientServices::ClearMessageHandler(SMSG_ITEM_PURCHASE_REFUND_RESULT);
    ClientServices::ClearMessageHandler(SMSG_LOOT_RESPONSE);
    ClientServices::ClearMessageHandler(SMSG_LOOT_RELEASE);
    ClientServices::ClearMessageHandler(SMSG_LOOT_REMOVED);
    ClientServices::ClearMessageHandler(SMSG_LOOT_SLOT_CHANGED);
    ClientServices::ClearMessageHandler(SMSG_LOOT_MONEY_NOTIFY);
    ClientServices::ClearMessageHandler(SMSG_LOOT_ITEM_NOTIFY);
    ClientServices::ClearMessageHandler(SMSG_LOOT_CLEAR_MONEY);
    ClientServices::ClearMessageHandler(SMSG_LEARNED_SPELL);
    ClientServices::ClearMessageHandler(SMSG_UNLEARNED_SPELLS);
    ClientServices::ClearMessageHandler(SMSG_SUPERCEDED_SPELLS);
    ClientServices::ClearMessageHandler(SMSG_SEND_KNOWN_SPELLS);
    ClientServices::ClearMessageHandler(SMSG_UPDATE_ACTION_BUTTONS);
    ClientServices::ClearMessageHandler(SMSG_GROUP_INVITE);
    ClientServices::ClearMessageHandler(SMSG_GROUP_CANCEL);
    ClientServices::ClearMessageHandler(SMSG_GROUP_DECLINE);
    ClientServices::ClearMessageHandler(SMSG_GROUP_UNINVITE);
    ClientServices::ClearMessageHandler(SMSG_GROUP_SET_LEADER);
    ClientServices::ClearMessageHandler(SMSG_GROUP_DESTROYED);
    ClientServices::ClearMessageHandler(SMSG_PARTY_COMMAND_RESULT);
    ClientServices::ClearMessageHandler(SMSG_GROUP_LIST);
    ClientServices::ClearMessageHandler(SMSG_REAL_GROUP_UPDATE);
    ClientServices::ClearMessageHandler(SMSG_QUEST_GIVER_QUEST_LIST_MESSAGE);
    ClientServices::ClearMessageHandler(SMSG_QUEST_GIVER_INVALID_QUEST);
    ClientServices::ClearMessageHandler(SMSG_QUEST_GIVER_QUEST_DETAILS);
    ClientServices::ClearMessageHandler(SMSG_QUEST_GIVER_REQUEST_ITEMS);
    ClientServices::ClearMessageHandler(SMSG_QUEST_GIVER_OFFER_REWARD_MESSAGE);
    ClientServices::ClearMessageHandler(SMSG_QUEST_GIVER_QUEST_COMPLETE);
    ClientServices::ClearMessageHandler(SMSG_QUEST_GIVER_QUEST_FAILED);
    ClientServices::ClearMessageHandler(SMSG_QUEST_GIVER_STATUS);
    ClientServices::ClearMessageHandler(SMSG_QUEST_GIVER_STATUS_MULTIPLE);
    ClientServices::ClearMessageHandler(SMSG_QUEST_LOG_FULL);
    ClientServices::ClearMessageHandler(SMSG_TRAINER_LIST);
    ClientServices::ClearMessageHandler(SMSG_TRAINER_BUY_FAILED);
    ClientServices::ClearMessageHandler(SMSG_SET_PROFICIENCY);
    ClientServices::ClearMessageHandler(SMSG_RESURRECT_REQUEST);
    ClientServices::ClearMessageHandler(SMSG_PLAYER_SKINNED);
    ClientServices::ClearMessageHandler(SMSG_INSPECT_RESULTS_UPDATE);
    ClientServices::ClearMessageHandler(SMSG_INSPECT_TALENT);
    ClientServices::ClearMessageHandler(SMSG_READ_ITEM_RESULT_OK);
    ClientServices::ClearMessageHandler(SMSG_READ_ITEM_RESULT_FAILED);
    ClientServices::ClearMessageHandler(SMSG_CANCEL_COMBAT);
    ClientServices::ClearMessageHandler(SMSG_TAXI_NODE_STATUS);
    ClientServices::ClearMessageHandler(SMSG_SHOW_TAXI_NODES);
    ClientServices::ClearMessageHandler(SMSG_ACTIVATE_TAXI_REPLY);
    ClientServices::ClearMessageHandler(SMSG_GUILD_INVITE);
    ClientServices::ClearMessageHandler(SMSG_GUILD_DECLINE);
    ClientServices::ClearMessageHandler(SMSG_GUILD_INFO);
    ClientServices::ClearMessageHandler(SMSG_GUILD_EVENT);
    ClientServices::ClearMessageHandler(SMSG_GUILD_COMMAND_RESULT);
    ClientServices::ClearMessageHandler(MSG_SAVE_GUILD_EMBLEM);
    ClientServices::ClearMessageHandler(MSG_TABARDVENDOR_ACTIVATE);
    ClientServices::ClearMessageHandler(SMSG_PETITION_SHOW_LIST);
    ClientServices::ClearMessageHandler(SMSG_PETITION_SHOW_SIGNATURES);
    ClientServices::ClearMessageHandler(SMSG_PETITION_SIGN_RESULTS);
    ClientServices::ClearMessageHandler(MSG_PETITION_DECLINE);
    ClientServices::ClearMessageHandler(SMSG_TURN_IN_PETITION_RESULT);
    ClientServices::ClearMessageHandler(MSG_PETITION_RENAME);
    ClientServices::ClearMessageHandler(SMSG_BIND_POINT_UPDATE);
    ClientServices::ClearMessageHandler(SMSG_BINDZONEREPLY);
    ClientServices::ClearMessageHandler(SMSG_EMOTE);
    ClientServices::ClearMessageHandler(SMSG_PLAYER_BOUND);
    ClientServices::ClearMessageHandler(SMSG_PLAYERBINDERROR);
    ClientServices::ClearMessageHandler(SMSG_NEW_TAXI_PATH);
    ClientServices::ClearMessageHandler(SMSG_PET_NAME_INVALID);
    ClientServices::ClearMessageHandler(SMSG_EXPLORATION_EXPERIENCE);
    ClientServices::ClearMessageHandler(SMSG_PARTY_MEMBER_STATS);
    ClientServices::ClearMessageHandler(SMSG_PARTY_MEMBER_STATS_FULL);
    ClientServices::ClearMessageHandler(SMSG_QUEST_UPDATE_FAILED);
    ClientServices::ClearMessageHandler(SMSG_QUEST_UPDATE_FAILED_TIMER);
    ClientServices::ClearMessageHandler(SMSG_QUEST_UPDATE_COMPLETE);
    ClientServices::ClearMessageHandler(SMSG_QUEST_UPDATE_ADD_KILL);
    ClientServices::ClearMessageHandler(SMSG_QUEST_UPDATE_ADD_PVP_CREDIT);
    ClientServices::ClearMessageHandler(SMSG_QUEST_CONFIRM_ACCEPT);
    ClientServices::ClearMessageHandler(SMSG_SHOW_BANK);
    ClientServices::ClearMessageHandler(SMSG_BUY_BANK_SLOT_RESULT);
    ClientServices::ClearMessageHandler(SMSG_LEVEL_UP_INFO);
    ClientServices::ClearMessageHandler(MSG_MINIMAP_PING);
    ClientServices::ClearMessageHandler(SMSG_TRIGGER_CINEMATIC);
    ClientServices::ClearMessageHandler(SMSG_ITEM_TIME_UPDATE);
    ClientServices::ClearMessageHandler(SMSG_ITEM_ENCHANT_TIME_UPDATE);
    ClientServices::ClearMessageHandler(MSG_RANDOM_ROLL);
    ClientServices::ClearMessageHandler(SMSG_FISH_NOT_HOOKED);
    ClientServices::ClearMessageHandler(SMSG_FISH_ESCAPED);
    ClientServices::ClearMessageHandler(SMSG_FORCEACTIONSHOW);
    ClientServices::ClearMessageHandler(SMSG_GOD_MODE);
    ClientServices::ClearMessageHandler(SMSG_PETGODMODE);
    ClientServices::ClearMessageHandler(SMSG_IGNORE_REQUIREMENTS_CHEAT);
    ClientServices::ClearMessageHandler(SMSG_IGNORE_DIMINISHING_RETURNS_CHEAT);
    ClientServices::ClearMessageHandler(SMSG_CLEAR_FAR_SIGHT_IMMEDIATE);
    ClientServices::ClearMessageHandler(SMSG_CHAT_WRONG_FACTION);
    ClientServices::ClearMessageHandler(SMSG_CHAT_PLAYER_NOTFOUND);
    ClientServices::ClearMessageHandler(SMSG_CHAT_RESTRICTED);
    ClientServices::ClearMessageHandler(SMSG_CHAT_NOT_IN_PARTY);
    ClientServices::ClearMessageHandler(SMSG_GM_TICKET_GET_SYSTEM_STATUS);
    ClientServices::ClearMessageHandler(SMSG_SPIRIT_HEALER_CONFIRM);
    ClientServices::ClearMessageHandler(MSG_TALENT_WIPE_CONFIRM);
    ClientServices::ClearMessageHandler(SMSG_BINDER_CONFIRM);
    ClientServices::ClearMessageHandler(SMSG_SPELL_EXECUTE_LOG);
    ClientServices::ClearMessageHandler(SMSG_SPELL_MISS_LOG);
    ClientServices::ClearMessageHandler(SMSG_SPELL_DAMAGE_SHIELD);
    ClientServices::ClearMessageHandler(SMSG_SPELL_INSTAKILL_LOG);
    ClientServices::ClearMessageHandler(SMSG_SPELL_NON_MELEE_DAMAGE_LOG);
    ClientServices::ClearMessageHandler(SMSG_SPELL_HEAL_LOG);
    ClientServices::ClearMessageHandler(SMSG_SPELL_ENERGIZE_LOG);
    ClientServices::ClearMessageHandler(SMSG_SPELL_DISPELL_LOG);
    ClientServices::ClearMessageHandler(SMSG_SPELL_STEAL_LOG);
    ClientServices::ClearMessageHandler(SMSG_SPELL_BREAK_LOG);
    ClientServices::ClearMessageHandler(SMSG_RESURRECT_FAILED);
    ClientServices::ClearMessageHandler(SMSG_SPELL_OR_DAMAGE_IMMUNE);
    ClientServices::ClearMessageHandler(MSG_QUEST_PUSH_RESULT);
    ClientServices::ClearMessageHandler(SMSG_DAMAGE_CALC_LOG);
    ClientServices::ClearMessageHandler(SMSG_RAID_GROUP_ONLY);
    ClientServices::ClearMessageHandler(SMSG_INSTANCE_LOCK_WARNING_QUERY);
    ClientServices::ClearMessageHandler(SMSG_LOOT_START_ROLL);
    ClientServices::ClearMessageHandler(SMSG_LOOT_ALL_PASSED);
    ClientServices::ClearMessageHandler(SMSG_LOOT_ROLL_WON);
    ClientServices::ClearMessageHandler(SMSG_LOOT_ROLL);
    ClientServices::ClearMessageHandler(SMSG_LOOT_MASTER_LIST);
    ClientServices::ClearMessageHandler(SMSG_TEST_DROP_RATE_RESULT);
    ClientServices::ClearMessageHandler(SMSG_SUMMON_REQUEST);
    ClientServices::ClearMessageHandler(SMSG_SUMMON_CANCEL);
    ClientServices::ClearMessageHandler(SMSG_PLAY_TIME_WARNING);
    ClientServices::ClearMessageHandler(SMSG_ARENA_TEAM_INVITE);
    ClientServices::ClearMessageHandler(SMSG_ARENA_TEAM_EVENT);
    ClientServices::ClearMessageHandler(SMSG_ARENA_TEAM_COMMAND_RESULT);
    ClientServices::ClearMessageHandler(SMSG_ARENA_ERROR);
    ClientServices::ClearMessageHandler(SMSG_DEATH_RELEASE_LOC);
    ClientServices::ClearMessageHandler(SMSG_FORCED_DEATH_UPDATE);
    ClientServices::ClearMessageHandler(SMSG_TIME_SYNC_REQUEST);
    ClientServices::ClearMessageHandler(SMSG_CROSSED_INEBRIATION_THRESHOLD);
    ClientServices::ClearMessageHandler(SMSG_COMPLAINT_RESULT);
    ClientServices::ClearMessageHandler(SMSG_FEATURE_SYSTEM_STATUS);
    ClientServices::ClearMessageHandler(SMSG_CALENDAR_COMMAND_RESULT);
    ClientServices::ClearMessageHandler(SMSG_REPORT_PVP_AFK_RESULT);
    ClientServices::ClearMessageHandler(SMSG_GROUP_ACTION_THROTTLED);
    ClientServices::ClearMessageHandler(SMSG_SEND_UNLEARN_SPELLS);
    ClientServices::ClearMessageHandler(SMSG_CONVERT_RUNE);
    ClientServices::ClearMessageHandler(SMSG_RESYNC_RUNES);
    ClientServices::ClearMessageHandler(SMSG_ADD_RUNE_POWER);
    ClientServices::ClearMessageHandler(SMSG_BATTLEGROUND_INFO_THROTTLED);
    ClientServices::ClearMessageHandler(SMSG_UPDATE_TALENT_DATA);
    ClientServices::ClearMessageHandler(SMSG_ARENA_TEAM_CHANGE_FAILED_QUEUED);
    ClientServices::ClearMessageHandler(SMSG_QUEST_POI_QUERY_RESPONSE);
    ClientServices::ClearMessageHandler(SMSG_TOGGLE_XP_GAIN);
    ClientServices::ClearMessageHandler(SMSG_DEBUG_SERVER_GEO);
    ClientServices::ClearMessageHandler(SMSG_QUEST_FORCE_REMOVED);
    ClientServices::ClearMessageHandler(SMSG_CAMERA_SHAKE);
    ClientServices::ClearMessageHandler(SMSG_SOCKET_GEMS);
    ClientServices::ClearMessageHandler(SMSG_COMBAT_LOG_MULTIPLE);
}
