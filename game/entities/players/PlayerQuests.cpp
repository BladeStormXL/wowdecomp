#include "game/entities/players/PlayerQuests.h"
#include <array>
#include <cstdint>
#include <cstring>
#include <new>
#include <windows.h>
#include "engine/base/CDataStore.h"
#include "engine/storm/storm.h"
#include "engine/ui/script/FrameScript.h"
#include "game/data/cache/DBCacheInstances.h"
#include "game/data/cache/ItemStats.h"
#include "game/data/cache/QuestCache.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/SpellRec.h"
#include "game/entities/game-objects/GameObjects.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerTravel.h"
#include "game/entities/players/Players.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAnimation.h"
#include "game/entities/units/UnitAuras.h"
#include "game/entities/units/UnitCombatLog_C.h"
#include "game/entities/units/UnitInteraction.h"
#include "game/entities/units/UnitState.h"
#include "game/network/Types.h"
#include "game/network/client-services/ClientServices.h"
#include "game/sound/SoundInterface2.h"
#include "game/spells/SpellEnums.h"
#include "game/ui/action-bars/PetInfo.h"
#include "game/ui/chat/ChatFrame.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/Types.h"
#include "game/ui/loot/LootFrame.h"
#include "game/ui/pvp/BattlefieldInfo.h"
#include "game/ui/quests/QuestFrame.h"
#include "game/ui/quests/QuestLog.h"
#include "game/ui/support/Tutorial.h"
#include "game/ui/tooltips/Tooltip.h"

int32_t Players::s_questsAccepted;

static WOWGUID s_questListNpc;

static uint32_t s_questListIds[QUESTGIVER_MAX_QUEST_COUNT];

static uint32_t s_questListStatus[QUESTGIVER_MAX_QUEST_COUNT]; // QUEST_LIST_TYPE

static uint32_t s_questListLevels[QUESTGIVER_MAX_QUEST_COUNT];

static uint32_t s_questListFlags[QUESTGIVER_MAX_QUEST_COUNT];

static uint32_t s_questListRepeatable[QUESTGIVER_MAX_QUEST_COUNT];

static uint32_t s_questFailedReason;

// The items a quest message lists, each an item, a number of them and a display. All of them are read; those past the
// tables are dropped.
template <size_t Size>
static void ReadQuestItems(CDataStore* msg, uint32_t count, uint32_t (&items)[Size], uint32_t (&counts)[Size], uint32_t (&displays)[Size]) {
    for (uint32_t i = 0; i < count; i++) {
        uint32_t item = msg->read<uint32_t>();
        uint32_t number = msg->read<uint32_t>();
        uint32_t display = msg->read<uint32_t>();

        if (i < Size) {
            items[i] = item;
            counts[i] = number;
            displays[i] = display;
        }
    }
}

void Players::UpdateQuestStatus(Player player, CGObject_C* object) {
    STORM_ASSERT_FATAL(object);

    WOWGUID guid = object->m_obj->m_guid;
    Players::QueryQuestGiverStatus(guid);
}

void Players::QueryQuest(const WOWGUID& questGiver, int32_t questId) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_QUEST_GIVER_QUERY_QUEST));
    msg.Put(questGiver.m_guid);
    msg.Put(static_cast<uint32_t>(questId));
    msg.Put(static_cast<uint8_t>(1));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::AcceptQuest(const WOWGUID& questGiver, int32_t questId, int32_t startCheat) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_QUEST_GIVER_ACCEPT_QUEST));
    msg.Put(questGiver.m_guid);
    msg.Put(static_cast<uint32_t>(questId));
    msg.Put(static_cast<uint32_t>(startCheat));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::CompleteQuest(const WOWGUID& questGiver, int32_t questId) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_QUEST_GIVER_COMPLETE_QUEST));
    msg.Put(questGiver.m_guid);
    msg.Put(static_cast<uint32_t>(questId));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::GiveQuestItems(const WOWGUID& questGiver, int32_t questId) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_QUEST_GIVER_REQUEST_REWARD));
    msg.Put(questGiver.m_guid);
    msg.Put(static_cast<uint32_t>(questId));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::GetQuestReward(const WOWGUID& questGiver, int32_t questId, int32_t reward) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_QUEST_GIVER_CHOOSE_REWARD));
    msg.Put(questGiver.m_guid);
    msg.Put(static_cast<uint32_t>(questId));
    msg.Put(static_cast<uint32_t>(reward));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::PushQuestToParty(int32_t questId) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_PUSH_QUEST_TO_PARTY));
    msg.Put(static_cast<uint32_t>(questId));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::QuestLogRemoveQuest(uint8_t slot) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_QUEST_LOG_REMOVE_QUEST));
    msg.Put(slot);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::QueryQuestGiverStatus(const WOWGUID& questGiver) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_QUEST_GIVER_STATUS_QUERY));
    msg.Put(questGiver.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::QueryQuestGiverStatusMultiple() {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_QUEST_GIVER_STATUS_MULTIPLE_QUERY));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

