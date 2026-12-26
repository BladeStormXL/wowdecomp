#include "game/ui/quests/QuestFrame.h"
#include "game/data/cache/QuestCache.h"
#include "engine/base/CDataStore.h"
#include "engine/ui/script/FrameScript.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/quests/GossipInfo.h"
#include "game/ui/framework/Types.h"
#include "game/network/client-services/ClientServices.h"
#include <cstring>
#include "engine/storm/storm.h"
#include "game/entities/players/Player_C.h"
#include "game/ui/chat/ChatFrame.h"
#include <cstdlib>
#include "game/data/db/DBClient.h"
#include "game/data/records/FactionRec.h"
#include "game/data/records/QuestFactionRewardRec.h"
#include "game/ui/character/ReputationInfo.h"
#include "game/data/cache/DBCacheInstances.h"
#include "game/data/names/NameCache.h"
#include "game/data/cache/ItemStats.h"
#include "game/entities/items/Items.h"
#include <windows.h>
#include "game/entities/objects/Object_C.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/UnitNames.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/players/Player.h"
#include "game/entities/units/Unit.h"
#include "game/ui/quests/QuestLog.h"
#include "game/ui/framework/ScriptEvents.h"
#include "game/ui/support/Tutorial.h"
#include <cstdint>
#include "engine/ui/script/FrameScript_Object.h"
#include "third-party/lua-5.1/src/lua.h"
#include "game/app/Client.h"
#include "game/network/Types.h"
#include "third-party/lua-5.1/src/lauxlib.h"
#include "game/data/records/CharTitlesRec.h"
#include "game/data/records/PageTextMaterialRec.h"
#include "game/data/records/SpellIconRec.h"
#include "game/data/records/SpellRec.h"
#include "game/spells/SpellEnums.h"
#include "game/entities/objects/Object.h"
#include "game/entities/game-objects/GameObjects.h"
#include "game/ui/tooltips/Tooltip.h"

int32_t CGQuestInfo::m_numRewardFactions;

static const uint32_t s_rewardFactionMaskBits[QUEST_REPUTATION_REWARDS] = { 0x1, 0x2, 0x4, 0x8, 0x10 };

int32_t CGQuestInfo::m_rewardFactionList[MAX_QUEST_REWARD_FACTIONS];

int32_t CGQuestInfo::m_rewardFactionAmounts[MAX_QUEST_REWARD_FACTIONS];

QUEST_STATE CGQuestInfo::m_state;

int32_t CGQuestInfo::m_currentQuest;

int32_t CGQuestInfo::m_canComplete;

static char s_questItemTexture[260];

int32_t CGQuestInfo::m_autoLaunched;

int32_t CGQuestInfo::m_startQuestCheat;

int32_t CGQuestInfo::m_lastChosenItem;

int32_t CGQuestInfo::m_responseSent;

float CGQuestInfo::m_rewardHonorMultiplier;

int32_t CGQuestInfo::m_rewardSpell;

int32_t CGQuestInfo::m_rewardSpellCast;

int32_t CGQuestInfo::m_rewardTitle;

uint32_t CGQuestInfo::m_rewardFactionMask;

int32_t CGQuestInfo::m_rewardFactionIDs[QUEST_REPUTATION_REWARDS];

int32_t CGQuestInfo::m_rewardFactionValues[QUEST_REPUTATION_REWARDS];

int32_t CGQuestInfo::m_rewardFactionOverrides[QUEST_REPUTATION_REWARDS];

WOWGUID CGQuestInfo::m_npc;

WOWGUID CGQuestInfo::m_npcInform;

char CGQuestInfo::m_greetingText[2048];

char CGQuestInfo::m_questTitle[512];

char CGQuestInfo::m_rewardText[3000];

char CGQuestInfo::m_progressText[3000];

char CGQuestInfo::m_questLogText[3000];

char CGQuestInfo::m_questText[3000];

int32_t CGQuestInfo::m_rewardMoney;

int32_t CGQuestInfo::m_rewardXP;

int32_t CGQuestInfo::m_rewardTalents;

int32_t CGQuestInfo::m_numQuests;

int32_t CGQuestInfo::m_numInProgress;

uint32_t CGQuestInfo::m_rewardHonor;

int32_t CGQuestInfo::m_rewardArenaPoints;

int32_t CGQuestInfo::m_requiredMoney;

int32_t CGQuestInfo::m_suggestedGroupNum;

uint32_t CGQuestInfo::m_questFlags;

uint32_t CGQuestInfo::m_pendingQuest;

QuestItemSlot CGQuestInfo::m_questItems[MAX_REQUIRED_ITEMS];

QuestGiverQuest CGQuestInfo::m_inProgressQuests[QUESTGIVER_MAX_QUEST_COUNT];

QuestGiverQuest CGQuestInfo::m_availableQuests[QUESTGIVER_MAX_QUEST_COUNT];

void CGQuestInfo::QuestGiverFinished(BOOL keepOpen, uint32_t questId, BOOL notify) {
    if (!CGQuestInfo::m_npc) {
        return;
    }

    if (notify && ClntObjMgrObjectPtr(CGQuestInfo::m_npc, TYPE_PLAYER, __FILE__, __LINE__)) {
        CDataStore msg;
        msg.Put(static_cast<uint32_t>(MSG_QUEST_PUSH_RESULT));
        msg.Put(CGQuestInfo::m_npcInform ? CGQuestInfo::m_npcInform.m_guid : CGQuestInfo::m_npc.m_guid);
        msg.Put(questId);
        msg.Put(static_cast<uint8_t>(CGPlayer_C::QUEST_PUSH_RESULT::QP_RESULT_UI_DECLINED));
        msg.Finalize();
        ClientServices::Send2(&msg);
    }

    if (keepOpen) {
        return;
    }

    WOWGUID npc = CGQuestInfo::m_npc;
    CGQuestInfo::m_npc = WOWGUID();
    CGQuestInfo::m_npcInform = WOWGUID();

    if (!CGGossipInfo::s_gossip) {
        CGGameUI::ClearInteractTarget(npc, 0);
    }

    FrameScript_SignalEvent(SCRIPT_EVENT_QUEST_FINISHED, nullptr);
}

