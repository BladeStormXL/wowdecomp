#include "game/entities/players/PlayerItems.h"
#include <cstdint>
#include <windows.h>
#include "engine/base/CDataStore.h"
#include "engine/console/IConsole.h"
#include "engine/math/cmath.h"
#include "engine/storm/storm.h"
#include "engine/storm/stpl.h"
#include "engine/ui/script/FrameScript.h"
#include "game/data/cache/DBCacheInstances.h"
#include "game/data/cache/ItemStats.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/ChrClassesRec.h"
#include "game/data/records/GemPropertiesRec.h"
#include "game/data/records/ItemBagFamilyRec.h"
#include "game/data/records/ItemRec.h"
#include "game/data/records/SpellItemEnchantmentRec.h"
#include "game/entities/appearance/Types.h"
#include "game/entities/items/Bag_C.h"
#include "game/entities/items/Item.h"
#include "game/entities/items/Items.h"
#include "game/entities/items/VisibleItem_C.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerBehaviour.h"
#include "game/entities/players/PlayerLook.h"
#include "game/entities/players/PlayerSkills.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/players/Players.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAppearance.h"
#include "game/entities/units/UnitSpellRules.h"
#include "game/entities/units/Units.h"
#include "game/network/Types.h"
#include "game/network/client-services/ClientServices.h"
#include "game/sound/SoundInterface2.h"
#include "game/ui/character/ReputationInfo.h"
#include "game/ui/chat/ChatFrame.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/Types.h"
#include "game/ui/guild/GuildBankFrame.h"
#include "game/ui/guild/GuildInfo.h"
#include "game/ui/input/Cursor.h"
#include "game/ui/inventory/ItemTextFrame.h"
#include "game/ui/loot/LootFrame.h"
#include "game/ui/trade/TradeFrame.h"

WOWGUID Players::s_giftWrapItem;

TSGrowableArray<ITEMSWAP> Players::s_itemSwaps;

BOOL Players::IsGiftWrapping() {
    return static_cast<bool>(Players::s_giftWrapItem);
}

uint8_t Players::FindSlotIndex(Player player, WOWGUID guid) {
    uint32_t numSlots = player.State().m_items.m_bag.m_numSlots;

    if (!numSlots) {
        return INVENTORY_SLOT_INVALID;
    }

    for (uint8_t slot = 0; slot < numSlots; slot++) {
        WOWGUID slotGuid = WOWGUID{ player.State().m_items.m_bag.GetItemGuid(slot) };

        if (slotGuid == guid) {
            return slot;
        }
    }

    return INVENTORY_SLOT_INVALID;
}

void Players::ReadItem(uint8_t packSlot, uint8_t slot) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_READ_ITEM));
    msg.Put(packSlot);
    msg.Put(slot);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::RemoveTempEnchantment(int32_t slot) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_CANCEL_TEMP_ENCHANTMENT));
    msg.Put(static_cast<uint32_t>(slot));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

const VisibleItem_C* Players::GetVisibleItem(Player player, int32_t slot) {
    if (slot < 0 || slot > EQUIPPED_LAST) {
        return nullptr;
    }

    return &player.PlayerData().playerVisibleItems[slot];
}

uint32_t Players::GetEquippedAmmoDisplayId(Player player) {
    int32_t ammoId = Units::IsActivePlayer(player) ? player.PlayerData().m_playerAmmoId : 0;
    ItemRec* rec = g_itemDB.GetRecord(ammoId);

    return rec ? rec->m_displayInfoID : 0;
}

void Players::QueueItemEnchantTime(Player player, WOWGUID item, int32_t slot, int32_t duration) {
    PlayerPendingItemExpiration* expiration = player.State().m_items.m_pendingItemExpirations.NewNode(TSLIST_LINK_BEFORE, 0, 0);
    expiration->m_itemGuid = item;
    expiration->m_slot = slot;
    expiration->m_duration = duration;
}

ITEMSWAP::ITEMSWAP() {
    this->srcContainer = WOWGUID();
    this->dstContainer = WOWGUID();
    this->srcSlot = 0xFFFFFFFF;
    this->dstSlot = 0xFFFFFFFF;
    this->itemId = 0;
    this->item = WOWGUID();
}

uint32_t FindEmptySwapIndex() {
    uint32_t index = 0;

    for (; index < Players::s_itemSwaps.m_count; index++) {
        if (!Players::s_itemSwaps.m_data[index].srcContainer) {
            break;
        }
    }

    if (index == Players::s_itemSwaps.m_count) {
        Players::s_itemSwaps.SetCount(Players::s_itemSwaps.m_count + 1);
    }

    return index;
}

void Players::AutoStoreBankItem(Player player, WOWGUID bagGuid, uint32_t slot) {
    CGObject_C* bagObject = ClntObjMgrObjectPtr(bagGuid, TYPE_OBJECT, __FILE__, __LINE__);

    if (!bagObject || !bagObject->GetBag()) {
        return;
    }

    CGBag_C* bag = bagObject->GetBag();

    if (slot >= static_cast<uint32_t>(bag->m_numSlots) || !bag->m_slots[slot]) {
        return;
    }

    uint8_t bagIndex = Players::FindSlotIndex(player, bagGuid);

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_AUTOSTORE_BANK_ITEM));
    msg.Put(bagIndex);
    msg.Put(static_cast<uint8_t>(slot));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::AutoBankItem(Player player, WOWGUID bagGuid, uint32_t slot) {
    CGObject_C* bagObject = ClntObjMgrObjectPtr(bagGuid, TYPE_OBJECT, __FILE__, __LINE__);

    if (!bagObject || !bagObject->GetBag()) {
        return;
    }

    CGBag_C* bag = bagObject->GetBag();

    if (slot >= static_cast<uint32_t>(bag->m_numSlots) || !bag->m_slots[slot]) {
        return;
    }

    uint8_t bagIndex = Players::FindSlotIndex(player, bagGuid);

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_AUTOBANK_ITEM));
    msg.Put(bagIndex);
    msg.Put(static_cast<uint8_t>(slot));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::ReadItem(Player player, WOWGUID guid, uint8_t slot) {
    if (guid == player->m_obj->m_guid) {
        Players::ReadItem(static_cast<uint8_t>(255), slot);
        return;
    }

    for (uint32_t index = INVSLOT_BAG0; index <= INVSLOT_BAG3; index++) {
        WOWGUID bagGuid = WOWGUID{ player.State().m_items.m_bag.GetItemGuid(index) };

        if (bagGuid == guid) {
            Players::ReadItem(static_cast<uint8_t>(index), slot);
            return;
        }
    }
}