int32_t Players::OnQuestGiverStatus(CDataStore* msg) {
    WOWGUID guid;
    msg->Get(guid.m_guid);

    uint8_t status;
    msg->Get(status);

    CGObject_C* object = ClntObjMgrObjectPtr(guid, TYPE_OBJECT, __FILE__, __LINE__);

    if (object && object->IsQuestGiver()) {
        object->SetQuestStatus(status);
    }

    return 1;
}

int32_t Players::OnQuestGiverStatusMultiple(CDataStore* msg) {
    uint32_t count = msg->heldCount<uint32_t>(1);

    for (uint32_t i = 0; i < count; i++) {
        WOWGUID guid;
        msg->Get(guid.m_guid);

        uint8_t status;
        msg->Get(status);

        CGObject_C* object = ClntObjMgrObjectPtr(guid, TYPE_OBJECT, __FILE__, __LINE__);

        if (object && object->IsQuestGiver()) {
            object->SetQuestStatus(status);
        }
    }

    return 1;
}

int32_t Packet_SMSG_QUEST_CONFIRM_ACCEPT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    if (msgId == SMSG_QUEST_CONFIRM_ACCEPT) {
        uint32_t questId;
        char title[1024];
        WOWGUID guid;
        msg->Get(questId);
        msg->GetString(title, sizeof(title));
        msg->Get(guid.m_guid);
        CGQuestInfo::ConfirmAcceptQuest(questId, title, &guid);
    }

    return 1;
}

int32_t Packet_SMSG_QUEST_POI_QUERY_RESPONSE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    if (msgId != SMSG_QUEST_POI_QUERY_RESPONSE) {
        SErrDisplayAppFatalMessage("", "", 0);
    }

    CGQuestLog::HandlePOIQueryResponse(msg);
    return 1;
}

int32_t Packet_SMSG_QUEST_FORCE_REMOVE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    if (msgId != SMSG_QUEST_FORCE_REMOVED) {
        SErrDisplayAppFatalMessage("", "", 0);
    }

    if (!ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__)) {
        return 0;
    }

    uint32_t questId;
    msg->Get(questId);
    QuestCache* quest = g_questDBCache.GetRecord(questId, WOWGUID{ 0 }, nullptr, nullptr, false);

    if (quest) {
        CGGameUI::DisplayError(ERR_QUEST_FORCE_REMOVED_S, quest->m_name);
    }

    return 1;
}