void CGQuestInfo::ClearState() {
    for (int32_t i = 0; i < QUESTGIVER_MAX_QUEST_COUNT; i++) {
        CGQuestInfo::m_availableQuests[i].m_questID = 0;
        CGQuestInfo::m_availableQuests[i].m_level = 0;
        CGQuestInfo::m_availableQuests[i].m_flags = QUEST_TEMPLATE_FLAGS::QUEST_FLAG_NONE;
        CGQuestInfo::m_availableQuests[i].m_title[0] = 0;
        CGQuestInfo::m_availableQuests[i].m_turnIn = 0;
        CGQuestInfo::m_availableQuests[i].m_repeatable = 0;
        CGQuestInfo::m_inProgressQuests[i].m_questID = 0;
        CGQuestInfo::m_inProgressQuests[i].m_level = 0;
        CGQuestInfo::m_inProgressQuests[i].m_flags = QUEST_TEMPLATE_FLAGS::QUEST_FLAG_NONE;
        CGQuestInfo::m_inProgressQuests[i].m_title[0] = 0;
        CGQuestInfo::m_inProgressQuests[i].m_turnIn = 0;
        CGQuestInfo::m_inProgressQuests[i].m_repeatable = 0;
    }

    CGQuestInfo::m_numQuests = 0;
    CGQuestInfo::m_numInProgress = 0;
    CGQuestInfo::m_greetingText[0] = 0;
    CGQuestInfo::m_questTitle[0] = 0;
    CGQuestInfo::m_questText[0] = 0;
    CGQuestInfo::m_questLogText[0] = 0;
    CGQuestInfo::m_progressText[0] = 0;
    CGQuestInfo::m_rewardText[0] = 0;
    CGQuestInfo::m_suggestedGroupNum = 0;
    CGQuestInfo::m_autoLaunched = 0;
    CGQuestInfo::m_questFlags = QUEST_TEMPLATE_FLAGS::QUEST_FLAG_NONE;
}

void CGQuestInfo::ClearQuestItems() {
    for (int32_t i = 0; i < MAX_REQUIRED_ITEMS; i++) {
        CGQuestInfo::m_questItems[i].m_reward.itemID = 0;
        CGQuestInfo::m_questItems[i].m_reward.displayID = 0;
        CGQuestInfo::m_questItems[i].m_reward.count = 0;
        CGQuestInfo::m_questItems[i].m_choice.itemID = 0;
        CGQuestInfo::m_questItems[i].m_choice.displayID = 0;
        CGQuestInfo::m_questItems[i].m_choice.count = 0;
        CGQuestInfo::m_questItems[i].m_required.itemID = 0;
        CGQuestInfo::m_questItems[i].m_required.displayID = 0;
        CGQuestInfo::m_questItems[i].m_required.count = 0;
    }
}

void CGQuestInfo::SetState(WOWGUID npc, WOWGUID inform, QUEST_STATE state, const char* text, int32_t questId, int32_t startCheat) {
    STORM_ASSERT(state < QUEST_STATE_NUM_TYPES);

    CGObject_C* object = ClntObjMgrObjectPtr(npc, TYPE_OBJECT, __FILE__, __LINE__);

    if (!object || !(object->m_obj->m_type & (TYPE_ITEM | TYPE_UNIT | TYPE_GAMEOBJECT))) {
        return;
    }

    if (!state) {
        CGQuestInfo::ClearState();
    }

    char buffer[3000];
    WOWGUID player = ClntObjMgrGetActivePlayer();
    QuestParserParseText(text, buffer, sizeof(buffer), player, nullptr, 0);

    if (!buffer[0]) {
        SStrCopy(buffer, " ", sizeof(buffer));
    }

    switch (state) {
        case QUEST_GREETING:
            SStrCopy(CGQuestInfo::m_greetingText, buffer, sizeof(CGQuestInfo::m_greetingText));
            break;

        case QUEST_OFFER:
            SStrCopy(CGQuestInfo::m_questText, buffer, sizeof(CGQuestInfo::m_questText));
            break;

        case QUEST_ACCEPTED:
            SStrCopy(CGQuestInfo::m_progressText, buffer, sizeof(CGQuestInfo::m_progressText));
            break;

        case QUEST_REWARD:
            SStrCopy(CGQuestInfo::m_rewardText, buffer, sizeof(CGQuestInfo::m_rewardText));
            break;

        default:
            break;
    }

    CGQuestInfo::m_state = state;
    CGQuestInfo::m_currentQuest = questId;
    CGQuestInfo::m_startQuestCheat = startCheat;

    if (!(object->m_obj->m_type & TYPE_GAMEOBJECT) || npc != CGGameUI::m_interactTarget) {
        CGGameUI::SetInteractTarget(npc);
    }

    CGQuestInfo::m_npc = npc;
    CGQuestInfo::m_npcInform = inform;
    CGQuestInfo::m_lastChosenItem = 0;
    CGQuestInfo::m_responseSent = 0;
}

void CGQuestInfo::SetLogDescription(const char* text) {
    if (!text || !*text) {
        CGQuestInfo::m_questLogText[0] = 0;
        return;
    }

    char buffer[3000];
    WOWGUID player = ClntObjMgrGetActivePlayer();
    QuestParserParseText(text, buffer, sizeof(buffer), player, nullptr, 0);
    SStrCopy(CGQuestInfo::m_questLogText, buffer, sizeof(CGQuestInfo::m_questLogText));
}

void CGQuestInfo::AddReward(const char* title, const uint32_t* choiceItems, const uint32_t* choiceDisplays, const uint32_t* choiceCounts, int32_t numChoice, const uint32_t* rewardItems, const uint32_t* rewardDisplays, const uint32_t* rewardCounts, int32_t numReward, int32_t money, int32_t xp, uint32_t honor, float honorMultiplier, int32_t spell, int32_t spellCast, int32_t autoLaunched, int32_t suggestedGroupNum, int32_t rewardTitle, int32_t talents, int32_t arenaPoints, uint32_t factionMask, const uint32_t* factionIDs, const uint32_t* factionValues, const uint32_t* factionOverrides, uint32_t questFlags) {
    STORM_ASSERT(numChoice <= 6);
    STORM_ASSERT(numReward <= 6);

    CGQuestInfo::ClearQuestItems();
    int32_t i = 0;

    for (; i < numChoice; i++) {
        CGQuestInfo::m_questItems[i].m_choice.itemID = choiceItems[i];
        CGQuestInfo::m_questItems[i].m_choice.displayID = choiceDisplays[i];
        CGQuestInfo::m_questItems[i].m_choice.count = choiceCounts[i];
    }

    for (; i < MAX_REQUIRED_ITEMS; i++) {
        CGQuestInfo::m_questItems[i].m_choice.itemID = 0;
        CGQuestInfo::m_questItems[i].m_choice.displayID = 0;
        CGQuestInfo::m_questItems[i].m_choice.count = 1;
    }

    i = 0;

    for (; i < numReward; i++) {
        CGQuestInfo::m_questItems[i].m_reward.itemID = rewardItems[i];
        CGQuestInfo::m_questItems[i].m_reward.displayID = rewardDisplays[i];
        CGQuestInfo::m_questItems[i].m_reward.count = rewardCounts[i];
    }

    for (; i < MAX_REQUIRED_ITEMS; i++) {
        CGQuestInfo::m_questItems[i].m_reward.itemID = 0;
        CGQuestInfo::m_questItems[i].m_reward.displayID = 0;
        CGQuestInfo::m_questItems[i].m_reward.count = 1;
    }

    if (title) {
        SStrCopy(CGQuestInfo::m_questTitle, *title ? title : " ", sizeof(CGQuestInfo::m_questTitle));
    }

    CGQuestInfo::m_autoLaunched = autoLaunched;

    if (money < 0) {
        CGQuestInfo::m_rewardMoney = 0;
        CGQuestInfo::m_requiredMoney = -money;
    } else {
        CGQuestInfo::m_rewardMoney = money;
        CGQuestInfo::m_requiredMoney = 0;
    }

    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (player && static_cast<int32_t>(player->Fields().unitFieldLevel) < static_cast<int32_t>(player->PlayerData().m_playerFieldMaxLevel)) {
        CGQuestInfo::m_rewardXP = xp;
    } else {
        CGQuestInfo::m_rewardXP = 0;
    }

    CGQuestInfo::m_rewardHonorMultiplier = honorMultiplier;
    CGQuestInfo::m_rewardSpell = spell;
    CGQuestInfo::m_rewardHonor = honor;
    CGQuestInfo::m_rewardTalents = talents;
    CGQuestInfo::m_rewardSpellCast = spellCast;
    CGQuestInfo::m_rewardTitle = rewardTitle;
    CGQuestInfo::m_rewardArenaPoints = arenaPoints;
    CGQuestInfo::m_rewardFactionMask = factionMask;

    for (uint32_t j = 0; j < QUEST_REPUTATION_REWARDS; j++) {
        CGQuestInfo::m_rewardFactionIDs[j] = factionIDs[j];
    }

    for (uint32_t j = 0; j < QUEST_REPUTATION_REWARDS; j++) {
        CGQuestInfo::m_rewardFactionValues[j] = factionValues[j];
    }

    for (uint32_t j = 0; j < QUEST_REPUTATION_REWARDS; j++) {
        CGQuestInfo::m_rewardFactionOverrides[j] = factionOverrides[j];
    }

    CGQuestInfo::ProcessQuestLogRewardFactions();
    CGQuestInfo::m_suggestedGroupNum = suggestedGroupNum;
    CGQuestInfo::m_questFlags = questFlags;

    if (CGQuestInfo::m_state == QUEST_OFFER) {
        FrameScript_SignalEvent(SCRIPT_EVENT_QUEST_DETAIL, nullptr);
    } else {
        FrameScript_SignalEvent(SCRIPT_EVENT_QUEST_COMPLETE, nullptr);
    }
}