void Players::GetPendingEnchantTime(Player player, Item item) {
    if (!item) {
        return;
    }

    PlayerPendingItemExpiration* expiration = player.State().m_items.m_pendingItemExpirations.Head();

    while (expiration) {
        PlayerPendingItemExpiration* next = expiration->Next();

        if (expiration->m_itemGuid == item.Guid()) {
            Items::UpdateEnchantmentTime(item, expiration->m_slot, expiration->m_duration);
            expiration->m_link.Unlink();
            delete expiration;
        }

        expiration = next;
    }
}

int32_t Players::OnRefundInfo(CDataStore* msg) {
    WOWGUID guid;
    msg->Get(guid.m_guid);

    Item item = Item::Find(guid);

    if (!item) {
        msg->m_read = msg->m_size;
        return 1;
    }

    if (!item.State().m_purchaseData) {
        Items::SetItemPurchaseData(item, std::make_unique<ItemPurchaseData>());
    }

    ItemPurchaseData* data = item.State().m_purchaseData.get();

    msg->Get(data->m_money);
    msg->Get(data->m_honorPoints);
    msg->Get(data->m_arenaPoints);

    for (uint32_t i = 0; i < ItemPurchaseData::NUM_REFUND_ITEMS; i++) {
        msg->Get(data->m_itemId[i]);
        msg->Get(data->m_itemCount[i]);

        WOWGUID requester = WOWGUID();
        g_itemDBCache.GetRecord(data->m_itemId[i], requester, nullptr, nullptr, true);
    }

    msg->Get(data->m_unknown);
    msg->Get(data->m_purchasePlayedTime);

    return 1;
}

void Players::CancelGiftWrap() {
    CGGameUI::UnlockItem(Players::s_giftWrapItem);
    Players::s_giftWrapItem = WOWGUID();
    CursorSetResetMode(POINT_CURSOR);
    CursorSetMode(POINT_CURSOR);
}

CGBag_C* PlayerBase::GetBag(const CGObject_C& object) {
    return &Player::Of(object).State().m_items.m_bag;
}

static void CountGemsItemCacheCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    if (!success) {
        return;
    }

    Player player = ClntObjMgrGetActivePlayerObj();

    if (player) {
        Players::CountEquippedGems(player);
    }
}

void Players::CountEquippedGems(Player player) {
    for (uint32_t i = 0; i < sizeof(player.State().m_items.m_gemCounts) / sizeof(player.State().m_items.m_gemCounts[0]); i++) {
        player.State().m_items.m_gemCounts[i] = 0;
    }

    for (uint32_t slot = 0; slot <= EQUIPPED_LAST; slot++) {
        Item item;
        InspectItem* inspect = nullptr;

        if (ClntObjMgrGetActivePlayer() == player->m_obj->m_guid) {
            item = player.State().m_items.m_bag.GetItemPointer(slot);

            if (!item || !Items::IsUsable(item)) {
                continue;
            }
        } else {
            inspect = Players::GetInspectedItem(player, slot);

            if (!inspect || !(inspect->m_flags & InspectItem::FLAGS::USABLE)) {
                continue;
            }
        }

        for (uint32_t socket = CGItemData::ENCHANTMENT_SLOT::SOCKET_1; socket <= CGItemData::ENCHANTMENT_SLOT::SOCKET_3; socket++) {
            int32_t enchantId;

            if (ClntObjMgrGetActivePlayer() == player->m_obj->m_guid) {
                enchantId = Items::IsPetition(item) ? 0 : item.Fields().m_itemFieldEnchantment[socket].id;
            } else if (socket < CGItemData::NUM_ENCHANTMENTS) {
                enchantId = inspect->m_enchants[socket];
            } else {
                enchantId = 0;
            }

            SpellItemEnchantmentRec* enchant = g_spellItemEnchantmentDB.GetRecord(enchantId);

            if (!enchant || !enchant->m_srcItemID) {
                continue;
            }

            ItemStats_C* gem = g_itemDBCache.GetRecord(enchant->m_srcItemID, WOWGUID{ 0 }, &CountGemsItemCacheCallback, nullptr, false);

            if (!gem) {
                continue;
            }

            GemPropertiesRec* properties = g_gemPropertiesDB.GetRecord(gem->m_gemProperties);

            if (!properties || !properties->m_type) {
                continue;
            }

            if (properties->m_type & SOCKET_COLOR_META) {
                player.State().m_items.m_gemCounts[0]++;
            }

            if (properties->m_type & SOCKET_COLOR_RED) {
                player.State().m_items.m_gemCounts[1]++;
            }

            if (properties->m_type & SOCKET_COLOR_YELLOW) {
                player.State().m_items.m_gemCounts[2]++;
            }

            if (properties->m_type & SOCKET_COLOR_BLUE) {
                player.State().m_items.m_gemCounts[3]++;
            }
        }
    }
}