int32_t Players::OnQuestGiverQuestDetails(CDataStore* msg) {
    WOWGUID npc;
    msg->Get(npc.m_guid);

    WOWGUID inform;
    msg->Get(inform.m_guid);

    uint32_t questId;
    msg->Get(questId);

    char title[512];
    msg->GetString(title, sizeof(title));

    char details[3000];
    msg->GetString(details, sizeof(details));

    char objectives[3000];
    msg->GetString(objectives, sizeof(objectives));

    uint8_t autoLaunched;
    msg->Get(autoLaunched);

    uint32_t flags;
    msg->Get(flags);

    uint32_t suggestedGroupNum;
    msg->Get(suggestedGroupNum);

    uint8_t startCheat;
    msg->Get(startCheat);

    uint32_t numChoices;
    msg->Get(numChoices);

    uint32_t choiceItems[QUEST_REWARD_CHOICE_ITEMS] = { 0 };
    uint32_t choiceDisplays[QUEST_REWARD_CHOICE_ITEMS] = { 0 };
    uint32_t choiceCounts[QUEST_REWARD_CHOICE_ITEMS] = { 0 };

    // Choices past the last place are read and dropped.
    numChoices = msg->clampCount(numChoices, 12);

    ReadQuestItems(msg, numChoices, choiceItems, choiceCounts, choiceDisplays);

    if (numChoices > QUEST_REWARD_CHOICE_ITEMS) {
        numChoices = QUEST_REWARD_CHOICE_ITEMS;
    }

    uint32_t numRewards;
    msg->Get(numRewards);

    uint32_t rewardItems[QUEST_REWARD_ITEMS] = { 0 };
    uint32_t rewardDisplays[QUEST_REWARD_ITEMS] = { 0 };
    uint32_t rewardCounts[QUEST_REWARD_ITEMS] = { 0 };

    numRewards = msg->clampCount(numRewards, 12);

    ReadQuestItems(msg, numRewards, rewardItems, rewardCounts, rewardDisplays);

    if (numRewards > QUEST_REWARD_ITEMS) {
        numRewards = QUEST_REWARD_ITEMS;
    }

    uint32_t money;
    msg->Get(money);

    uint32_t xp;
    msg->Get(xp);

    uint32_t honor;
    msg->Get(honor);

    float honorMultiplier;
    msg->Get(honorMultiplier);

    uint32_t spell;
    msg->Get(spell);

    uint32_t spellCast;
    msg->Get(spellCast);

    uint32_t rewardTitle;
    msg->Get(rewardTitle);

    uint32_t talents;
    msg->Get(talents);

    uint32_t arenaPoints;
    msg->Get(arenaPoints);

    uint32_t factionMask;
    msg->Get(factionMask);

    uint32_t factionIDs[QUEST_REPUTATION_REWARDS];

    for (uint32_t i = 0; i < QUEST_REPUTATION_REWARDS; i++) {
        msg->Get(factionIDs[i]);
    }

    uint32_t factionValues[QUEST_REPUTATION_REWARDS];

    for (uint32_t i = 0; i < QUEST_REPUTATION_REWARDS; i++) {
        msg->Get(factionValues[i]);
    }

    uint32_t factionOverrides[QUEST_REPUTATION_REWARDS];

    for (uint32_t i = 0; i < QUEST_REPUTATION_REWARDS; i++) {
        msg->Get(factionOverrides[i]);
    }

    // A unit queues four emotes: the ones past them are read and dropped.
    uint32_t emoteCount = msg->heldCount<uint32_t>(8);
    std::array<QUESTGIVEREMOTENODE, 4> emoteNodes = {};
    QUESTGIVEREMOTEQUEUE emotes;
    emotes.m_nodes = emoteNodes.data();
    emotes.m_count = emoteCount < emoteNodes.size() ? emoteCount : static_cast<uint32_t>(emoteNodes.size());

    for (uint32_t i = 0; i < emoteCount; i++) {
        QUESTGIVEREMOTENODE node = {};
        node.emoteID = msg->read<decltype(node.emoteID)>();
        msg->Get(node.delay);

        if (i < emoteNodes.size()) {
            emoteNodes[i] = node;
        }
    }

    Unit unit = Unit::Find(npc);

    if (unit) {
        if (!(unit->m_obj->m_type & TYPE_PLAYER)) {
            Units::PlayEmotes(unit, emotes);
        }

        if ((unit->m_obj->m_type & TYPE_PLAYER) && CGQuestInfo::m_npc) {
            CDataStore response;
            response.Put(static_cast<uint32_t>(MSG_QUEST_PUSH_RESULT));
            response.Put(inform ? inform.m_guid : npc.m_guid);
            response.Put(questId);
            response.Put(static_cast<uint8_t>(Players::QUEST_PUSH_RESULT::QP_RESULT_UI_BUSY));
            response.Finalize();
            ClientServices::Send2(&response);
            return 1;
        }
    }

    CGQuestInfo::SetState(npc, inform, QUEST_OFFER, details, questId, startCheat);
    CGQuestInfo::SetLogDescription(objectives);
    CGQuestInfo::AddReward(title, choiceItems, choiceDisplays, choiceCounts, numChoices, rewardItems, rewardDisplays, rewardCounts, numRewards, money, xp, honor, honorMultiplier, spell, spellCast, autoLaunched, suggestedGroupNum, rewardTitle, talents, arenaPoints, factionMask, factionIDs, factionValues, factionOverrides, flags);
    return 1;
}