void CGQuestInfo::InitRewRepFields(uint32_t index, int32_t faction, int32_t value, int32_t override) {
    if (index < QUEST_REPUTATION_REWARDS) {
        CGQuestInfo::m_rewardFactionIDs[index] = faction;
        CGQuestInfo::m_rewardFactionValues[index] = value;
        CGQuestInfo::m_rewardFactionOverrides[index] = override;
    }
}

void CGQuestInfo::InitRewRepShowMask(uint32_t mask) {
    CGQuestInfo::m_rewardFactionMask = mask;
}

void ProcessQuestRewardFactions(int32_t factionId, int32_t amount, int32_t upperRank, int32_t lowerRank, int32_t source, int32_t noSpillover) {
    FactionRec* faction = g_factionDB.GetRecord(factionId);

    if (!faction) {
        return;
    }

    int32_t current = GetRepListRepValue(factionId);
    int32_t result = current + amount;

    if (amount <= 0) {
        if (lowerRank >= 0) {
            int32_t limit = 100 * CGReputationInfo::m_reactionThresholds[lowerRank];
            int32_t floor = current >= limit ? limit : current;

            if (result <= floor) {
                if (current < limit) {
                    return;
                }

                result = limit;
            }
        }
    } else if (upperRank >= 0) {
        int32_t limit = 100 * CGReputationInfo::m_reactionThresholds[upperRank + 1] - 100;
        int32_t ceiling = current <= limit ? limit : current;

        if (result >= ceiling) {
            if (current > limit) {
                return;
            }

            result = limit;
        }
    }

    if (result == current || static_cast<uint32_t>(CGQuestInfo::m_numRewardFactions) >= MAX_QUEST_REWARD_FACTIONS) {
        return;
    }

    CGQuestInfo::m_rewardFactionAmounts[CGQuestInfo::m_numRewardFactions] = amount;
    CGQuestInfo::m_rewardFactionList[CGQuestInfo::m_numRewardFactions] = factionId;
    CGQuestInfo::m_numRewardFactions++;

    if (noSpillover) {
        return;
    }

    int32_t parent = faction->m_parentFactionID;

    if (parent && parent != source) {
        float spill = amount * faction->m_parentFactionMod[1];

        if (spill != 0.0f) {
            ProcessQuestRewardFactions(parent, static_cast<int32_t>(spill), faction->m_parentFactionCap[1], -1, faction->m_ID, 0);
        }
    }

    TSGrowableArray<const FactionRec*>* children = CGReputationInfo::GetFactionChildren(faction->m_ID);

    if (!children) {
        return;
    }

    for (uint32_t i = children->m_count; i; i--) {
        const FactionRec* child = children->m_data[i - 1];

        if (child->m_ID == source) {
            continue;
        }

        float spill = amount * child->m_parentFactionMod[0];

        if (spill != 0.0f) {
            ProcessQuestRewardFactions(child->m_ID, static_cast<int32_t>(spill), child->m_parentFactionCap[0], -1, faction->m_ID, 0);
        }
    }
}

void CGQuestInfo::ProcessQuestLogRewardFactions() {
    CGQuestInfo::m_numRewardFactions = 0;

    for (uint32_t i = 0; i < MAX_QUEST_REWARD_FACTIONS; i++) {
        CGQuestInfo::m_rewardFactionList[i] = 0;
    }

    for (uint32_t i = 0; i < MAX_QUEST_REWARD_FACTIONS; i++) {
        CGQuestInfo::m_rewardFactionAmounts[i] = 0;
    }

    for (uint32_t i = 0; i < QUEST_REPUTATION_REWARDS; i++) {
        FactionRec* faction = g_factionDB.GetRecord(CGQuestInfo::m_rewardFactionIDs[i]);

        if (!faction) {
            continue;
        }

        int32_t value = CGQuestInfo::m_rewardFactionValues[i];
        QuestFactionRewardRec* reward = g_questFactionRewardDB.GetRecord((value < 0) + 1);
        uint32_t index = abs(value);

        if (!reward || index >= NUM_QUEST_FACTION_REWARD_DIFFICULTIES || !reward->m_difficulty[index]) {
            continue;
        }

        int32_t amount = CGQuestInfo::m_rewardFactionOverrides[i];

        if (!amount) {
            amount = 100 * reward->m_difficulty[index];
        }

        ProcessQuestRewardFactions(faction->m_ID, amount, -1, -1, 0, (CGQuestInfo::m_rewardFactionMask & s_rewardFactionMaskBits[i]) != 0);
    }
}

static void QuestItemStatsCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    if (!success) {
        return;
    }

    WOWGUID none = { 0 };

    if (g_itemDBCache.GetRecord(id, none, nullptr, nullptr, false)) {
        FrameScript_SignalEvent(SCRIPT_EVENT_QUEST_ITEM_UPDATE, nullptr);
    }
}

