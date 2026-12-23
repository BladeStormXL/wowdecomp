#ifndef WOW_SOURCE_UI_MERCHANTFRAME_H
#define WOW_SOURCE_UI_MERCHANTFRAME_H

#include <cstdint>
#include <windows.h>
#include "game/entities/appearance/Types.h"
#include "game/entities/objects/WGUID.h"

class ItemStats_C;
class CGItem_C;

struct lua_State;

// Inferred name: vendor list entries (SMSG_LIST_INVENTORY count limit).
constexpr int32_t MAX_MERCHANT_ITEMS = 150;

struct MerchantItem {
    int32_t m_slot;
    int32_t m_itemID;
    int32_t m_displayID;
    int32_t m_maxCount;
    int32_t m_price;
    int32_t m_durability;
    int32_t m_buyCount;
    int32_t m_extendedCostID;
};

struct BuybackEntry {
    uint32_t m_timestamp;
    uint32_t m_slot;
};

class CGMerchantInfo {
    public:
    static uint32_t m_buybackSlots[NUM_BUYBACK_SLOTS];
    static MerchantItem* GetItem(int32_t index);
    static ItemStats_C* GetItemStats(int32_t itemId);
    static uint32_t m_pendingItemStats;
    static void SetMerchant(WOWGUID merchant, const MerchantItem* items, int32_t count);
    static void RefreshList();
    static void UpdateItemQuantity(WOWGUID merchant, int32_t slot, int32_t quantity);
    static BOOL CanRepair();
    static bool IsBuybackItem(WOWGUID item);
    static void CloseMerchant();
    static void EnterWorld();
    static void LeaveWorld();
    static void SortBuybackItems();
    static MerchantItem* FindItemById(int32_t itemId);
    static int32_t GetRepairCost(CGItem_C* item);
    static MerchantItem m_items[MAX_MERCHANT_ITEMS];
    static WOWGUID m_merchant;
    static int32_t m_numMerchantItems;
    static uint32_t m_numBuybackItems;
};

void MerchantRegisterScriptFunctions();
void MerchantUnregisterScriptFunctions();

#endif