int32_t Players::OnQuestGiverOfferReward(CDataStore* msg) {
    WOWGUID npc;
    msg->Get(npc.m_guid);

    uint32_t questId;
    msg->Get(questId);

    char title[512];
    msg->GetString(title, sizeof(title));

    char text[3000];
    msg->GetString(text, sizeof(text));

    uint8_t autoLaunched;
    msg->Get(autoLaunched);

    uint32_t flags;
    msg->Get(flags);

    uint32_t suggestedGroupNum;
    msg->Get(suggestedGroupNum);

    // A unit queues four emotes: the ones past them are read and dropped.
    uint32_t emoteCount = msg->heldCount<uint32_t>(8);
    std::array<QUESTGIVEREMOTENODE, 4> emoteNodes = {};
    QUESTGIVEREMOTEQUEUE emotes;
    emotes.m_nodes = emoteNodes.data();
    emotes.m_count = emoteCount < emoteNodes.size() ? emoteCount : static_cast<uint32_t>(emoteNodes.size());

    for (uint32_t i = 0; i < emoteCount; i++) {
        QUESTGIVEREMOTENODE node = {};
        msg->Get(node.delay);
        node.emoteID = msg->read<decltype(node.emoteID)>();

        if (i < emoteNodes.size()) {
            emoteNodes[i] = node;
        }
    }

    Unit unit = Unit::Find(npc);

    if (unit) {
        Units::PlayEmotes(unit, emotes);
    }

    uint32_t numChoices;
    msg->Get(numChoices);

    uint32_t choiceItems[QUEST_REWARD_CHOICE_ITEMS] = { 0 };
    uint32_t choiceDisplays[QUEST_REWARD_CHOICE_ITEMS] = { 0 };
    uint32_t choiceCounts[QUEST_REWARD_CHOICE_ITEMS] = { 0 };

    // Choices past the last place are read and dropped.
    numChoices = msg->clampCount(numChoices, 12);

    ReadQuestItems(msg, numChoices, choiceItems, choiceCounts, choiceDisplays);

    if (numChoices > QUEST_REWARD_CHOICE_ITEMS) {
        numChoices = QUEST_REWARD_CHOICE_ITEMS;
    }

    uint32_t numRewards;
    msg->Get(numRewards);

    uint32_t rewardItems[QUEST_REWARD_ITEMS] = { 0 };
    uint32_t rewardDisplays[QUEST_REWARD_ITEMS] = { 0 };
    uint32_t rewardCounts[QUEST_REWARD_ITEMS] = { 0 };

    numRewards = msg->clampCount(numRewards, 12);

    ReadQuestItems(msg, numRewards, rewardItems, rewardCounts, rewardDisplays);

    if (numRewards > QUEST_REWARD_ITEMS) {
        numRewards = QUEST_REWARD_ITEMS;
    }

    uint32_t money;
    msg->Get(money);

    uint32_t xp;
    msg->Get(xp);

    uint32_t honor;
    msg->Get(honor);

    float honorMultiplier;
    msg->Get(honorMultiplier);

    uint32_t unknown;
    msg->Get(unknown);

    uint32_t spell;
    msg->Get(spell);

    uint32_t spellCast;
    msg->Get(spellCast);

    uint32_t rewardTitle;
    msg->Get(rewardTitle);

    uint32_t talents;
    msg->Get(talents);

    uint32_t arenaPoints;
    msg->Get(arenaPoints);

    uint32_t factionMask;
    msg->Get(factionMask);

    uint32_t factionIDs[QUEST_REPUTATION_REWARDS];

    for (uint32_t i = 0; i < QUEST_REPUTATION_REWARDS; i++) {
        msg->Get(factionIDs[i]);
    }

    uint32_t factionValues[QUEST_REPUTATION_REWARDS];

    for (uint32_t i = 0; i < QUEST_REPUTATION_REWARDS; i++) {
        msg->Get(factionValues[i]);
    }

    uint32_t factionOverrides[QUEST_REPUTATION_REWARDS];

    for (uint32_t i = 0; i < QUEST_REPUTATION_REWARDS; i++) {
        msg->Get(factionOverrides[i]);
    }

    WOWGUID none = { 0 };
    CGQuestInfo::SetState(npc, none, QUEST_REWARD, text, questId, 0);
    CGQuestInfo::AddReward(title, choiceItems, choiceDisplays, choiceCounts, numChoices, rewardItems, rewardDisplays, rewardCounts, numRewards, money, xp, honor, honorMultiplier, spell, spellCast, autoLaunched, suggestedGroupNum, rewardTitle, talents, arenaPoints, factionMask, factionIDs, factionValues, factionOverrides, flags);
    return 1;
}

float Players::GetQuestXPMultiplier(Player player) {
    float multiplier = 1.0f;

    if (!Units::HasAuraEffect(player, SPELL_AURA_MOD_XP_QUEST_PCT)) {
        return multiplier;
    }

    SpellRec spell;

    for (uint32_t i = 0; i < Units::GetAuraCount(player); i++) {
        if (!g_spellDB.GetRecord(Units::GetAura(player, i)->m_spellId, &spell)) {
            continue;
        }

        for (uint32_t j = 0; j < NUM_SPELL_EFFECTS; j++) {
            if (spell.m_effectAura[j] == SPELL_AURA_MOD_XP_QUEST_PCT) {
                multiplier = (spell.m_effectBasePoints[j] + 1) * 0.01f + multiplier;
            }
        }
    }

    return multiplier;
}