void CGQuestInfo::AddQuest(int32_t questId, const char* title, int32_t level, int32_t flags, int32_t turnIn, int32_t repeatable) {
    STORM_ASSERT(m_state == QUEST_GREETING);
    STORM_ASSERT((m_numQuests + m_numInProgress) < (QUESTGIVER_MAX_QUEST_COUNT));

    if (static_cast<uint32_t>(CGQuestInfo::m_numQuests) >= QUESTGIVER_MAX_QUEST_COUNT) {
        return;
    }

    CGQuestInfo::m_availableQuests[CGQuestInfo::m_numQuests].m_questID = questId;
    CGQuestInfo::m_availableQuests[CGQuestInfo::m_numQuests].m_level = level;
    CGQuestInfo::m_availableQuests[CGQuestInfo::m_numQuests].m_flags = flags;

    if (title) {
        SStrCopy(CGQuestInfo::m_availableQuests[CGQuestInfo::m_numQuests].m_title, title, sizeof(CGQuestInfo::m_availableQuests[0].m_title));
    }

    CGQuestInfo::m_availableQuests[CGQuestInfo::m_numQuests].m_turnIn = turnIn;
    CGQuestInfo::m_availableQuests[CGQuestInfo::m_numQuests].m_repeatable = repeatable;
    CGQuestInfo::m_numQuests++;
}

void CGQuestInfo::AddQuestInProgress(int32_t questId, const char* title, int32_t level, int32_t flags, int32_t repeatable) {
    STORM_ASSERT(m_state == QUEST_GREETING);
    STORM_ASSERT((m_numQuests + m_numInProgress) < (QUESTGIVER_MAX_QUEST_COUNT - 1));

    if (static_cast<uint32_t>(CGQuestInfo::m_numInProgress) >= QUESTGIVER_MAX_QUEST_COUNT) {
        return;
    }

    CGQuestInfo::m_inProgressQuests[CGQuestInfo::m_numInProgress].m_questID = questId;
    CGQuestInfo::m_inProgressQuests[CGQuestInfo::m_numInProgress].m_level = level;
    CGQuestInfo::m_inProgressQuests[CGQuestInfo::m_numInProgress].m_flags = flags;

    if (title) {
        SStrCopy(CGQuestInfo::m_inProgressQuests[CGQuestInfo::m_numInProgress].m_title, title, sizeof(CGQuestInfo::m_inProgressQuests[0].m_title));
    }

    CGQuestInfo::m_inProgressQuests[CGQuestInfo::m_numInProgress].m_turnIn = 0;
    CGQuestInfo::m_inProgressQuests[CGQuestInfo::m_numInProgress].m_repeatable = repeatable;
    CGQuestInfo::m_numInProgress++;
}

void CGQuestInfo::EndQuestList() {
    FrameScript_SignalEvent(SCRIPT_EVENT_QUEST_GREETING, nullptr);
}

void CGQuestInfo::AddItemRequest(const char* title, const uint32_t* itemIds, const uint32_t* itemCounts, const uint32_t* itemDisplays, int32_t numItems, int32_t requiredMoney, BOOL canComplete, int32_t autoLaunched, int32_t suggestedGroupNum, uint32_t questFlags) {
    STORM_ASSERT(numItems <= 6);

    int32_t i = 0;

    for (; i < numItems; i++) {
        CGQuestInfo::m_questItems[i].m_required.itemID = itemIds[i];
        CGQuestInfo::m_questItems[i].m_required.displayID = itemDisplays[i];
        CGQuestInfo::m_questItems[i].m_required.count = itemCounts[i];
    }

    for (; i < MAX_REQUIRED_ITEMS; i++) {
        CGQuestInfo::m_questItems[i].m_required.itemID = 0;
        CGQuestInfo::m_questItems[i].m_required.displayID = 0;
        CGQuestInfo::m_questItems[i].m_required.count = 1;
    }

    if (title) {
        if (*title) {
            SStrCopy(CGQuestInfo::m_questTitle, title, sizeof(CGQuestInfo::m_questTitle));
        } else {
            SStrCopy(CGQuestInfo::m_questTitle, " ", sizeof(CGQuestInfo::m_questTitle));
        }
    }

    CGQuestInfo::m_requiredMoney = requiredMoney;
    CGQuestInfo::m_canComplete = canComplete;
    CGQuestInfo::m_autoLaunched = autoLaunched;
    CGQuestInfo::m_suggestedGroupNum = suggestedGroupNum;
    CGQuestInfo::m_questFlags = questFlags;
    FrameScript_SignalEvent(SCRIPT_EVENT_QUEST_PROGRESS, nullptr);
}

int32_t CGQuestInfo::GetNumQuestChoices() {
    int32_t count = 0;

    for (uint32_t i = 0; i < MAX_REQUIRED_ITEMS; i++) {
        if (!CGQuestInfo::m_questItems[i].m_choice.itemID) {
            break;
        }

        count++;
    }

    return count;
}

int32_t CGQuestInfo::GetQuestItemID(const char* type, uint32_t index) {
    if (index > MAX_REQUIRED_ITEMS) {
        return 0;
    }

    if (!SStrCmpI(type, "reward", STORM_MAX_STR)) {
        return CGQuestInfo::m_questItems[index].m_reward.itemID;
    }

    if (!SStrCmpI(type, "choice", STORM_MAX_STR)) {
        return CGQuestInfo::m_questItems[index].m_choice.itemID;
    }

    if (SStrCmpI(type, "required", STORM_MAX_STR)) {
        return 0;
    }

    return CGQuestInfo::m_questItems[index].m_required.itemID;
}

bool CGQuestInfo::IsQuestCompleteAt(uint32_t index) {
    if (index >= CGQuestInfo::m_numInProgress) {
        return false;
    }

    uint32_t logIndex = CGQuestLog::GetQuestIndex(CGQuestInfo::m_inProgressQuests[index].m_questID) - 1;
    return CGQuestLog::IsQuestCompleteEx(logIndex, 1) || CGQuestLog::HasNoObjectives(logIndex);
}

BOOL CGQuestInfo::IsCompletable() {
    if (!CGQuestInfo::m_canComplete) {
        return 0;
    }

    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (!player) {
        return 0;
    }

    for (uint32_t i = 0; i < MAX_REQUIRED_ITEMS; i++) {
        int32_t itemId = CGQuestInfo::m_questItems[i].m_required.itemID;

        if (!itemId) {
            return 1;
        }

        if (player->State().m_items.m_bag.GetItemTypeCount(itemId, BAG_SEARCH_BANK) < CGQuestInfo::m_questItems[i].m_required.count) {
            return 0;
        }
    }

    return 1;
}

void CGQuestInfo::QueryQuest(uint32_t index) {
    if (index > CGQuestInfo::m_numQuests || CGQuestInfo::m_responseSent) {
        return;
    }

    if (!ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__)) {
        return;
    }

    if (CGQuestInfo::m_availableQuests[index].m_turnIn) {
        CGPlayer_C::CompleteQuest(CGQuestInfo::m_npc, CGQuestInfo::m_availableQuests[index].m_questID);
    } else {
        CGPlayer_C::QueryQuest(CGQuestInfo::m_npc, CGQuestInfo::m_availableQuests[index].m_questID);
    }

    CGQuestInfo::m_responseSent = 1;
}

