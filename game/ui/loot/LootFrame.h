#ifndef WOW_SOURCE_UI_LOOTFRAME_H
#define WOW_SOURCE_UI_LOOTFRAME_H

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "game/entities/objects/WGUID.h"
#include "game/ui/framework/Types.h"

struct lua_State;
class CGObject_C;

struct LootInfo {
    uint32_t unused_0000;
    uint32_t unused_0004;
    uint32_t unused_0008;
    uint32_t unused_000C;
    uint32_t unused_0010;
    uint32_t unused_0014;
    uint32_t unused_0018;
    uint32_t unused_001C;
};

void LootDestroy();
void LootInitialize();

// Loot window item slots (inferred name; size of the loot slot tables).
static const uint32_t NUM_LOOT_SLOTS = 18;

struct LootSlot {
    int32_t m_pending;
    int32_t m_itemID;
    int32_t m_displayId;
    int32_t m_count;
    int32_t m_randomSuffix;
    int32_t m_randomPropertyId;
    uint8_t m_slot;
    uint8_t unused_0019[3];
    int32_t m_slotType; // LOOT_SLOT_TYPE
};

class CGLootInfo {
    public:
    static LOOT_ACQUIRE m_lootAcquire;
    static LootSlot m_slots[NUM_LOOT_SLOTS];
    static int32_t m_coins;
    static WOWGUID m_lootObj;
    static int32_t m_autolooted;

    static void InitializeGame();
    static void ShutdownGame();
    static void LeaveWorld();
    static void DoAutoLoot(BOOL closing);
    static BOOL HasLoot();
    static void LootSlot(uint32_t slot);
    static void ConfirmLootSlot(uint32_t slot);
    static void GiveMasterLoot(uint32_t slot, WOWGUID target);
    static void SetObject(CGObject_C* object, int32_t coins, LOOT_ACQUIRE lootAcquire);
    static void ClearSlot(uint8_t slot);
    static void OnLootSlotChanged(uint8_t slot);
    static int32_t GetLootItem(uint32_t slot);
    static int32_t GetLootItemCount(uint32_t slot);
    static int32_t GetLootItemRandomSuffix(uint32_t slot);
    static int32_t GetLootItemRandomPropertyId(uint32_t slot);
    static const char* GetLootSlotTexture(uint32_t slot);
    static void GetLootSlotText(char* buffer, uint32_t size, uint32_t slot);
    static char* GetLootSlotLink(uint32_t slot, char* buffer, uint32_t size);

    protected:
    static void LootButtonItemStatsCallback(int32_t id, const WOWGUID& guid, void* param, bool success);
    static uint32_t m_itemsPending;
};

class CGLootWindow {
    public:
    static int32_t GetNumLootItems();
    static int32_t GetLootItemRarity(uint32_t slot);
};

class CGLootDisplay {
    public:
    static LOOT_ACQUIRE GetLootAcquireType();
};

void LootInfoRegisterScriptFunctions();
void LootInfoUnregisterScriptFunctions();

void CurrencyBreakdown(int32_t amount, int32_t* parts);
void GetCurrencyTextureString(int32_t amount, char* buffer, uint32_t size, int32_t height);
void GetCurrencyText(int32_t amount, char* buffer, uint32_t size, const char* separator);
void GetCurrencyShortText(int32_t amount, char* buffer, uint32_t size, const char* separator);
void GetCurrencyIcon(int32_t amount, char* buffer, uint32_t size);

#endif