void Players::RequestAllItemPurchaseData(Player player) {
    for (int32_t i = EQUIPPED_FIRST; i <= EQUIPPED_LAST; i++) {
        if (static_cast<uint32_t>(i) >= static_cast<uint32_t>(player.State().m_items.m_bag.m_numSlots) || !player.State().m_items.m_bag.m_slots[i]) {
            continue;
        }

        Item item = Item::Find(player.State().m_items.m_bag.m_slots[i]);

        if (item && !item.State().m_purchaseData && !item.State().m_purchaseDataPending && Items::GetStats(item) && (Items::GetStats(item)->m_flags[0] & ITEM_STATIC_FLAGS::ITEM_FLAG_ITEM_PURCHASE_RECORD)) {
            Items::RequestItemPurchaseData(item);
        }
    }

    for (int32_t i = BACKPACK_FIRST; i <= BACKPACK_LAST; i++) {
        if (static_cast<uint32_t>(i) >= static_cast<uint32_t>(player.State().m_items.m_bag.m_numSlots) || !player.State().m_items.m_bag.m_slots[i]) {
            continue;
        }

        Item item = Item::Find(player.State().m_items.m_bag.m_slots[i]);

        if (item && !item.State().m_purchaseData && !item.State().m_purchaseDataPending && Items::GetStats(item) && (Items::GetStats(item)->m_flags[0] & ITEM_STATIC_FLAGS::ITEM_FLAG_ITEM_PURCHASE_RECORD)) {
            Items::RequestItemPurchaseData(item);
        }
    }

    for (int32_t i = INVSLOT_BAG0; i <= INVSLOT_BAG3; i++) {
        WOWGUID guid = WOWGUID{ player.State().m_items.m_bag.GetItemGuid(i) };
        Item container = Item::Find(guid);

        if (!container) {
            continue;
        }

        for (uint32_t j = 0; j < static_cast<uint32_t>(container.Bag()->m_numSlots); j++) {
            CGBag_C* bag = container.Bag();

            if (j >= static_cast<uint32_t>(bag->m_numSlots) || !bag->m_slots[j]) {
                continue;
            }

            Item item = Item::Find(bag->m_slots[j]);

            if (item && !item.State().m_purchaseData && !item.State().m_purchaseDataPending && Items::GetStats(item) && (Items::GetStats(item)->m_flags[0] & ITEM_STATIC_FLAGS::ITEM_FLAG_ITEM_PURCHASE_RECORD)) {
                Items::RequestItemPurchaseData(item);
            }
        }
    }
}

BOOL Players::CanUseItem(Player player, const ItemStats_C* stats, int32_t& error) {
    error = ERR_MAX_VALUE;

    if (!stats) {
        error = ERR_ITEM_NOT_FOUND;
        return 0;
    }

    CGUnitData* unit = &player.Fields();

    if (static_cast<int32_t>(stats->m_requiredLevel) > static_cast<int32_t>(unit->unitFieldLevel) || !((1 << (unit->classId - 1)) & stats->m_allowableClass) || !((1 << (unit->raceID - 1)) & stats->m_allowableRace)) {
        error = ERR_CANT_USE_ITEM;
        return 0;
    }

    uint8_t itemClass = static_cast<uint8_t>(stats->m_class);

    if (itemClass < ITEM_CLASS::NUM_ITEM_CLASSES && Players::s_playerProficiencies[itemClass] && !(Players::s_playerProficiencies[itemClass] & (1 << stats->m_subClass))) {
        error = ERR_PROFICIENCY_NEEDED;
        return 0;
    }

    if (stats->m_requiredSkill && !(stats->m_flags[0] & (ITEM_STATIC_FLAGS::ITEM_FLAG_IS_PROSPECTABLE | ITEM_STATIC_FLAGS::ITEM_FLAG_IS_MILLABLE))) {
        int32_t index = Players::GetSkillIndex(player, stats->m_requiredSkill);

        if (index < 0 || static_cast<int32_t>(Players::GetSkillValue(player, index)) < static_cast<int32_t>(stats->m_requiredSkillRank)) {
            error = ERR_CANT_USE_ITEM;
            return 0;
        }
    }

    if (stats->m_requiredSpell && !Units::IsSpellKnown(player, stats->m_requiredSpell) && !Units::IsSpellSuperceded(player, stats->m_requiredSpell)) {
        error = ERR_CANT_USE_ITEM;
        return 0;
    }

    if (stats->m_requiredHonorRank && static_cast<int32_t>(player.PlayerData().m_maxPvpRank) < static_cast<int32_t>(stats->m_requiredHonorRank)) {
        error = ERR_CANT_USE_ITEM;
        return 0;
    }

    if (stats->m_requiredCityRank && !Players::HasPvpMedal(player, stats->m_requiredCityRank)) {
        error = ERR_CANT_USE_ITEM;
        return 0;
    }

    if (stats->m_requiredReputationFaction && GetRepListRepValue(stats->m_requiredReputationFaction) < CGReputationInfo::m_reactionThresholds[stats->m_requiredReputationRank]) {
        error = ERR_CANT_USE_ITEM;
        return 0;
    }

    return 1;
}

bool Players::GetPackAndSlot(Player player, Item item, uint8_t* bag, uint8_t* slot) {
    WOWGUID container = item.Fields().m_itemFieldContained;

    if (container == player->m_obj->m_guid) {
        *bag = INVENTORY_BAG_PLAYER;
        *slot = Players::FindSlotIndex(player, item.Guid());
        return *slot != INVENTORY_SLOT_INVALID;
    }

    *bag = Players::FindSlotIndex(player, container);

    if (*bag == INVENTORY_SLOT_INVALID) {
        return false;
    }

    Item object = Item::FindBag(container);

    if (!object) {
        return false;
    }

    int32_t index = object.Bag()->FindItemSlot(item.Guid());

    if (index < 0) {
        return false;
    }

    *slot = static_cast<uint8_t>(index);
    return true;
}