void CGQuestInfo::CompleteQuest(uint32_t index) {
    if (index > CGQuestInfo::m_numInProgress || CGQuestInfo::m_responseSent) {
        return;
    }

    if (!ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__)) {
        return;
    }

    CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_QUEST_COMPLETION);
    CGPlayer_C::CompleteQuest(CGQuestInfo::m_npc, CGQuestInfo::m_inProgressQuests[index].m_questID);
    CGQuestInfo::m_responseSent = 1;
}

void CGQuestInfo::AcceptQuest() {
    if (CGQuestInfo::m_state != QUEST_OFFER) {
        return;
    }

    if (!ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__) || CGQuestInfo::m_responseSent) {
        return;
    }

    CGPlayer_C::AcceptQuest(CGQuestInfo::m_npcInform ? CGQuestInfo::m_npcInform : CGQuestInfo::m_npc, CGQuestInfo::m_currentQuest, CGQuestInfo::m_startQuestCheat);
    CGQuestInfo::m_startQuestCheat = 0;
    CGQuestInfo::m_responseSent = 1;

    if (!CGQuestInfo::m_npc) {
        return;
    }

    WOWGUID npc = CGQuestInfo::m_npc;
    CGQuestInfo::m_npc = WOWGUID();
    CGQuestInfo::m_npcInform = WOWGUID();

    if (!CGGossipInfo::s_gossip) {
        CGGameUI::ClearInteractTarget(npc, 0);
    }

    FrameScript_SignalEvent(SCRIPT_EVENT_QUEST_FINISHED, nullptr);
}

void CGQuestInfo::DeclineQuest() {
    if (CGQuestInfo::m_responseSent) {
        return;
    }

    CGObject_C* object = ClntObjMgrObjectPtr(CGQuestInfo::m_npc, TYPE_OBJECT, __FILE__, __LINE__);

    if (!object) {
        return;
    }

    if ((object->m_obj->m_type & TYPE_UNIT) && (Unit::From(object).Fields().unitNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_GOSSIP) && ClntObjMgrGetActivePlayerObj()) {
        CGPlayer_C::TalkToGossip(CGQuestInfo::m_npc);
        CGQuestInfo::m_responseSent = 1;
        return;
    }

    uint32_t type = object->m_obj->m_type;

    if ((type & (TYPE_ITEM | TYPE_PLAYER)) || CGQuestInfo::m_autoLaunched) {
        CGQuestInfo::QuestGiverFinished(0, CGQuestInfo::m_currentQuest, 1);
        return;
    }

    if (type & TYPE_GAMEOBJECT) {
        object->OnRightClick();
    } else {
        CDataStore hello;
        hello.Put(static_cast<uint32_t>(CMSG_QUEST_GIVER_HELLO));
        hello.Put(CGQuestInfo::m_npc.m_guid);
        hello.Finalize();
        ClientServices::Send2(&hello);
    }

    CGQuestInfo::m_responseSent = 1;
}

void CGQuestInfo::GiveQuestItems() {
    if (CGQuestInfo::m_state != QUEST_ACCEPTED || CGQuestInfo::m_responseSent) {
        return;
    }

    if (!ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__)) {
        return;
    }

    CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_QUEST_COMPLETION);
    CGPlayer_C::GiveQuestItems(CGQuestInfo::m_npc, CGQuestInfo::m_currentQuest);
    CGQuestInfo::m_responseSent = 1;
}

int32_t CGQuestInfo::GetReward(int32_t choice) {
    if (CGQuestInfo::m_state != QUEST_REWARD) {
        return 1;
    }

    if (!ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__) || CGQuestInfo::m_responseSent) {
        return 1;
    }

    int32_t numChoices = CGQuestInfo::GetNumQuestChoices();

    if (numChoices > 0) {
        if (choice >= numChoices || choice < 0) {
            return 0;
        }

        CGQuestInfo::m_lastChosenItem = CGQuestInfo::m_questItems[choice].m_choice.itemID;
    }

    CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_QUEST_COMPLETION);
    CGPlayer_C::GetQuestReward(CGQuestInfo::m_npc, CGQuestInfo::m_currentQuest, choice <= 0 ? 0 : choice);
    CGQuestInfo::m_responseSent = 1;
    return 1;
}

int32_t CGQuestInfo::QuestItemInfo(const char* type, uint32_t index, char* name, uint32_t nameSize, char* texture, uint32_t textureSize, int32_t* count, int32_t* quality, int32_t* usable) {
    *name = 0;
    *texture = 0;
    *count = 1;
    *quality = 0;
    *usable = 1;

    if (index > MAX_REQUIRED_ITEMS) {
        return 0;
    }

    int32_t itemId;
    int32_t displayId;

    if (!SStrCmpI(type, "reward", STORM_MAX_STR)) {
        itemId = CGQuestInfo::m_questItems[index].m_reward.itemID;
        displayId = CGQuestInfo::m_questItems[index].m_reward.displayID;
        *count = CGQuestInfo::m_questItems[index].m_reward.count;
    } else if (!SStrCmpI(type, "choice", STORM_MAX_STR)) {
        itemId = CGQuestInfo::m_questItems[index].m_choice.itemID;
        displayId = CGQuestInfo::m_questItems[index].m_choice.displayID;
        *count = CGQuestInfo::m_questItems[index].m_choice.count;
    } else if (!SStrCmpI(type, "required", STORM_MAX_STR)) {
        itemId = CGQuestInfo::m_questItems[index].m_required.itemID;
        displayId = CGQuestInfo::m_questItems[index].m_required.displayID;
        *count = CGQuestInfo::m_questItems[index].m_required.count;
    } else {
        return 0;
    }

    ItemStats_C* stats = g_itemDBCache.GetRecord(itemId, CGQuestInfo::m_npc, QuestItemStatsCallback, nullptr, false);

    if (stats) {
        SStrCopy(name, stats->m_name[0], nameSize);
        *quality = stats->m_inventoryType ? stats->m_quality : -1;
    }

    Items::GetInventoryArtPath(s_questItemTexture, sizeof(s_questItemTexture), displayId);
    SStrCopy(texture, s_questItemTexture, textureSize);

    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));
    int32_t error;

    if (player && stats && !player->CanUseItem(stats, error)) {
        *usable = 0;
    }

    return 1;
}

void CGQuestInfo::EnterWorld() {
    CGQuestInfo::m_npc = WOWGUID{ 0 };
    CGQuestInfo::m_npcInform = WOWGUID{ 0 };
    CGQuestInfo::m_state = QUEST_GREETING;
    CGQuestInfo::m_currentQuest = 0;
    CGQuestInfo::m_canComplete = 0;
    CGQuestInfo::m_autoLaunched = 0;
    CGQuestInfo::m_requiredMoney = 0;
    CGQuestInfo::m_lastChosenItem = 0;
    CGQuestInfo::m_questFlags = QUEST_TEMPLATE_FLAGS::QUEST_FLAG_NONE;
    CGQuestInfo::ClearState();
    CGQuestInfo::ClearQuestItems();
}

