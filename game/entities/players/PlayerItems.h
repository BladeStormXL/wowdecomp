#pragma once

#include <cstdint>
#include <windows.h>
#include "game/entities/items/Items.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/network/Types.h"

class CDataStore;
class ItemStats_C;

struct ITEMSWAP {
    WOWGUID srcContainer;
    WOWGUID dstContainer;
    uint32_t srcSlot;
    uint32_t dstSlot;
    int32_t itemId;
    WOWGUID item; // the item a slot is asked for, which may be gone when the answer comes

    ITEMSWAP();
};

// SMSG_ITEM_REFUND_RESULT codes with an error of their own; the others print UNABLE_TO_REFUND_ITEM.
enum ITEM_REFUND_RESULT : uint32_t {
    ITEM_REFUND_RESULT_OK = 0,
    ITEM_REFUND_RESULT_INV_FULL = 10,
    ITEM_REFUND_RESULT_CURRENCY_FULL = 11,
};

uint32_t FindEmptySwapIndex();
void OnItemPushResult(WOWGUID guid, uint8_t bag, uint32_t slot, uint32_t itemId, uint32_t suffixFactor, uint32_t randomPropertyId, uint32_t received, uint32_t created, uint32_t showInChat, uint32_t count);

/** What a player carries: moved, put on, split, wrapped, read, put in the bank. */
namespace Players {
    void AutoEquipItem(Player player, WOWGUID container, uint32_t slot, BOOL ignoreBind);
    void CountEquippedGems(Player player);
    BOOL IsGiftWrapping();
    void CancelGiftWrap();
    int32_t OnRefundInfo(CDataStore* msg);
    void ReadItemResult(NETMESSAGE msgId, CDataStore* msg);
    void ReadItem(uint8_t packSlot, uint8_t slot);
    void RemoveTempEnchantment(int32_t slot);
    void ServerBindConfirm(WOWGUID item, uint64_t srcContainer, uint32_t srcSlot, uint64_t dstContainer, uint8_t dstSlot);
    void AutoBankItem(Player player, WOWGUID bagGuid, uint32_t slot);
    void AutoStoreBankItem(Player player, WOWGUID bagGuid, uint32_t slot);
    void AutoEquipCursorItem(Player player, BOOL ignoreBind);
    void AutoEquipItemToSlot(Player player, Item item, uint32_t slot, BOOL ignoreBind);
    void ClearPendingEquip(Player player, uint32_t index, int32_t equip);
    void AutoStoreItemInBag(Player player, WOWGUID item, WOWGUID srcContainer, uint32_t srcSlot, WOWGUID dstBag, int32_t unused5);
    uint8_t FindItemSlot(WOWGUID container, Item item);
    uint8_t FindSlotIndex(Player player, WOWGUID guid);
    void GiftWrap(Player player, Item item);
    void SplitItem(Player player, WOWGUID item, WOWGUID srcContainer, uint32_t srcSlot, WOWGUID dstContainer, uint32_t dstSlot, uint32_t count);
    void SwapGuildBankItem(Player player, int32_t itemId, uint32_t virtualSlot, uint8_t bag, uint8_t slot, uint32_t count);
    void SwapItems(Player player, WOWGUID item, WOWGUID srcContainer, uint32_t srcSlot, WOWGUID dstContainer, uint32_t dstSlot, BOOL ignoreBind);
    int32_t ValidateSlot(Player player, uint32_t slot, WOWGUID item);
    bool GetPackAndSlot(Player player, Item item, uint8_t* bag, uint8_t* slot);
    void OpenLootItem(Player player, Item item);
    void OpenWrappedItem(Player player, Item item);
    void StartGiftWrap(Item item);
    uint32_t GetEquippedAmmoDisplayId(Player player);
    void GetPendingEnchantTime(Player player, Item item);
    const VisibleItem_C* GetVisibleItem(Player player, int32_t slot);
    void QueueItemEnchantTime(Player player, WOWGUID item, int32_t slot, int32_t duration);
    void ReadItem(Player player, WOWGUID guid, uint8_t slot);
    bool ReportBagItemSubtypeMismatch(Player player, uint8_t bag);
    void RequestAllItemPurchaseData(Player player);
    BOOL CanUseItem(Player player, const ItemStats_C* stats, int32_t& error);
    int32_t OnItemRefundResult(Player player, CDataStore* msg);
    void EquipItem(Player player, Item item);
    extern WOWGUID s_giftWrapItem;
    extern TSGrowableArray<ITEMSWAP> s_itemSwaps;
}