void Players::OpenLootItem(Player player, Item item) {
    uint8_t bag;
    uint8_t slot;

    if (!Players::GetPackAndSlot(player, item, &bag, &slot)) {
        return;
    }

    CGGameUI::CloseLoot(true, false, false);
    player.State().m_looting.m_autoLoot = CGGameUI::IsAutoLooting() != 0;

    if (player.State().m_looting.m_autoLoot && player.State().m_looting.m_lootTarget) {
        CGLootInfo::DoAutoLoot(0);
    }

    player.State().m_looting.m_lootTarget = item.Guid();
    CGGameUI::LockItem(item.Guid());
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_OPEN_ITEM));
    msg.Put(bag);
    msg.Put(slot);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

uint8_t Players::FindItemSlot(WOWGUID container, Item item) {
    CGObject_C* object = ClntObjMgrObjectPtr(container, TYPE_OBJECT, __FILE__, __LINE__);

    STORM_ASSERT_FATAL(object);
    STORM_ASSERT_FATAL(object->GetBag());

    if (!object->GetBag()->m_numSlots) {
        return INVENTORY_SLOT_INVALID;
    }

    for (uint8_t slot = 0; slot < static_cast<uint32_t>(object->GetBag()->m_numSlots); slot++) {
        if (object->GetBag()->GetItemGuid(slot) == item.Guid().m_guid) {
            return slot;
        }
    }

    return INVENTORY_SLOT_INVALID;
}

static void AutoEquipItemCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    WOWGUID none = WOWGUID();
    ItemStats_C* stats = g_itemDBCache.GetRecord(id, none, nullptr, nullptr, false);
    Player player = ClntObjMgrGetActivePlayerObj();
    uint32_t count = Players::s_itemSwaps.m_count;

    for (uint32_t i = 0; i < count; i++) {
        ITEMSWAP& swap = Players::s_itemSwaps.m_data[i];

        if (swap.itemId != id) {
            continue;
        }

        if (stats && player) {
            Players::AutoEquipItemToSlot(player, Item::Find(swap.item), swap.srcSlot, 0);
        }

        ITEMSWAP& entry = Players::s_itemSwaps.m_data[i];
        entry.srcContainer = WOWGUID();
        entry.dstContainer = WOWGUID();
        entry.srcSlot = 0xFFFFFFFF;
        entry.dstSlot = 0xFFFFFFFF;
        entry.itemId = 0;
        entry.item = WOWGUID();
    }
}

void Players::SwapGuildBankItem(Player player, int32_t itemId, uint32_t virtualSlot, uint8_t bag, uint8_t slot, uint32_t count) {
    WOWGUID banker = CGGuildBankInfo::m_banker;
    uint8_t tab = virtualSlot / 98;
    uint8_t tabSlot = virtualSlot % 98;
    CDataStore msg;

    if (tab < 6 && CGGuildInfo::RankInfoOf(player.PlayerData().playerGuildrank).m_bankTabStacksPerDay[tab]) {
        msg.Put(static_cast<uint32_t>(CMSG_GUILD_BANK_SWAP_ITEMS));
        msg.Put(banker.m_guid);
        msg.Put(static_cast<uint8_t>(0));
        msg.Put(tab);
        msg.Put(tabSlot);
        msg.Put(static_cast<uint32_t>(itemId));
        msg.Put(static_cast<uint8_t>(0));
        msg.Put(bag);
        msg.Put(slot);
        msg.Put(static_cast<uint8_t>(1));
        msg.Put(count);
        msg.Finalize();
        ClientServices::Send2(&msg);
    } else {
        CGGameUI::DisplayError(ERR_GUILD_PERMISSIONS);
    }
}

void Players::SplitItem(Player player, WOWGUID item, WOWGUID srcContainer, uint32_t srcSlot, WOWGUID dstContainer, uint32_t dstSlot, uint32_t count) {
    STORM_ASSERT_FATAL(srcSlot <= 255);
    STORM_ASSERT_FATAL(dstSlot <= 255);

    STORM_ASSERT_FATAL(static_cast<int32_t>(count) > 0);

    CDataStore msg;

    if (!srcContainer) {
        return;
    }

    uint8_t srcBag = Players::FindSlotIndex(player, srcContainer);
    uint8_t dstBag = Players::FindSlotIndex(player, dstContainer);
    msg.Put(static_cast<uint32_t>(CMSG_SPLIT_ITEM));
    msg.Put(srcBag);
    msg.Put(static_cast<uint8_t>(srcSlot));
    msg.Put(dstBag);
    msg.Put(static_cast<uint8_t>(dstSlot));
    msg.Put(count);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

static void SwapItemsStatsCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    WOWGUID none = WOWGUID();
    ItemStats_C* stats = g_itemDBCache.GetRecord(id, none, nullptr, nullptr, false);
    Player player = ClntObjMgrGetActivePlayerObj();
    uint32_t count = Players::s_itemSwaps.m_count;

    for (uint32_t i = 0; i < count; i++) {
        ITEMSWAP& swap = Players::s_itemSwaps.m_data[i];

        if (swap.itemId != id) {
            continue;
        }

        if (stats && player) {
            Players::SwapItems(player, WOWGUID(), swap.srcContainer, swap.srcSlot, swap.dstContainer, swap.dstSlot, 0);
        }

        ITEMSWAP& entry = Players::s_itemSwaps.m_data[i];
        entry.srcContainer = WOWGUID();
        entry.dstContainer = WOWGUID();
        entry.srcSlot = 0xFFFFFFFF;
        entry.dstSlot = 0xFFFFFFFF;
        entry.itemId = 0;
        entry.item = WOWGUID();
    }
}