void CGQuestInfo::ConfirmAcceptQuest(int32_t questId, const char* title, const WOWGUID* guid) {
    CGQuestInfo::m_pendingQuest = questId;
    NameCache* nc = g_nameDBCache.GetRecord(guid->m_guid, WOWGUID{ 0 }, nullptr, nullptr, false);

    STORM_ASSERT(nc);

    if (nc) {
        FrameScript_SignalEvent(SCRIPT_EVENT_QUEST_ACCEPT_CONFIRM, "%s%s", nc->m_name, title);
    }
}

void CGQuestInfo::LeaveWorld() {
    CGQuestInfo::QuestGiverFinished(0, CGQuestInfo::m_currentQuest, 1);
}

static int32_t Script_QuestChooseRewardError(lua_State* L) {
    CGGameUI::DisplayError(ERR_QUEST_MUST_CHOOSE);
    return 0;
}

static int32_t Script_GetTitleText(lua_State* L) {
    lua_pushstring(L, CGQuestInfo::m_questTitle);
    return 1;
}

static int32_t Script_GetGreetingText(lua_State* L) {
    lua_pushstring(L, CGQuestInfo::m_greetingText);
    return 1;
}

static int32_t Script_GetQuestText(lua_State* L) {
    lua_pushstring(L, CGQuestInfo::m_questText);
    return 1;
}

static int32_t Script_GetObjectiveText(lua_State* L) {
    lua_pushstring(L, CGQuestInfo::m_questLogText);
    return 1;
}

static int32_t Script_GetProgressText(lua_State* L) {
    lua_pushstring(L, CGQuestInfo::m_progressText);
    return 1;
}

static int32_t Script_GetRewardText(lua_State* L) {
    lua_pushstring(L, CGQuestInfo::m_rewardText);
    return 1;
}

static int32_t Script_GetRewardTalents(lua_State* L) {
    lua_pushinteger(L, CGQuestInfo::m_rewardTalents);
    return 1;
}

static int32_t Script_GetNumAvailableQuests(lua_State* L) {
    lua_pushnumber(L, CGQuestInfo::GetNumQuests());
    return 1;
}

static int32_t Script_GetNumActiveQuests(lua_State* L) {
    lua_pushnumber(L, CGQuestInfo::GetNumQuestsInProgress());
    return 1;
}

static int32_t Script_GetRewardMoney(lua_State* L) {
    lua_pushnumber(L, CGQuestInfo::m_rewardMoney);
    return 1;
}

static int32_t Script_GetRewardXP(lua_State* L) {
    lua_pushnumber(L, CGQuestInfo::m_rewardXP);
    return 1;
}

static int32_t Script_GetRewardHonor(lua_State* L) {
    lua_pushinteger(L, CGQuestInfo::m_rewardHonor / 10);
    return 1;
}

static int32_t Script_GetQuestMoneyToGet(lua_State* L) {
    lua_pushnumber(L, CGQuestInfo::m_requiredMoney);
    return 1;
}

static int32_t Script_GetSuggestedGroupNum(lua_State* L) {
    lua_pushnumber(L, CGQuestInfo::m_suggestedGroupNum);
    return 1;
}

static int32_t Script_GetMaxDailyQuests(lua_State* L) {
    lua_pushnumber(L, MAX_DAILY_QUESTS);
    return 1;
}

static int32_t Script_GetRewardArenaPoints(lua_State* L) {
    lua_pushnumber(L, CGQuestInfo::m_rewardArenaPoints);
    return 1;
}

static int32_t Script_QuestGetAutoAccept(lua_State* L) {
    if (CGQuestInfo::m_questFlags & QUEST_TEMPLATE_FLAGS::QUEST_FLAG_AUTO_ACCEPT) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_QuestIsDaily(lua_State* L) {
    if (CGQuestInfo::m_questFlags & QUEST_TEMPLATE_FLAGS::QUEST_FLAG_DAILY) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_QuestIsWeekly(lua_State* L) {
    if (CGQuestInfo::m_questFlags & QUEST_TEMPLATE_FLAGS::QUEST_FLAG_WEEKLY) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_QuestFlagsPVP(lua_State* L) {
    if (s_isPvPRealm || !(CGQuestInfo::m_questFlags & QUEST_TEMPLATE_FLAGS::QUEST_FLAG_PVP)) {
        lua_pushnil(L);
        return 1;
    }

    lua_pushnumber(L, 1.0);
    return 1;
}

static int32_t Script_ConfirmAcceptQuest(lua_State* L) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_QUEST_CONFIRM_ACCEPT));
    msg.Put(CGQuestInfo::m_pendingQuest);
    msg.Finalize();
    ClientServices::Send2(&msg);
    return 0;
}

static int32_t Script_GetNumQuestRewards(lua_State* L) {
    uint32_t count = 0;

    for (uint32_t i = 0; i < MAX_REQUIRED_ITEMS; i++) {
        if (!CGQuestInfo::m_questItems[i].m_reward.itemID) {
            break;
        }

        count++;
    }

    lua_pushnumber(L, count);
    return 1;
}

static int32_t Script_GetNumQuestChoices(lua_State* L) {
    uint32_t count = 0;

    for (uint32_t i = 0; i < MAX_REQUIRED_ITEMS; i++) {
        if (!CGQuestInfo::m_questItems[i].m_choice.itemID) {
            break;
        }

        count++;
    }

    lua_pushnumber(L, count);
    return 1;
}

static int32_t Script_GetNumQuestItems(lua_State* L) {
    uint32_t count = 0;

    for (uint32_t i = 0; i < MAX_REQUIRED_ITEMS; i++) {
        if (!CGQuestInfo::m_questItems[i].m_required.displayID) {
            break;
        }

        count++;
    }

    lua_pushnumber(L, count);
    return 1;
}

static int32_t Script_GetAvailableTitle(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: GetAvailableTitle(index)");
        return 0;
    }

    uint32_t index = static_cast<uint32_t>(lua_tonumber(L, 1)) - 1;

    if (index < CGQuestInfo::GetNumQuests()) {
        lua_pushstring(L, CGQuestInfo::GetAvailableQuest(index).m_title);
    } else {
        lua_pushstring(L, nullptr);
    }

    return 1;
}

static int32_t Script_GetAvailableLevel(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: GetGetAvailableLevel(index)");
        return 0;
    }

    uint32_t index = static_cast<uint32_t>(lua_tonumber(L, 1)) - 1;
    int32_t level;

    if (index < CGQuestInfo::GetNumQuests()) {
        level = CGQuestInfo::GetAvailableQuest(index).m_level;
    } else {
        level = 0;
    }

    lua_pushnumber(L, level);
    return 1;
}

