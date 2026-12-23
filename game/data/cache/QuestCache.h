#ifndef WOW_SOURCE_OBJECT_QUESTCACHE_H
#define WOW_SOURCE_OBJECT_QUESTCACHE_H

#include <cstddef>
#include <cstdint>

class CDataStore;

// Quest-template word copied through quest query, dialogue and gossip packets.
// Bits 0x2/0x4 are only tested together for quest-log completion state in this client.
enum QUEST_TEMPLATE_FLAGS : uint32_t {
    QUEST_FLAG_NONE                      = 0x00000000,
    QUEST_FLAG_COMPLETION_STATE_MASK     = 0x00000006,
    QUEST_FLAG_SHARABLE                  = 0x00000008,
    QUEST_FLAG_DAILY                     = 0x00001000,
    QUEST_FLAG_PVP                       = 0x00002000,
    QUEST_FLAG_WEEKLY                    = 0x00008000,
    QUEST_FLAG_AUTO_COMPLETE             = 0x00010000,
    QUEST_FLAG_DISPLAY_ITEM_IN_TRACKER   = 0x00020000,
    QUEST_FLAG_USE_OBJECTIVE_TEXT        = 0x00040000,
    QUEST_FLAG_AUTO_ACCEPT               = 0x00080000,
};

// TrinityCore 3.3.5 reference names only; their individual meanings are not verified
// by this client's readers: STAY_ALIVE=0x1, PARTY_ACCEPT=0x2, EXPLORATION=0x4,
// HAS_CONDITION=0x10, HIDE_REWARD_POI=0x20, RAID=0x40, TBC=0x80,
// NO_MONEY_FROM_XP=0x100, HIDDEN_REWARDS=0x200, TRACKING=0x400,
// DEPRECATE_REPUTATION=0x800, UNAVAILABLE=0x4000. Unknown bits stay in the raw word.

// Quest record array sizes (inferred names, from the cache layout).
static const uint32_t QUEST_REWARD_ITEMS = 4;
static const uint32_t QUEST_REWARD_CHOICE_ITEMS = 6;
static const uint32_t QUEST_OBJECTIVES = 4;
// m_objectiveId high bit marks a game object entry (QUEST_OBJECTS_FOUND text) instead of a
// creature (QUEST_MONSTERS_KILLED); the low bits hold the entry ID.
static const uint32_t QUEST_OBJECTIVE_GAMEOBJECT = 0x80000000;
static const uint32_t QUEST_OBJECTIVE_ID_MASK = 0x7FFFFFFF;
static const uint32_t QUEST_COLLECT_ITEMS = 6;
static const uint32_t QUEST_INTERMEDIATE_ITEMS = 4;
static const uint32_t QUEST_REPUTATION_REWARDS = 5;

class QuestCache {
    public:
    static const uint32_t s_cacheVersion = 3;

    int32_t m_id;
    uint32_t m_method;
    uint32_t m_level;
    uint32_t m_requiredLevel;
    uint32_t m_areaIdOrSortId;
    uint32_t m_infoId;
    uint32_t m_suggestedPlayers;
    uint32_t m_friendlyFactionId;
    uint32_t m_friendlyFactionAmount;
    uint32_t m_hostileFactionId;
    uint32_t m_hostileFactionAmount;
    uint32_t m_nextQuestId;
    uint32_t m_xPId;
    int32_t m_rewardMoney;
    uint32_t m_rewardMoneyInsteadOfXp;
    uint32_t m_rewardSpellId;
    uint32_t m_effectOnPlayer;
    uint32_t m_rewardHonor;
    float m_rewardHonorBonus;
    uint32_t m_startingItemId;
    uint32_t m_flags;
    uint32_t m_rewardItem[QUEST_REWARD_ITEMS];
    uint32_t m_rewardItemCount[QUEST_REWARD_ITEMS];
    uint32_t m_rewardChoiceItem[QUEST_REWARD_CHOICE_ITEMS];
    uint32_t m_rewardChoiceItemCount[QUEST_REWARD_CHOICE_ITEMS];
    uint32_t m_pointMapId;
    float m_pointX;
    float m_pointY;
    uint32_t m_pointOptional;
    char m_name[512];
    char m_objText[3000];
    char m_description[3000];
    char m_endText[512];
    uint32_t m_objectiveId[QUEST_OBJECTIVES];
    uint32_t m_objectiveRequiredCount[QUEST_OBJECTIVES];
    uint32_t m_collectItemId[QUEST_COLLECT_ITEMS];
    uint32_t m_collectItemCount[QUEST_COLLECT_ITEMS];
    uint32_t m_intermediateItemId[QUEST_INTERMEDIATE_ITEMS];
    uint32_t m_intermediateItemCount[QUEST_INTERMEDIATE_ITEMS];
    char m_objectiveText[QUEST_OBJECTIVES][256];
    uint32_t m_rewardTitleId;
    uint32_t m_requiredPlayersKilled;
    uint32_t m_rewardTalentPoints;
    uint32_t m_rewardArenaPoints;
    char m_completionText[2048];
    uint32_t m_rewardReputationFaction[QUEST_REPUTATION_REWARDS];
    uint32_t m_factionRewardId[QUEST_REPUTATION_REWARDS];
    int32_t m_rewardReputationOverride[QUEST_REPUTATION_REWARDS];
    uint32_t m_rewardReputationMask;

    QuestCache();
    QuestCache& operator=(const QuestCache& source);
    void Pack(CDataStore* msg);
    void Unpack(CDataStore* msg);
};

#endif