void Players::GiftWrap(Player player, Item item) {
    Item wrap = Item::Find(Players::s_giftWrapItem);

    if (!wrap || !item || item.State().m_locked) {
        return;
    }

    WOWGUID wrapContainer = wrap.Fields().m_itemFieldContained;
    uint8_t wrapBag = Players::FindSlotIndex(player, wrapContainer);
    uint8_t wrapSlot = Players::FindItemSlot(wrapContainer, wrap);
    WOWGUID itemContainer = item.Fields().m_itemFieldContained;
    uint8_t itemBag = Players::FindSlotIndex(player, itemContainer);
    uint8_t itemSlot = Players::FindItemSlot(itemContainer, item);
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_WRAP_ITEM));
    msg.Put(wrapBag);
    msg.Put(wrapSlot);
    msg.Put(itemBag);
    msg.Put(itemSlot);
    msg.Finalize();
    ClientServices::Send2(&msg);
    Players::CancelGiftWrap();
}

void Players::SwapItems(Player player, WOWGUID item, WOWGUID srcContainer, uint32_t srcSlot, WOWGUID dstContainer, uint32_t dstSlot, BOOL ignoreBind) {
    STORM_ASSERT_FATAL(srcSlot <= 255);
    STORM_ASSERT_FATAL(dstSlot <= 255);

    if (!srcContainer) {
        return;
    }

    WOWGUID self = player->m_obj->m_guid;

    if ((srcContainer == self || dstContainer == self) && !CGGameUI::CanPerformAction(UI_ACTION::UI_ACTION_EQUIP_ITEM)) {
        return;
    }

    CDataStore msg;
    bool srcEquipped = srcContainer == self && (srcSlot < BACKPACK_FIRST || (srcSlot >= BANKBAG_FIRST && srcSlot <= BANKBAG_LAST));
    bool dstEquipped = dstContainer == self && (dstSlot < BACKPACK_FIRST || (dstSlot >= BANKBAG_FIRST && dstSlot <= BANKBAG_LAST));

    if (srcEquipped != dstEquipped) {
        WOWGUID container = srcEquipped ? dstContainer : srcContainer;
        uint32_t slot = srcEquipped ? dstSlot : srcSlot;
        CGObject_C* object = ClntObjMgrObjectPtr(container, TYPE_OBJECT, __FILE__, __LINE__);

        if (!object || !object->GetBag()) {
            return;
        }

        WOWGUID itemGuid;
        itemGuid.m_guid = object->GetBag()->GetItemGuid(slot);
        Item bagItem = Item::Find(itemGuid);

        if (bagItem && !Items::IsBound(bagItem) && !ignoreBind) {
            ItemStats_C* stats = g_itemDBCache.GetRecord(bagItem.Entry(), bagItem.Guid(), SwapItemsStatsCallback, nullptr, false);

            if (!stats) {
                uint32_t index = FindEmptySwapIndex();
                Players::s_itemSwaps.m_data[index].srcContainer = srcContainer;
                Players::s_itemSwaps.m_data[index].srcSlot = srcSlot;
                Players::s_itemSwaps.m_data[index].dstContainer = dstContainer;
                Players::s_itemSwaps.m_data[index].dstSlot = dstSlot;
                Players::s_itemSwaps.m_data[index].itemId = bagItem.Entry();
                return;
            }

            if (stats->m_bonding == ITEM_BINDING::ITEM_BINDING_ON_EQUIP && Players::CanUseItem(player, stats, ignoreBind)) {
                uint32_t index = FindEmptySwapIndex();
                Players::s_itemSwaps.m_data[index].srcContainer = srcContainer;
                Players::s_itemSwaps.m_data[index].srcSlot = srcSlot;
                Players::s_itemSwaps.m_data[index].dstContainer = dstContainer;
                Players::s_itemSwaps.m_data[index].dstSlot = dstSlot;
                Players::s_itemSwaps.m_data[index].itemId = bagItem.Entry();
                FrameScript_SignalEvent(SCRIPT_EVENT_EQUIP_BIND_CONFIRM, "%d", index);
                return;
            }
        }
    }

    if (srcContainer == dstContainer && srcContainer == player->m_obj->m_guid) {
        msg.Put(static_cast<uint32_t>(CMSG_SWAP_INV_ITEM));
        msg.Put(static_cast<uint8_t>(dstSlot));
        msg.Put(static_cast<uint8_t>(srcSlot));
    } else {
        uint8_t srcBag = Players::FindSlotIndex(player, srcContainer);
        uint8_t dstBag = Players::FindSlotIndex(player, dstContainer);

        if (dstBag == INVENTORY_SLOT_INVALID && dstContainer != player->m_obj->m_guid) {
            return;
        }

        msg.Put(static_cast<uint32_t>(CMSG_SWAP_ITEM));
        msg.Put(dstBag);
        msg.Put(static_cast<uint8_t>(dstSlot));
        msg.Put(srcBag);
        msg.Put(static_cast<uint8_t>(srcSlot));
    }

    msg.Finalize();
    ClientServices::Send2(&msg);
    CGGameUI::ClearCursor(0, 1);
}

int32_t Players::ValidateSlot(Player player, uint32_t slot, WOWGUID item) {
    Item itemObject = Item::Find(item);

    if (!itemObject) {
        return 0;
    }

    if (itemObject.IsBag() && (slot < INVSLOT_BAG0 || slot > INVSLOT_BAG3) && (slot < BANKBAG_FIRST || slot > BANKBAG_LAST) && itemObject.Bag()->GetNumItems()) {
        return 0;
    }

    ChrClassesRec* classRec = g_chrClassesDB.GetRecord(player.Fields().classId);

    if (classRec && (classRec->m_flags & ChrClassesRec::CLASS_FLAGS::HAS_RELIC_SLOT)) {
        return Items::CanGoInSlot(itemObject, slot, 1);
    }

    return Items::CanGoInSlot(itemObject, slot, 0);
}