static int32_t Script_GetActiveLevel(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: GetGetActiveLevel(index)");
        return 0;
    }

    uint32_t index = static_cast<uint32_t>(lua_tonumber(L, 1)) - 1;
    int32_t level;

    if (index < CGQuestInfo::GetNumQuestsInProgress()) {
        level = CGQuestInfo::GetQuestInProgress(index).m_level;
    } else {
        level = 0;
    }

    lua_pushnumber(L, level);
    return 1;
}

static int32_t Script_GetDailyQuestsCompleted(lua_State* L) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));
    int32_t count = 0;

    if (player) {
        for (uint32_t i = 0; i < MAX_DAILY_QUESTS; i++) {
            if (player->PlayerData().m_playerFieldDailyQuests1[i]) {
                count++;
            }
        }
    }

    lua_pushnumber(L, count);
    return 1;
}

static int32_t Script_GetActiveTitle(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: GetActiveTitle(index)");
        return 0;
    }

    uint32_t index = static_cast<uint32_t>(lua_tonumber(L, 1)) - 1;
    lua_pushstring(L, index < CGQuestInfo::GetNumQuestsInProgress() ? CGQuestInfo::GetQuestInProgress(index).m_title : nullptr);
    lua_pushboolean(L, CGQuestInfo::IsQuestCompleteAt(index));
    return 2;
}

static int32_t Script_GetQuestItemLink(lua_State* L) {
    if (!lua_isstring(L, 1) || !lua_isnumber(L, 2)) {
        luaL_error(L, "Usage: GetQuestItemLink(\"type\", index)");
        return 0;
    }

    int32_t index = static_cast<int32_t>(lua_tonumber(L, 2));
    int32_t itemId = CGQuestInfo::GetQuestItemID(lua_tostring(L, 1), index - 1);
    ItemStats_C* stats;
    WOWGUID none = { 0 };

    if (itemId && (stats = g_itemDBCache.GetRecord(itemId, none, nullptr, nullptr, false)) != nullptr) {
        lua_pushstring(L, CGTooltip::GetItemHyperlinkString(itemId, stats->m_quality, 0, 0, 0));
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_GetQuestBackgroundMaterial(lua_State* L) {
    CGObject_C* object = ClntObjMgrObjectPtr(CGQuestInfo::m_npc, TYPE_OBJECT, __FILE__, __LINE__);

    if (object) {
        int32_t material = 0;
        bool found = false;

        if (object->m_obj->m_type & TYPE_ITEM) {
            WOWGUID none = { 0 };
            ItemStats_C* stats = g_itemDBCache.GetRecord(object->m_obj->m_entryID, none, nullptr, nullptr, false);

            if (stats) {
                material = stats->m_pageMaterial;
                found = true;
            }
        } else if (object->m_obj->m_type & TYPE_GAMEOBJECT) {
            material = GameObjects::GetPageTextMaterial(GameObject::From(object));
            found = true;
        }

        if (found && material > 0) {
            PageTextMaterialRec* rec = g_pageTextMaterialDB.GetRecord(material);

            if (rec) {
                lua_pushstring(L, rec->m_name);
                return 1;
            }
        }
    }

    lua_pushnil(L);
    return 1;
}

static int32_t Script_CloseQuest(lua_State* L) {
    CGQuestInfo::QuestGiverFinished(0, CGQuestInfo::m_currentQuest, 1);
    return 0;
}

static int32_t Script_IsAvailableQuestTrivial(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: IsAvailableQuestTrivial(index)");
        return 0;
    }

    uint32_t index = static_cast<uint32_t>(lua_tonumber(L, 1)) - 1;
    int32_t level = index < CGQuestInfo::GetNumQuests() ? CGQuestInfo::GetAvailableQuest(index).m_level : 0;

    if (CGQuestInfo::IsLowLevel(level)) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_IsActiveQuestTrivial(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: IsActiveQuestTrivial(index)");
        return 0;
    }

    uint32_t index = static_cast<uint32_t>(lua_tonumber(L, 1)) - 1;
    int32_t level = index < CGQuestInfo::GetNumQuestsInProgress() ? CGQuestInfo::GetQuestInProgress(index).m_level : 0;

    if (CGQuestInfo::IsLowLevel(level)) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_SelectAvailableQuest(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: SelectAvailableQuest(index)");
        return 0;
    }

    CGQuestInfo::QueryQuest(static_cast<uint32_t>(lua_tonumber(L, 1)) - 1);
    return 0;
}

static int32_t Script_SelectActiveQuest(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: SelectActiveQuest(index)");
        return 0;
    }

    CGQuestInfo::CompleteQuest(static_cast<uint32_t>(lua_tonumber(L, 1)) - 1);
    return 0;
}

static int32_t Script_AcceptQuest(lua_State* L) {
    CGQuestInfo::AcceptQuest();
    return 0;
}

static int32_t Script_DeclineQuest(lua_State* L) {
    CGQuestInfo::DeclineQuest();
    return 0;
}

static int32_t Script_IsQuestCompletable(lua_State* L) {
    if (CGQuestInfo::IsCompletable()) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_CompleteQuest(lua_State* L) {
    CGQuestInfo::GiveQuestItems();
    return 0;
}

static int32_t Script_GetQuestReward(lua_State* L) {
    int32_t choice = -1;

    if (lua_isnumber(L, 1)) {
        choice = static_cast<int32_t>(lua_tonumber(L, 1)) - 1;
    }

    if (!CGQuestInfo::GetReward(choice)) {
        luaL_error(L, "Invalid reward choice in GetQuestReward([choice])");
        return 0;
    }

    return 0;
}

static int32_t Script_GetRewardSpell(lua_State* L) {
    int32_t spellId = CGQuestInfo::m_rewardSpell;

    if (spellId) {
        SpellRec spell;

        if (g_spellDB.GetRecord(spellId, &spell)) {
            SpellIconRec* icon = g_spellIconDB.GetRecord(spell.m_spellIconID);

            if (icon) {
                lua_pushstring(L, icon->m_textureFilename);
            } else {
                lua_pushnil(L);
            }

            lua_pushstring(L, spell.m_name_lang);

            if (spell.m_attributes & SPELL_ATTR0::SPELL_ATTR0_IS_TRADESKILL) {
                lua_pushnumber(L, 1.0);
            } else {
                lua_pushnil(L);
            }

            int32_t castId = CGQuestInfo::m_rewardSpellCast;
            bool learns = false;

            if (castId) {
                SpellRec cast;

                if (g_spellDB.GetRecord(castId, &cast)) {
                    for (uint32_t i = 0; i < NUM_SPELL_EFFECTS; i++) {
                        if (cast.m_effect[i] == SPELL_EFFECT_LEARN_SPELL || cast.m_effect[i] == SPELL_EFFECT_LEARN_PET_SPELL) {
                            learns = true;
                            break;
                        }
                    }
                }
            }

            if (learns) {
                lua_pushnumber(L, 1.0);
            } else {
                lua_pushnil(L);
            }

            return 4;
        }
    }

    lua_pushnil(L);
    lua_pushnil(L);
    lua_pushnil(L);
    lua_pushnil(L);
    return 4;
}

static int32_t Script_GetRewardTitle(lua_State* L) {
    int32_t titleId = CGQuestInfo::m_rewardTitle;
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));
    CharTitlesRec* title = g_charTitlesDB.GetRecord(titleId);

    if (!title) {
        lua_pushnil(L);
        return 1;
    }

    int32_t gender = player ? player->PlayerData().sex : UNITSEX_MALE;
    char format[256];
    format[0] = 0;

    if (gender == UNITSEX_FEMALE) {
        if (strcmp(title->m_name1, "")) {
            strcpy(format, title->m_name1);
        } else {
            strcpy(format, title->m_name);
        }
    } else {
        if (strcmp(title->m_name, "")) {
            strcpy(format, title->m_name);
        } else {
            strcpy(format, title->m_name1);
        }
    }

    char text[256];
    SStrPrintf(text, sizeof(text), format, player ? Units::GetUnitName(player, nullptr, 1) : "");
    lua_pushstring(L, text);
    return 1;
}