void Players::QuestAcceptCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    if (!success) {
        return;
    }

    WOWGUID none = { 0 };
    QuestCache* quest = g_questDBCache.GetRecord(id, none, nullptr, nullptr, false);

    if (!quest) {
        return;
    }

    CGGameUI::DisplayError(ERR_QUEST_ACCEPTED_S, quest->m_name);

    if (quest->m_infoId == 1) {
        CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_ELITE_QUESTS);
        CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_GROUPS);
    }

    if (!IsTutorialFlagged(TUTORIAL::TUTORIAL_QUEST_LOG) && ++Players::s_questsAccepted >= 4) {
        CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_QUEST_LOG);
    }

    FrameScript_SignalEvent(SCRIPT_EVENT_QUEST_ACCEPTED, "%d", CGQuestLog::GetQuestIndex(quest->m_id));
}

struct QuestCompleteRewards {
    int32_t m_xp;
    int32_t m_money;
    int32_t m_honor;
    int32_t m_talents;
    int32_t m_arenaPoints;
};

int32_t Players::OnQuestGiverQuestList(CDataStore* msg) {
    WOWGUID npc;
    msg->Get(npc.m_guid);

    char greeting[2048];
    msg->GetString(greeting, sizeof(greeting));

    QUESTGIVEREMOTENODE emote;
    msg->Get(emote.delay);
    emote.emoteID = msg->read<decltype(emote.emoteID)>();

    uint8_t count;
    msg->Get(count);

    s_questListNpc = npc;
    memset(s_questListIds, 0, sizeof(s_questListIds));
    memset(s_questListStatus, 0, sizeof(s_questListStatus));
    memset(s_questListLevels, 0, sizeof(s_questListLevels));
    memset(s_questListFlags, 0, sizeof(s_questListFlags));
    memset(s_questListRepeatable, 0, sizeof(s_questListRepeatable));
    CGQuestInfo::SetState(npc, WOWGUID(), QUEST_GREETING, greeting, 0, 0);

    char titles[QUESTGIVER_MAX_QUEST_COUNT][512];

    // The list has 32 places: what the packet holds past them stays unread.
    if (count > QUESTGIVER_MAX_QUEST_COUNT) {
        count = QUESTGIVER_MAX_QUEST_COUNT;
    }

    for (uint32_t i = 0; i < count; i++) {
        msg->Get(s_questListIds[i]);
        msg->Get(s_questListStatus[i]);
        msg->Get(s_questListLevels[i]);
        msg->Get(s_questListFlags[i]);

        uint8_t repeatable = 0;
        msg->Get(repeatable);
        s_questListRepeatable[i] = repeatable;

        msg->GetString(titles[i], sizeof(titles[i]));

        uint32_t status = s_questListStatus[i];

        if (IsActiveQuestListType(status)) {
            CGQuestInfo::AddQuestInProgress(s_questListIds[i], titles[i], s_questListLevels[i], s_questListFlags[i], s_questListRepeatable[i]);
        } else {
            CGQuestInfo::AddQuest(s_questListIds[i], titles[i], s_questListLevels[i], s_questListFlags[i], status == QUEST_LIST_TYPE_TURN_IN, s_questListRepeatable[i]);
        }
    }

    Unit unit = Unit::Find(npc);

    if (unit) {
        Units::SetEmoteQueue(unit, &emote, 1);
    }

    CGQuestInfo::EndQuestList();
    return 1;
}

int32_t Players::OnQuestGiverRequestItems(CDataStore* msg) {
    WOWGUID npc;
    msg->Get(npc.m_guid);

    uint32_t questId;
    msg->Get(questId);

    char title[512];
    msg->GetString(title, sizeof(title));

    char text[3000];
    msg->GetString(text, sizeof(text));

    QUESTGIVEREMOTENODE node;
    msg->Get(node.delay);
    node.emoteID = msg->read<decltype(node.emoteID)>();

    uint32_t autoLaunched;
    msg->Get(autoLaunched);

    uint32_t flags;
    msg->Get(flags);

    uint32_t suggestedGroupNum;
    msg->Get(suggestedGroupNum);

    uint32_t requiredMoney;
    msg->Get(requiredMoney);

    uint32_t numItems;
    msg->Get(numItems);

    uint32_t itemIds[MAX_REQUIRED_ITEMS] = { 0 };
    uint32_t itemCounts[MAX_REQUIRED_ITEMS] = { 0 };
    uint32_t itemDisplays[MAX_REQUIRED_ITEMS] = { 0 };
    // Items past the last place are read and dropped.
    numItems = msg->clampCount(numItems, 12);

    ReadQuestItems(msg, numItems, itemIds, itemCounts, itemDisplays);

    if (numItems > MAX_REQUIRED_ITEMS) {
        numItems = MAX_REQUIRED_ITEMS;
    }

    uint32_t completable0;
    msg->Get(completable0);

    uint32_t completable1;
    msg->Get(completable1);

    uint32_t completable2;
    msg->Get(completable2);

    uint32_t completable3;
    msg->Get(completable3);

    CGQuestInfo::SetState(npc, WOWGUID(), QUEST_ACCEPTED, text, questId, 0);
    BOOL canComplete = completable0 && completable1 && completable2 && completable3;
    CGQuestInfo::AddItemRequest(title, itemIds, itemCounts, itemDisplays, numItems, requiredMoney, canComplete, autoLaunched, suggestedGroupNum, flags);

    Unit unit = Unit::Find(npc);

    if (unit) {
        Units::SetEmoteQueue(unit, &node, 1);
    }

    return 1;
}

