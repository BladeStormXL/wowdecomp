#pragma once

#include <cstdint>
#include <windows.h>
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/network/Types.h"

class CDataStore;
class Corpse;

// Per-slot loot permission from SMSG_LOOT_RESPONSE; names describe the client's handling.
enum LOOT_SLOT_TYPE : int32_t {
    LOOT_SLOT_TYPE_ALLOW_LOOT = 0,
    LOOT_SLOT_TYPE_ROLL_PENDING = 1, // ERR_LOOT_ROLL_PENDING.
    LOOT_SLOT_TYPE_MASTER = 2, // Opens the master loot list.
    LOOT_SLOT_TYPE_LOCKED = 3, // ERR_LOOT_CANT_LOOT_THAT; GetLootSlotInfo reports it as locked.
    LOOT_SLOT_TYPE_UNKNOWN_4 = 4, // Auto-looted without the bind-on-pickup confirmation.
};

struct PlayerLootItem {
    int32_t m_itemId;
    int32_t m_displayId;
    int32_t m_count;
    int32_t m_randomSuffix;
    int32_t m_randomPropertyId;
    int32_t m_slotType; // LOOT_SLOT_TYPE
};

int32_t PH_LOOT_OPCODES(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_PLAYER_SKINNED(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);

class LootRoll {
    public:
    static int32_t AllPassed(CDataStore* msg);
    static int32_t Won(CDataStore* msg);
    static int32_t Start(CDataStore* msg);
    static int32_t Roll(CDataStore* msg);
    static int32_t MasterLoot(CDataStore* msg);
};

/** The own character at a body, a chest or a lock: what lies there, what is taken. */
namespace Players {
    void AutoStoreLootItem(uint8_t slot);
    BOOL CanLoot(Player player, const CGObject_C* object);
    int32_t OnLootItemNotify(CDataStore* msg);
    int32_t OnLootMoneyNotify(CDataStore* msg);
    void OnLootClearMoney();
    void SetLootMethod(LOOT_METHOD method, WOWGUID master, uint32_t threshold);
    void OnLootGameObject(Player player, const WOWGUID& guid);
    void LootMoney(Player player);
    void PutLootInSlot(Player player, WOWGUID bagGuid, uint8_t slot, uint8_t lootSlot);
    void CheckForQuestItemLoot(Player player, uint32_t itemId, uint32_t count, uint32_t totalCount);
    int32_t OnLootResponse(Player player, uint32_t eventTime, CDataStore* msg);
    void ClearLootingObject(Player player);
    void LootCorpse(Player player, Corpse corpse, bool autoInteract);
    int32_t GetLootItem(uint32_t slot);
    void ClearLootItemSlotType(WOWGUID lootObject, uint32_t slot);
    int32_t GetLootItemDisplayId(uint32_t slot);
    int32_t GetLootItemCount(uint32_t slot);
    int32_t GetLootItemRandomSuffix(uint32_t slot);
    int32_t GetLootItemRandomPropertyId(uint32_t slot);
    int32_t GetLootItemSlotType(uint32_t slot);
    int32_t OnLootReleaseResponse(Player player, CDataStore* msg);
    int32_t OnLootRemoved(Player player, CDataStore* msg);
    int32_t OnLootSlotChanged(Player player, CDataStore* msg);
    void SetAutoLoot(Player player, int32_t autoLoot);
    void LootUnit(Player player, Unit unit, bool autoInteract);
    void HandleSkinning(Player player, CGObject_C* object, bool autoInteract, bool updateAutoLoot);
}