static int32_t Script_GetQuestItemInfo(lua_State* L) {
    char name[256];
    char texture[260];
    int32_t count;
    int32_t quality;
    int32_t usable;

    if (!lua_isstring(L, 1) || !lua_isnumber(L, 2) || !CGQuestInfo::QuestItemInfo(lua_tostring(L, 1), static_cast<int32_t>(lua_tonumber(L, 2)) - 1, name, sizeof(name), texture, sizeof(texture), &count, &quality, &usable)) {
        luaL_error(L, "Invalid quest item in GetQuestItemInfo(\"type\", index)");
        return 0;
    }

    lua_pushstring(L, name);
    lua_pushstring(L, texture);
    lua_pushnumber(L, count);
    lua_pushnumber(L, quality);

    if (usable) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 5;
}

static int32_t Script_GetQuestSpellLink(lua_State* L) {
    int32_t spellId = CGQuestInfo::m_rewardSpell;
    SpellRec spell;

    if (g_spellDB.GetRecord(spellId, &spell)) {
        lua_pushstring(L, CGTooltip::GetSpellLink(spellId));
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_GetAvailableQuestInfo(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: GetAvailableQuestInfo(index)");
        return 0;
    }

    uint32_t index = static_cast<uint32_t>(lua_tonumber(L, 1)) - 1;
    int32_t level = index < CGQuestInfo::GetNumQuests() ? CGQuestInfo::GetAvailableQuest(index).m_level : 0;

    if (CGQuestInfo::IsLowLevel(level)) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    index = static_cast<uint32_t>(lua_tonumber(L, 1)) - 1;

    if (index < CGQuestInfo::GetNumQuests() && (CGQuestInfo::GetAvailableQuest(index).m_flags & QUEST_TEMPLATE_FLAGS::QUEST_FLAG_DAILY)) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    index = static_cast<uint32_t>(lua_tonumber(L, 1)) - 1;

    if (index < CGQuestInfo::GetNumQuests() && CGQuestInfo::GetAvailableQuest(index).m_repeatable) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 3;
}

static FrameScript_Method s_ScriptFunctions[] = {
    { "CloseQuest", &Script_CloseQuest },
    { "GetTitleText", &Script_GetTitleText },
    { "GetGreetingText", &Script_GetGreetingText },
    { "GetQuestText", &Script_GetQuestText },
    { "GetObjectiveText", &Script_GetObjectiveText },
    { "GetProgressText", &Script_GetProgressText },
    { "GetRewardText", &Script_GetRewardText },
    { "GetNumAvailableQuests", &Script_GetNumAvailableQuests },
    { "GetNumActiveQuests", &Script_GetNumActiveQuests },
    { "GetAvailableTitle", &Script_GetAvailableTitle },
    { "GetActiveTitle", &Script_GetActiveTitle },
    { "GetAvailableLevel", &Script_GetAvailableLevel },
    { "GetActiveLevel", &Script_GetActiveLevel },
    { "IsAvailableQuestTrivial", &Script_IsAvailableQuestTrivial },
    { "IsActiveQuestTrivial", &Script_IsActiveQuestTrivial },
    { "SelectAvailableQuest", &Script_SelectAvailableQuest },
    { "SelectActiveQuest", &Script_SelectActiveQuest },
    { "AcceptQuest", &Script_AcceptQuest },
    { "DeclineQuest", &Script_DeclineQuest },
    { "IsQuestCompletable", &Script_IsQuestCompletable },
    { "CompleteQuest", &Script_CompleteQuest },
    { "GetQuestReward", &Script_GetQuestReward },
    { "GetRewardMoney", &Script_GetRewardMoney },
    { "GetRewardXP", &Script_GetRewardXP },
    { "GetRewardHonor", &Script_GetRewardHonor },
    { "GetRewardSpell", &Script_GetRewardSpell },
    { "GetQuestMoneyToGet", &Script_GetQuestMoneyToGet },
    { "GetNumQuestRewards", &Script_GetNumQuestRewards },
    { "GetNumQuestChoices", &Script_GetNumQuestChoices },
    { "GetNumQuestItems", &Script_GetNumQuestItems },
    { "GetQuestItemInfo", &Script_GetQuestItemInfo },
    { "GetQuestItemLink", &Script_GetQuestItemLink },
    { "GetQuestSpellLink", &Script_GetQuestSpellLink },
    { "QuestChooseRewardError", &Script_QuestChooseRewardError },
    { "ConfirmAcceptQuest", &Script_ConfirmAcceptQuest },
    { "GetQuestBackgroundMaterial", &Script_GetQuestBackgroundMaterial },
    { "GetSuggestedGroupNum", &Script_GetSuggestedGroupNum },
    { "QuestFlagsPVP", &Script_QuestFlagsPVP },
    { "QuestGetAutoAccept", &Script_QuestGetAutoAccept },
    { "GetDailyQuestsCompleted", &Script_GetDailyQuestsCompleted },
    { "GetMaxDailyQuests", &Script_GetMaxDailyQuests },
    { "GetRewardTitle", &Script_GetRewardTitle },
    { "GetRewardTalents", &Script_GetRewardTalents },
    { "GetRewardArenaPoints", &Script_GetRewardArenaPoints },
    { "GetAvailableQuestInfo", &Script_GetAvailableQuestInfo },
    { "QuestIsDaily", &Script_QuestIsDaily },
    { "QuestIsWeekly", &Script_QuestIsWeekly },
};

void QuestInfoRegisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_ScriptFunctions) / sizeof(s_ScriptFunctions[0]); i++) {
        FrameScript_RegisterFunction(s_ScriptFunctions[i].name, s_ScriptFunctions[i].method);
    }
}

void QuestInfoUnregisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_ScriptFunctions) / sizeof(s_ScriptFunctions[0]); i++) {
        FrameScript_UnregisterFunction(s_ScriptFunctions[i].name);
    }
}