int32_t Players::OnQuestGiverQuestInvalid(CDataStore* msg) {
    uint32_t reason;
    msg->Get(reason);

    switch (reason) {
        case Players::QUEST_INVALID_REASON::LOW_LEVEL:
            CGGameUI::DisplayError(ERR_QUEST_FAILED_LOW_LEVEL);
            break;

        case Players::QUEST_INVALID_REASON::WRONG_RACE:
            CGGameUI::DisplayError(ERR_QUEST_FAILED_WRONG_RACE);
            break;

        case Players::QUEST_INVALID_REASON::ALREADY_DONE:
            CGGameUI::DisplayError(ERR_QUEST_ALREADY_DONE);
            break;

        case Players::QUEST_INVALID_REASON::ONLY_ONE_TIMED:
            CGGameUI::DisplayError(ERR_QUEST_ONLY_ONE_TIMED);
            break;

        case Players::QUEST_INVALID_REASON::UNKNOWN_13:
        case Players::QUEST_INVALID_REASON::UNKNOWN_18:
            CGGameUI::DisplayError(ERR_QUEST_ALREADY_ON);
            break;

        case Players::QUEST_INVALID_REASON::EXPANSION:
            CGGameUI::DisplayError(ERR_QUEST_FAILED_EXPANSION);
            break;

        case Players::QUEST_INVALID_REASON::MISSING_ITEMS:
            CGGameUI::DisplayError(ERR_QUEST_FAILED_MISSING_ITEMS);
            break;

        case Players::QUEST_INVALID_REASON::NOT_ENOUGH_MONEY:
            CGGameUI::DisplayError(ERR_QUEST_FAILED_NOT_ENOUGH_MONEY);
            break;

        case Players::QUEST_INVALID_REASON::TOO_MANY_DAILY_QUESTS:
            CGGameUI::DisplayError(ERR_QUEST_FAILED_TOO_MANY_DAILY_QUESTS_I, 25);
            break;

        case Players::QUEST_INVALID_REASON::CAIS:
            CGGameUI::DisplayError(ERR_QUEST_FAILED_CAIS);
            break;

        case Players::QUEST_INVALID_REASON::ALREADY_DONE_DAILY:
            CGGameUI::DisplayError(ERR_QUEST_ALREADY_DONE_DAILY);
            break;

        default:
            CGGameUI::DisplayError(ERR_QUEST_NEED_PREREQS);
            break;
    }

    CGQuestInfo::QuestGiverFinished(0, 0, 0);
    return 1;
}

static void QuestRewardItemCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    if (!success) {
        return;
    }

    WOWGUID none = { 0 };
    ItemStats_C* stats = g_itemDBCache.GetRecord(id, none, nullptr, nullptr, false);

    if (!stats) {
        return;
    }

    const char* link = CGTooltip::GetItemHyperlinkString(id, stats->m_quality, 0, 0, 0);
    int32_t count = static_cast<int32_t>(reinterpret_cast<intptr_t>(param));

    if (count <= 1) {
        CGGameUI::DisplayError(ERR_QUEST_REWARD_ITEM_S, link);
    } else {
        CGGameUI::DisplayError(ERR_QUEST_REWARD_ITEM_MULT_IS, count, link);
    }
}