void Players::AutoStoreItemInBag(Player player, WOWGUID item, WOWGUID srcContainer, uint32_t srcSlot, WOWGUID dstBag, int32_t unused5) {
    STORM_ASSERT_FATAL(srcSlot <= 255);

    CDataStore msg;

    if (srcContainer) {
        uint8_t srcBag = Players::FindSlotIndex(player, srcContainer);
        uint8_t dstBagIndex = Players::FindSlotIndex(player, dstBag);

        if (dstBagIndex == INVENTORY_SLOT_INVALID && dstBag != player->m_obj->m_guid) {
            return;
        }

        msg.Put(static_cast<uint32_t>(CMSG_AUTO_STORE_BAG_ITEM));
        msg.Put(srcBag);
        msg.Put(static_cast<uint8_t>(srcSlot));
        msg.Put(dstBagIndex);
    }

    msg.Finalize();
    ClientServices::Send2(&msg);
}

static void AutoEquipStatsCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    if (!success) {
        return;
    }

    WOWGUID none = WOWGUID();

    if (!g_itemDBCache.GetRecord(id, none, nullptr, nullptr, false)) {
        return;
    }

    Item item = Item::Find(CGGameUI::GetCursorItem());

    if (item && static_cast<int32_t>(item.Entry()) == id) {
        Player player = ClntObjMgrGetActivePlayerObj();

        if (player) {
            Players::AutoEquipCursorItem(player, 0);
        }
    }
}

void Players::AutoEquipCursorItem(Player player, BOOL ignoreBind) {
    if (!CGGameUI::CanPerformAction(UI_ACTION::UI_ACTION_EQUIP_ITEM)) {
        return;
    }

    if (CGGameUI::m_cursorItemType == UICURSOR_AMMO) {
        int32_t ammo = CGGameUI::GetCursorVirtualItem();

        if (ammo) {
            CDataStore msg;
            msg.Put(static_cast<uint32_t>(CMSG_SET_AMMO));
            msg.Put(static_cast<uint32_t>(ammo));
            msg.Finalize();
            ClientServices::Send2(&msg);
            CGGameUI::ClearCursor(1, 1);
        }

        return;
    }

    WOWGUID item;
    WOWGUID container;
    uint32_t slot;
    CGGameUI::GetCursorItem(item, container, slot);

    if (!item) {
        return;
    }

    if (container == player->m_obj->m_guid && slot < NUM_INVENTORY_SLOTS) {
        CGGameUI::ClearCursor(1, 1);
        return;
    }

    int32_t clearMode = 0;
    CDataStore msg;

    if (container) {
        Item itemObject = Item::Find(item);

        if (!itemObject) {
            return;
        }

        uint8_t bag = Players::FindSlotIndex(player, container);

        if (!Items::IsBound(itemObject) && !ignoreBind) {
            ItemStats_C* stats = g_itemDBCache.GetRecord(itemObject.Entry(), item, AutoEquipStatsCallback, nullptr, false);

            if (!stats) {
                return;
            }

            if (stats->m_bonding == ITEM_BINDING::ITEM_BINDING_ON_EQUIP && Players::CanUseItem(player, stats, ignoreBind)) {
                uint32_t index = FindEmptySwapIndex();
                Players::s_itemSwaps.m_data[index].srcContainer = container;
                Players::s_itemSwaps.m_data[index].srcSlot = slot;
                Players::s_itemSwaps.m_data[index].dstContainer = WOWGUID();
                Players::s_itemSwaps.m_data[index].dstSlot = 0;
                Players::s_itemSwaps.m_data[index].itemId = itemObject.Entry();
                FrameScript_SignalEvent(SCRIPT_EVENT_AUTOEQUIP_BIND_CONFIRM, "%d", index);
                return;
            }
        }

        if (Items::GetClassID(itemObject) == ITEM_CLASS::ITEM_CLASS_PROJECTILE) {
            clearMode = 1;
            msg.Put(static_cast<uint32_t>(CMSG_SET_AMMO));
            msg.Put(static_cast<uint32_t>(itemObject.Entry()));
        } else {
            CGGameUI::LockItem(itemObject.Guid());
            msg.Put(static_cast<uint32_t>(CMSG_AUTO_EQUIP_ITEM));
            msg.Put(bag);
            msg.Put(static_cast<uint8_t>(slot));
        }
    }

    msg.Finalize();
    ClientServices::Send2(&msg);
    CGGameUI::ClearCursor(clearMode, 1);
}

void Players::AutoEquipItem(Player player, WOWGUID container, uint32_t slot, BOOL ignoreBind) {
    CGObject_C* object = ClntObjMgrObjectPtr(container, TYPE_OBJECT, __FILE__, __LINE__);

    if (!object || !object->GetBag()) {
        return;
    }

    CGBag_C* bag = object->GetBag();

    if (slot >= static_cast<uint32_t>(bag->m_numSlots)) {
        return;
    }

    WOWGUID item = bag->m_slots[slot];

    if (!item) {
        return;
    }

    if (CGTradeInfo::IsItemBeingTraded(item)) {
        CGGameUI::DisplayError(ERR_EQUIP_TRADE_ITEM);
        return;
    }

    CGGameUI::SetCursorItem(item, container, slot, 1, 0, 0);
    Players::AutoEquipCursorItem(player, ignoreBind);
}

