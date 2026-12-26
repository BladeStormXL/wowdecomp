#pragma once

#include <cstdint>
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/network/Types.h"

class CDataStore;

int32_t Packet_SMSG_QUEST_CONFIRM_ACCEPT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_QUEST_POI_QUERY_RESPONSE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_QUEST_FORCE_REMOVE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
void SendQuestGiverStatusMultipleQuery();

/** The quests of the own character: offered, taken, done, failed, shared. */
namespace Players {
    PlayerQuestLogEntry* GetQuestLogEntry(Player player, uint32_t slot);

    // Why a quest is refused. 13 and 18 show the same text; how they differ is not known.
    enum QUEST_INVALID_REASON : int32_t {
        LOW_LEVEL = 1,
        WRONG_RACE = 6,
        ALREADY_DONE = 7,
        ONLY_ONE_TIMED = 12,
        UNKNOWN_13 = 13,
        EXPANSION = 16,
        UNKNOWN_18 = 18,
        MISSING_ITEMS = 21,
        NOT_ENOUGH_MONEY = 23,
        TOO_MANY_DAILY_QUESTS = 26,
        CAIS = 27,
        ALREADY_DONE_DAILY = 29,
    };

    void AcceptQuest(const WOWGUID& questGiver, int32_t questId, int32_t startCheat);
    void CompleteQuest(const WOWGUID& questGiver, int32_t questId);
    void GetQuestReward(const WOWGUID& questGiver, int32_t questId, int32_t reward);
    void GiveQuestItems(const WOWGUID& questGiver, int32_t questId);
    int32_t OnQuestGiverStatus(CDataStore* msg);
    int32_t OnQuestGiverStatusMultiple(CDataStore* msg);
    int32_t OnQuestGiverQuestList(CDataStore* msg);
    int32_t OnQuestGiverQuestDetails(CDataStore* msg);
    int32_t OnQuestGiverRequestItems(CDataStore* msg);
    int32_t OnQuestGiverOfferReward(CDataStore* msg);
    int32_t OnQuestGiverQuestInvalid(CDataStore* msg);
    int32_t OnQuestGiverQuestComplete(CDataStore* msg);
    int32_t OnQuestGiverQuestFailed(CDataStore* msg);

    // Why a quest failed. 4, 16 and 50 all say that the bags are full; how they differ is not known.
    enum QUEST_FAILED_REASON : int32_t {
        QF_REASON_UNKNOWN_4 = 4,
        QF_REASON_UNKNOWN_16 = 16,
        QF_REASON_UI_MAX_COUNT = 17,
        QF_REASON_UNKNOWN_50 = 50,
        QF_REASON_UI_TOO_MANY_DAILY_QUESTS = 74,
    };

    // What came of a quest shared with the group, named after what the client shows.
    enum QUEST_PUSH_RESULT : int32_t {
        QP_RESULT_UI_SUCCESS = 0,
        QP_RESULT_UI_INVALID = 1,
        QP_RESULT_UI_ACCEPTED = 2,
        QP_RESULT_UI_DECLINED = 3,
        QP_RESULT_UI_BUSY = 4,
        QP_RESULT_UI_LOG_FULL = 5,
        QP_RESULT_UI_ON_QUEST = 6,
        QP_RESULT_UI_ALREADY_DONE = 7,
        QP_RESULT_UI_NOT_DAILY = 8,
        QP_RESULT_UI_TIMER_EXPIRED = 9,
        QP_RESULT_UI_NOT_IN_PARTY = 10,
        QP_RESULT_UI_DIFFERENT_SERVER_DAILY = 11,
    };

    void PushQuestToParty(int32_t questId);
    void QueryQuest(const WOWGUID& questGiver, int32_t questId);
    void QueryQuestGiverStatus(const WOWGUID& questGiver);
    void QueryQuestGiverStatusMultiple();
    void QuestLogRemoveQuest(uint8_t slot);
    void UpdateQuestStatus(Player player, CGObject_C* object);
    float GetQuestXPMultiplier(Player player);
    extern int32_t s_questsAccepted;
    void QuestAcceptCallback(int32_t id, const WOWGUID& guid, void* param, bool success);
}