static void QuestFailedCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    if (!success) {
        return;
    }

    WOWGUID none = { 0 };
    QuestCache* quest = g_questDBCache.GetRecord(id, none, nullptr, nullptr, false);

    if (!quest) {
        return;
    }

    switch (s_questFailedReason) {
        case Players::QUEST_FAILED_REASON::QF_REASON_UNKNOWN_4:
        case Players::QUEST_FAILED_REASON::QF_REASON_UNKNOWN_16:
        case Players::QUEST_FAILED_REASON::QF_REASON_UNKNOWN_50:
            CGGameUI::DisplayError(ERR_QUEST_FAILED_BAG_FULL_S, quest->m_name);
            CGGameUI::DisplayError(ERR_INV_FULL);
            break;

        case Players::QUEST_FAILED_REASON::QF_REASON_UI_MAX_COUNT:
            CGGameUI::DisplayError(ERR_QUEST_FAILED_MAX_COUNT_S, quest->m_name);
            break;

        case Players::QUEST_FAILED_REASON::QF_REASON_UI_TOO_MANY_DAILY_QUESTS:
            CGGameUI::DisplayError(ERR_QUEST_FAILED_TOO_MANY_DAILY_QUESTS_I, 25);
            break;

        default:
            if (!CGQuestLog::IsQuestExpiredByID(id)) {
                CGGameUI::DisplayError(ERR_QUEST_FAILED_S, quest->m_name);
            }

            break;
    }
}

int32_t Players::OnQuestGiverQuestFailed(CDataStore* msg) {
    uint32_t questId;
    msg->Get(questId);
    msg->Get(s_questFailedReason);

    QuestCache* quest = g_questDBCache.GetRecord(questId, CGQuestInfo::m_npc, QuestFailedCallback, nullptr, false);

    if (quest) {
        switch (s_questFailedReason) {
            case Players::QUEST_FAILED_REASON::QF_REASON_UNKNOWN_4:
            case Players::QUEST_FAILED_REASON::QF_REASON_UNKNOWN_16:
            case Players::QUEST_FAILED_REASON::QF_REASON_UNKNOWN_50:
                CGGameUI::DisplayError(ERR_QUEST_FAILED_BAG_FULL_S, quest->m_name);
                CGGameUI::DisplayError(ERR_INV_FULL);
                break;

            case Players::QUEST_FAILED_REASON::QF_REASON_UI_MAX_COUNT:
                CGGameUI::DisplayError(ERR_QUEST_FAILED_MAX_COUNT_S, quest->m_name);
                break;

            case Players::QUEST_FAILED_REASON::QF_REASON_UI_TOO_MANY_DAILY_QUESTS:
                CGGameUI::DisplayError(ERR_QUEST_FAILED_TOO_MANY_DAILY_QUESTS_I, 25);
                break;

            default:
                if (!CGQuestLog::IsQuestExpiredByID(questId)) {
                    CGGameUI::DisplayError(ERR_QUEST_FAILED_S, quest->m_name);
                }

                break;
        }
    }

    CGQuestInfo::QuestGiverFinished(0, questId, 0);
    return 1;
}