void Players::AutoEquipItemToSlot(Player player, Item item, uint32_t slot, BOOL ignoreBind) {
    if (!item) {
        return;
    }

    WOWGUID guid = item.Guid();

    if (CGTradeInfo::IsItemBeingTraded(guid)) {
        CGGameUI::DisplayError(ERR_EQUIP_TRADE_ITEM);
        return;
    }

    if (!CGGameUI::CanPerformAction(UI_ACTION::UI_ACTION_EQUIP_ITEM)) {
        return;
    }

    CDataStore msg;

    if (!Items::IsBound(item) && !ignoreBind) {
        ItemStats_C* stats = g_itemDBCache.GetRecord(item.Entry(), guid, &AutoEquipItemCallback, nullptr, false);

        if (!stats) {
            uint32_t index = FindEmptySwapIndex();
            Players::s_itemSwaps.m_data[index].item = guid;
            Players::s_itemSwaps.m_data[index].srcSlot = slot;
            Players::s_itemSwaps.m_data[index].srcContainer = item.Fields().m_itemFieldContained;
            Players::s_itemSwaps.m_data[index].itemId = item.Entry();
            return;
        }

        int32_t error;

        if (stats->m_bonding == ITEM_BINDING::ITEM_BINDING_ON_EQUIP && Players::CanUseItem(player, stats, error)) {
            uint32_t index = FindEmptySwapIndex();
            Players::s_itemSwaps.m_data[index].item = guid;
            Players::s_itemSwaps.m_data[index].srcSlot = slot;
            Players::s_itemSwaps.m_data[index].srcContainer = item.Fields().m_itemFieldContained;
            Players::s_itemSwaps.m_data[index].itemId = item.Entry();
            FrameScript_SignalEvent(SCRIPT_EVENT_EQUIP_BIND_CONFIRM, "%d", index);
            return;
        }
    }

    CGGameUI::LockItem(guid);
    msg.Put(static_cast<uint32_t>(CMSG_AUTO_EQUIP_ITEM_SLOT));
    msg.Put(guid.m_guid);
    msg.Put(static_cast<uint8_t>(slot));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::ClearPendingEquip(Player player, uint32_t index, int32_t equip) {
    if (index >= Players::s_itemSwaps.m_count) {
        return;
    }

    ITEMSWAP* swap = &Players::s_itemSwaps.m_data[index];

    if (equip) {
        if (swap->item) {
            Players::AutoEquipItemToSlot(player, Item::Find(swap->item), swap->srcSlot, 1);
        } else if (swap->dstContainer) {
            Players::SwapItems(player, WOWGUID(), swap->srcContainer, swap->srcSlot, swap->dstContainer, swap->dstSlot, 1);
        } else {
            Players::AutoEquipItem(player, swap->srcContainer, swap->srcSlot, 1);
        }
    } else {
        CGObject_C* source = ClntObjMgrObjectPtr(swap->srcContainer, TYPE_OBJECT, __FILE__, __LINE__);

        if (source && source->GetBag()) {
            WOWGUID item;
            item.m_guid = source->GetBag()->GetItemGuid(swap->srcSlot);
            CGGameUI::UnlockItem(item);
        }

        CGObject_C* destination = ClntObjMgrObjectPtr(swap->dstContainer, TYPE_OBJECT, __FILE__, __LINE__);

        if (destination && destination->GetBag()) {
            WOWGUID item;
            item.m_guid = destination->GetBag()->GetItemGuid(swap->dstSlot);
            CGGameUI::UnlockItem(item);
        }
    }

    swap = &Players::s_itemSwaps.m_data[index];
    swap->srcContainer = WOWGUID();
    swap->dstContainer = WOWGUID();
    swap->itemId = 0;
    swap->item = WOWGUID();
    swap->srcSlot = 0xFFFFFFFF;
    swap->dstSlot = 0xFFFFFFFF;
}

void Players::ReadItemResult(NETMESSAGE msgId, CDataStore* msg) {
    WOWGUID guid;
    msg->Get(guid.m_guid);

    if (msgId == SMSG_READ_ITEM_RESULT_OK) {
        Item item = Item::Find(guid);

        if (!item) {
            return;
        }

        Items::SetTranslated(item);
        CGItemText::DisplayText(guid, 1);
        return;
    }

    uint8_t result;
    msg->Get(result);

    if (!result) {
        CGItemText::DisplayText(guid, 1);
    } else if (result == 1) {
        CGItemText::DisplayText(guid, 0);
        uint32_t delay;
        msg->Get(delay);
        FrameScript_SignalEvent(SCRIPT_EVENT_ITEM_TEXT_TRANSLATION, "%f", delay * 0.001);
    } else if (guid == CGItemText::m_itemGUID) {
        FrameScript_SignalEvent(SCRIPT_EVENT_ITEM_TEXT_CLOSED, nullptr);
    }
}

bool Players::ReportBagItemSubtypeMismatch(Player player, uint8_t bag) {
    if (bag == INVENTORY_BAG_PLAYER) {
        return false;
    }

    WOWGUID guid = bag < player.State().m_items.m_bag.m_numSlots ? player.State().m_items.m_bag.m_slots[bag] : WOWGUID();
    Item item = Item::Find(guid);

    if (!item || !Items::GetBagFamily(item)) {
        return false;
    }

    int32_t index = CMath::fint_n(CMath::log2_(static_cast<float>(Items::GetBagFamily(item)))) + 1;

    if (!index) {
        return false;
    }

    ItemBagFamilyRec* family = g_itemBagFamilyDB.GetRecord(index);

    if (!family) {
        return false;
    }

    CGGameUI::DisplayError(ERR_WRONG_BAG_TYPE_SUBCLASS, family->m_name);
    return true;
}

void Players::StartGiftWrap(Item item) {
    Players::s_giftWrapItem = item.Guid();
    CGGameUI::LockItem(Players::s_giftWrapItem);
    CursorSetResetMode(CAST_CURSOR);
    CursorSetMode(CAST_CURSOR);
}

int32_t Players::OnItemRefundResult(Player player, CDataStore* msg) {
    WOWGUID guid;
    msg->Get(guid.m_guid);
    uint32_t result;
    msg->Get(result);

    if (guid) {
        ClntObjMgrObjectPtr(guid, TYPE_ITEM, __FILE__, __LINE__);
    }

    if (result) {
        char text[256];

        if (result == ITEM_REFUND_RESULT_INV_FULL) {
            CGGameUI::DisplayError(ERR_INV_FULL);
        } else if (result == ITEM_REFUND_RESULT_CURRENCY_FULL) {
            CGGameUI::DisplayError(ERR_CURRENCY_FULL);
        } else {
            CGChat::AddChatMessage(FrameScript_GetText("UNABLE_TO_REFUND_ITEM", -1, GENDER_NOT_APPLICABLE), CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
        }

        SStrPrintf(text, sizeof(text), "Item purchase refund error code %d", result);
        ConsoleWrite(text, ERROR_COLOR);
        return 1;
    }

    int32_t money;
    msg->Get(reinterpret_cast<uint32_t&>(money));
    int32_t honor;
    msg->Get(reinterpret_cast<uint32_t&>(honor));
    int32_t arena;
    msg->Get(reinterpret_cast<uint32_t&>(arena));
    int32_t items[MAX_ITEM_EXTENDED_COST_ITEMS];
    int32_t counts[MAX_ITEM_EXTENDED_COST_ITEMS];

    for (uint32_t i = 0; i < MAX_ITEM_EXTENDED_COST_ITEMS; i++) {
        msg->Get(reinterpret_cast<uint32_t&>(items[i]));
        msg->Get(reinterpret_cast<uint32_t&>(counts[i]));
    }

    char text[3000];
    SStrPrintf(text, sizeof(text), FrameScript_GetFormat("ITEM_REFUND_MSG", -1, GENDER_NOT_APPLICABLE));
    CGChat::AddChatMessage(text, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);

    if (money > 0) {
        GetCurrencyText(money, text, sizeof(text), ", ");
        CGChat::AddChatMessage(text, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
    }

    if (honor > 0) {
        uint32_t current = player.PlayerData().m_playerFieldHonorCurrency;

        if (current + honor <= MAX_HONOR_CURRENCY) {
            SStrPrintf(text, sizeof(text), FrameScript_GetFormat("CURRENCY_AMOUNT_REFUND_FORMAT", -1, GENDER_NOT_APPLICABLE), honor, FrameScript_GetText("HONOR_POINTS", -1, GENDER_NOT_APPLICABLE));
        } else {
            SStrPrintf(text, sizeof(text), FrameScript_GetFormat("CURRENCY_AMOUNT_REFUND_FORMAT", -1, GENDER_NOT_APPLICABLE), MAX_HONOR_CURRENCY - current, FrameScript_GetText("HONOR_POINTS", -1, GENDER_NOT_APPLICABLE));
        }

        CGChat::AddChatMessage(text, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
    }

    if (arena > 0) {
        uint32_t current = player.PlayerData().m_playerFieldArenaCurrency;

        if (current + arena <= MAX_ARENA_CURRENCY) {
            SStrPrintf(text, sizeof(text), FrameScript_GetFormat("CURRENCY_AMOUNT_REFUND_FORMAT", -1, GENDER_NOT_APPLICABLE), arena, FrameScript_GetText("ARENA_POINTS", -1, GENDER_NOT_APPLICABLE));
        } else {
            SStrPrintf(text, sizeof(text), FrameScript_GetFormat("CURRENCY_AMOUNT_REFUND_FORMAT", -1, GENDER_NOT_APPLICABLE), MAX_ARENA_CURRENCY - current, FrameScript_GetText("ARENA_POINTS", -1, GENDER_NOT_APPLICABLE));
        }

        CGChat::AddChatMessage(text, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
    }

    for (uint32_t i = 0; i < MAX_ITEM_EXTENDED_COST_ITEMS; i++) {
        if (counts[i] <= 0) {
            continue;
        }

        WOWGUID none = WOWGUID();
        ItemStats_C* stats = g_itemDBCache.GetRecord(items[i], none, nullptr, nullptr, false);

        if (!stats) {
            continue;
        }

        const char* name = stats->m_name[FrameScript_GetPluralIndex(counts[i])];

        if (!name || !*name) {
            name = stats->m_name[0];
        }

        SStrPrintf(text, sizeof(text), FrameScript_GetFormat("CURRENCY_AMOUNT_REFUND_FORMAT", -1, GENDER_NOT_APPLICABLE), counts[i], name);
        CGChat::AddChatMessage(text, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
    }

    return 1;
}

void Players::OpenWrappedItem(Player player, Item item) {
    uint8_t bag;
    uint8_t slot;

    if (!Players::GetPackAndSlot(player, item, &bag, &slot)) {
        return;
    }

    SI2::PlaySoundKit("UnwrapGift", nullptr, nullptr, nullptr);
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_OPEN_ITEM));
    msg.Put(bag);
    msg.Put(slot);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::EquipItem(Player player, Item item) {
    if (!item || !player.State().m_appearance->m_characterComponent || Items::GetDisplayID(item) <= 0) {
        return;
    }

    VisibleItem_C visible;
    visible.m_itemId = item.Entry();
    visible.m_enchantment[0] = 0;
    visible.m_enchantment[1] = 0;

    for (int32_t i = EQUIPPED_FIRST; i <= EQUIPPED_LAST; i++) {
        if (!((1 << i) & 0x7C3FD)) {
            continue;
        }

        WOWGUID slotGuid = i < player.State().m_items.m_bag.m_numSlots ? player.State().m_items.m_bag.m_slots[i] : WOWGUID();

        if (slotGuid == item.Guid()) {
            Players::EquipVisibleItem(player, &visible, i);
        }
    }
}

void Players::ServerBindConfirm(WOWGUID item, uint64_t srcContainer, uint32_t srcSlot, uint64_t dstContainer, uint8_t dstSlot) {
    Item object = Item::Find(item);

    if (!object) {
        return;
    }

    CGGameUI::SetCursorItem(item, WOWGUID{ srcContainer }, srcSlot, 1, 0, 1);
    uint32_t index = FindEmptySwapIndex();
    ITEMSWAP* swap = &Players::s_itemSwaps.m_data[index];
    swap->srcContainer.m_guid = srcContainer;
    swap->srcSlot = srcSlot;
    swap->dstContainer.m_guid = dstContainer;
    swap->dstSlot = dstSlot;
    swap->itemId = object.Entry();
    FrameScript_SignalEvent(SCRIPT_EVENT_AUTOEQUIP_BIND_CONFIRM, "%d", index);
}
