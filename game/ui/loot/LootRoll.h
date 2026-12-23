#ifndef WOW_SOURCE_OBJECT_OBJECTCLIENT_LOOTROLL_H
#define WOW_SOURCE_OBJECT_OBJECTCLIENT_LOOTROLL_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/stpl.h"
#include "game/entities/objects/Object_C.h"

class CDataStore;

struct PendingLootRoll : public TSLinkedNode<PendingLootRoll> {
    int32_t m_id;
    uint32_t unknown_000C;
    WOWGUID m_lootGuid;
    uint32_t m_slot;
    uint32_t m_itemId;
    uint32_t m_randomPropertyId;
    uint32_t m_randomSuffix;
    uint32_t m_count;
    uint32_t m_expireTime;
    uint8_t unknown_0030;
    uint8_t unknown_0031 [3];
    uint32_t unknown_0034;
    WOWGUID m_rollerGuid;
    int8_t m_rollNumber;
    uint8_t m_showPending;
    uint8_t m_finished;
    uint8_t unknown_0043;
    uint32_t m_rollTime;
    uint8_t m_voteMask;          // 1 << LOOT_ROLL_TYPE
    uint8_t unknown_0049[3];
    uint32_t m_rollType;
    uint8_t m_autoPass;
    uint8_t unknown_0051;
    uint8_t m_reasonNeed;        // LOOT_ROLL_INELIGIBLE_REASON
    uint8_t m_reasonGreed;       // LOOT_ROLL_INELIGIBLE_REASON
    uint8_t m_reasonDisenchant;  // LOOT_ROLL_INELIGIBLE_REASON
    uint8_t unknown_0055 [3];
};

extern TSExplicitList<PendingLootRoll, offsetof(PendingLootRoll, m_link)> s_pendingLootRolls;
extern WOWGUID s_masterList[40];
extern uint32_t s_numShownLootRolls;

PendingLootRoll* FindRoll(int32_t id);
WOWGUID GetMasterLootCandidate(uint32_t index);
void LootRollShowPending();
// RollOnLoot roll type; m_voteMask holds 1 << type for each allowed type.
enum LOOT_ROLL_TYPE : int32_t {
    LOOT_ROLL_PASS = 0,
    LOOT_ROLL_NEED = 1,
    LOOT_ROLL_GREED = 2,
    LOOT_ROLL_DISENCHANT = 3,
};

// GetLootRollItemInfo reason codes; FrameXML shows LOOT_ROLL_INELIGIBLE_REASON<n> for each.
enum LOOT_ROLL_INELIGIBLE_REASON : uint8_t {
    LOOT_ROLL_ELIGIBLE = 0,
    LOOT_ROLL_INELIGIBLE_CLASS = 1,           // "Your class may not roll need on this item."
    LOOT_ROLL_INELIGIBLE_MAX_COUNT = 2,       // "You already have the maximum amount of this item."
    LOOT_ROLL_INELIGIBLE_NO_DISENCHANT = 3,   // "This item may not be disenchanted"
    LOOT_ROLL_INELIGIBLE_NO_ENCHANTER = 4,    // "You do not have an Enchanter of skill %d in your group."
    LOOT_ROLL_INELIGIBLE_NEED_DISABLED = 5,   // "Need rolls are disabled for this item."
};

void LootRoll(int32_t id, int32_t rollType, bool confirmed);

void CloseAllLootRolls();
void LootRollDestroy();
void LootRollShutdown();
int32_t LootRollMasterList(CDataStore* msg);
int32_t LootRollRolled(CDataStore* msg);
int32_t LootRollStart(CDataStore* msg);
int32_t LootRollAllPassed(CDataStore* msg);
int32_t LootRollWon(CDataStore* msg);

#endif