static void QuestCompleteCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    QuestCompleteRewards* rewards = static_cast<QuestCompleteRewards*>(param);

    if (!success) {
        delete rewards;
        return;
    }

    WOWGUID none = { 0 };
    QuestCache* quest = g_questDBCache.GetRecord(id, none, nullptr, nullptr, false);

    STORM_ASSERT_FATAL(quest);

    CGGameUI::DisplayError(ERR_QUEST_COMPLETE_S, quest->m_name);
    SI2::PlaySoundKit("igQuestListComplete", nullptr, nullptr, nullptr);

    if (rewards->m_xp) {
        CGGameUI::DisplayError(ERR_QUEST_REWARD_EXP_I, rewards->m_xp);
    }

    if (rewards->m_money > 0) {
        char money[1024];
        GetCurrencyText(rewards->m_money, money, sizeof(money), ", ");
        CGGameUI::DisplayError(ERR_QUEST_REWARD_MONEY_S, money);
    }

    char text[3000];

    if (rewards->m_honor > 0) {
        rewards->m_honor = static_cast<int32_t>(static_cast<uint32_t>(rewards->m_honor) / 10 + 0.5);
        const char* format = FrameScript_GetFormat("COMBATLOG_HONORAWARD", -1, GENDER_NOT_APPLICABLE);

        if (format && *format) {
            SStrPrintf(text, sizeof(text), format, rewards->m_honor);
            CGChat::AddChatMessage(text, CHAT_MSG_COMBAT_HONOR_GAIN, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
        }

        SendToCombatText(COMBAT_TEXT_TYPE::COMBAT_TEXT_HONOR_GAINED, rewards->m_honor);
    }

    if (rewards->m_talents > 0) {
        const char* format = FrameScript_GetFormat("LEVEL_UP_CHAR_POINTS", -1, GENDER_NOT_APPLICABLE);

        if (format && *format) {
            SStrPrintf(text, sizeof(text), format, rewards->m_talents);
            CGChat::AddChatMessage(text, CHAT_MSG_MONEY, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
        }
    }

    if (rewards->m_arenaPoints > 0) {
        const char* format = FrameScript_GetFormat("COMBATLOG_ARENAPOINTSAWARD", -1, GENDER_NOT_APPLICABLE);

        if (format && *format) {
            SStrPrintf(text, sizeof(text), format, rewards->m_arenaPoints);
            CGChat::AddChatMessage(text, CHAT_MSG_ARENA_POINTS, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
        }

        SendToCombatText(COMBAT_TEXT_TYPE::COMBAT_TEXT_ARENA_POINTS_GAINED, rewards->m_arenaPoints);
    }

    WOWGUID player = ClntObjMgrGetActivePlayer();

    for (uint32_t i = 0; i < QUEST_REWARD_ITEMS; i++) {
        int32_t itemId = static_cast<int32_t>(quest->m_rewardItem[i]);
        void* count = reinterpret_cast<void*>(static_cast<uintptr_t>(quest->m_rewardItemCount[i]));

        if (itemId > 0 && g_itemDBCache.GetRecord(itemId, player, QuestRewardItemCallback, count, false)) {
            QuestRewardItemCallback(itemId, player, count, true);
        }
    }

    int32_t chosen = CGQuestInfo::m_lastChosenItem;

    if (chosen) {
        if (g_itemDBCache.GetRecord(chosen, player, QuestRewardItemCallback, nullptr, false)) {
            WOWGUID none2 = { 0 };
            ItemStats_C* stats = g_itemDBCache.GetRecord(chosen, none2, nullptr, nullptr, false);

            if (stats) {
                CGGameUI::DisplayError(ERR_QUEST_REWARD_ITEM_S, CGTooltip::GetItemHyperlinkString(chosen, stats->m_quality, 0, 0, 0));
            }
        }

        CGQuestInfo::m_lastChosenItem = 0;
    }

    CGQuestInfo::QuestGiverFinished(quest->m_nextQuestId != 0, id, 0);
    delete rewards;
}

int32_t Players::OnQuestGiverQuestComplete(CDataStore* msg) {
    QuestCompleteRewards* rewards = new (__FILE__, __LINE__) QuestCompleteRewards;

    uint32_t questId;
    msg->Get(questId);
    msg->Get(reinterpret_cast<uint32_t&>(rewards->m_xp));
    msg->Get(reinterpret_cast<uint32_t&>(rewards->m_money));
    msg->Get(reinterpret_cast<uint32_t&>(rewards->m_honor));
    msg->Get(reinterpret_cast<uint32_t&>(rewards->m_talents));
    msg->Get(reinterpret_cast<uint32_t&>(rewards->m_arenaPoints));

    WOWGUID none = { 0 };

    if (g_questDBCache.GetRecord(questId, none, QuestCompleteCallback, rewards, false)) {
        QuestCompleteCallback(questId, none, rewards, true);
    }

    return 1;
}

static int32_t InteractUpdateProc(WOWGUID guid, void* param) {
    Player player = Player::From(static_cast<CGObject_C*>(param));
    CGObject_C* object = ClntObjMgrObjectPtr(guid, TYPE_OBJECT, __FILE__, __LINE__);

    if (!object) {
        return 1;
    }

    uint32_t type = object->m_obj->m_type;

    if (type != (TYPE_UNIT | TYPE_OBJECT) && type != (TYPE_GAMEOBJECT | TYPE_OBJECT)) {
        return 1;
    }

    if (type & TYPE_GAMEOBJECT) {
        if (Units::CanInteract(player, GameObject::From(object))) {
            return 1;
        }
    } else {
        if (Players::CanInteract(player, Unit::From(object))) {
            if (Unit::From(object).Fields().unitNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_FLIGHT_MASTER) {
                Players::UpdateTaxiStatus(player, Unit::From(object));
            }

            return 1;
        }
    }

    object->m_questStatus = QUEST_GIVER_STATUS::QUEST_GIVER_NONE;
    object->m_interactIconType = CGObject_C::INTERACT_ICON_NONE;
    object->RemoveInteractIcon();
    return 1;
}

void SendQuestGiverStatusMultipleQuery() {
    Player player = ClntObjMgrGetActivePlayerObj();

    if (player) {
        ClntObjMgrEnumVisibleObjects(InteractUpdateProc, player.Object());
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_QUEST_GIVER_STATUS_MULTIPLE_QUERY));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

PlayerQuestLogEntry* Players::GetQuestLogEntry(Player player, uint32_t slot) {
    if (slot > MAX_QUESTLOG_QUESTS) {
        return nullptr;
    }

    return &player.PlayerData().playerQuestLog[slot];
}
