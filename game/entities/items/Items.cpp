#include "game/entities/items/Items.h"
#include "game/data/records/ItemVisualsRec.h"
#include "game/ui/inventory/ItemSocketInfo.h"
#include "game/ui/loot/LootFrame.h"
#include "engine/services/SysMessage.h"
#include "engine/graphics/textures/Texture.h"
#include "game/data/records/ItemDisplayInfoRec.h"
#include "game/entities/effects/ViolenceLevels.h"
#include "engine/base/CDataStore.h"
#include "engine/math/CImVector.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/storm/storm.h"
#include "engine/math/cmath.h"
#include "game/data/cache/DBCacheInstances.h"
#include "game/data/db/DBClient.h"
#include "game/data/records/ItemRandomPropertiesRec.h"
#include "game/data/records/ItemRandomSuffixRec.h"
#include "game/data/records/ItemRec.h"
#include "game/data/records/MaterialRec.h"
#include "game/data/records/RandPropPointsRec.h"
#include "game/data/records/SpellItemEnchantmentRec.h"
#include "game/network/Types.h"
#include "game/data/cache/ItemStats.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/appearance/CharacterComponent.h"
#include "game/data/records/DurabilityCostsRec.h"
#include "game/data/records/DurabilityQualityRec.h"
#include "game/data/records/LockRec.h"
#include "game/data/records/SpellRec.h"
#include "game/spells/SpellEnums.h"
#include "game/spells/Spell_C.h"
#include "game/entities/players/Player_C.h"
#include <cstdint>
#include "engine/base/Types.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitInteraction.h"
#include "game/entities/units/UnitMount.h"
#include "game/entities/units/UnitReactions.h"
#include "game/entities/units/UnitSpellRules.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/UnitWeapons.h"
#include "game/entities/units/Units.h"
#include "game/entities/vehicles/UnitVehicles.h"
#include "game/ui/action-bars/ActionBarFrame.h"
#include "game/ui/inventory/ContainerFrame.h"
#include "game/ui/character/CurrencyTypes.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/character/PaperDollInfoFrame.h"
#include "game/ui/quests/QuestLog.h"
#include "game/ui/framework/ScriptEvents.h"
#include "game/ui/abilities/SpellBookFrame.h"
#include "game/ui/trade/TradeFrame.h"
#include "game/ui/abilities/TradeSkillFrame.h"
#include "game/world/time/FrameTime.h"
#include "game/network/connection/WDataStore.h"
#include "game/network/client-services/ClientServices.h"
#include <ctime>
#include <utility>
#include "game/ui/inventory/ItemTextFrame.h"
#include "game/data/records/ItemGroupSoundsRec.h"
#include "engine/storm/stpl.h"
#include "game/ecs/Ecs.h"

// Equipment slots each inventory type can go into, as a mask of 1 << INVENTORY_SLOTS.
const uint32_t s_inventoryTypeSlots[INVTYPE_COUNT] = {
    0, // INVTYPE_NON_EQUIP
    (1u << INVSLOT_HEAD), // INVTYPE_HEAD
    (1u << INVSLOT_NECK), // INVTYPE_NECK
    (1u << INVSLOT_SHOULDER), // INVTYPE_SHOULDERS
    (1u << INVSLOT_BODY), // INVTYPE_BODY
    (1u << INVSLOT_CHEST), // INVTYPE_CHEST
    (1u << INVSLOT_WAIST), // INVTYPE_WAIST
    (1u << INVSLOT_LEGS), // INVTYPE_LEGS
    (1u << INVSLOT_FEET), // INVTYPE_FEET
    (1u << INVSLOT_WRIST), // INVTYPE_WRISTS
    (1u << INVSLOT_HAND), // INVTYPE_HANDS
    (1u << INVSLOT_FINGER1) | (1u << INVSLOT_FINGER2), // INVTYPE_FINGER
    (1u << INVSLOT_TRINKET1) | (1u << INVSLOT_TRINKET2), // INVTYPE_TRINKET
    (1u << INVSLOT_MAINHAND) | (1u << INVSLOT_OFFHAND), // INVTYPE_WEAPON
    (1u << INVSLOT_OFFHAND), // INVTYPE_SHIELD
    (1u << INVSLOT_RANGED), // INVTYPE_RANGED
    (1u << INVSLOT_BACK), // INVTYPE_CLOAK
    (1u << INVSLOT_MAINHAND) | (1u << INVSLOT_OFFHAND), // INVTYPE_2HWEAPON
    (1u << INVSLOT_BAG0) | (1u << INVSLOT_BAG1) | (1u << INVSLOT_BAG2) | (1u << INVSLOT_BAG3), // INVTYPE_BAG
    (1u << INVSLOT_TABARD), // INVTYPE_TABARD
    (1u << INVSLOT_CHEST), // INVTYPE_ROBE
    (1u << INVSLOT_MAINHAND) | (1u << INVSLOT_OFFHAND), // INVTYPE_WEAPONMAINHAND
    (1u << INVSLOT_MAINHAND) | (1u << INVSLOT_OFFHAND), // INVTYPE_WEAPONOFFHAND
    (1u << INVSLOT_OFFHAND), // INVTYPE_HOLDABLE
    0, // INVTYPE_AMMO
    (1u << INVSLOT_RANGED), // INVTYPE_THROWN
    (1u << INVSLOT_RANGED), // INVTYPE_RANGEDRIGHT
    0, // INVTYPE_QUIVER
    (1u << INVSLOT_RANGED), // INVTYPE_RELIC
};

// The icon of a display, once it was looked for.
struct InventoryArt : public TSHashObject<InventoryArt, HASHKEY_NONE> {
    char* m_texture;

    ~InventoryArt() {
        if (this->m_texture) {
            SMemFree(this->m_texture, __FILE__, __LINE__, 0);
            this->m_texture = nullptr;
        }
    }
};

// The number of an item the client met, by its full name.
struct ItemByName : public TSHashObject<ItemByName, HASHKEY_UTF8I> {
    int32_t m_itemId;
};

static TSHashTable<InventoryArt, HASHKEY_NONE> s_inventoryArt;

static TSHashTable<ItemByName, HASHKEY_UTF8I> s_itemByName;

// The use that waits for the player to agree that the item becomes theirs.
static WOWGUID s_bindOnUseTarget;

static WOWGUID s_bindOnUseItem;

Item Item::Find(WOWGUID guid) {
    return Item::From(ClntObjMgrObjectPtr(guid, TYPE_ITEM, __FILE__, __LINE__));
}

Item Item::From(CGObject_C* object) {
    return object && object->m_behaviour == &Items::g_behaviour ? Item(object) : Item();
}

Item Item::FindBag(WOWGUID guid) {
    Item item = Item::Find(guid);

    return item && item.IsBag() ? item : Item();
}

static int32_t OnUpdateStackCount(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Item item = Item::Find(guid);

    STORM_ASSERT(item);

    if (item.Fields().m_itemFieldOwner == ClntObjMgrGetActivePlayer()) {
        WOWGUID requester = WOWGUID();
        ItemStats_C* stats = g_itemDBCache.GetRecord(item.Entry(), requester, nullptr, nullptr, false);

        if (stats && static_cast<int32_t>(stats->m_stackable) > 1) {
            CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

            if (player) {
                player->State().m_items.m_bag.UnlockItemsOfType(item.Entry(), 8);
            }
        } else {
            CGGameUI::UnlockItem(item.Guid());
        }

        CGTradeSkillInfo::RefreshList(0);
        CGActionBar::UpdateItem(item.Entry());
        CGTradeInfo::UpdatePlayerItem(item.Guid());
        CGContainerInfo::UpdateItem(item.Guid());
        CGCharacterInfo::UpdateItem(item.Guid());
        CGQuestLog::UpdateQuestItem(item.Entry());

        if (stats && stats->m_class == ITEM_CLASS::ITEM_CLASS_MONEY) {
            CGCurrencyTypes::EnterWorld();
        }

        ItemRec* rec = g_itemDB.GetRecord(item.Entry());

        if (rec && rec->m_inventoryType == INVTYPE_AMMO) {
            CGCharacterInfo::UpdateInventoryAlerts();
        }
    }

    return 1;
}

static int32_t OnUpdateSpellCharges(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Item item = Item::Find(guid);

    STORM_ASSERT(item);

    if (item.Fields().m_itemFieldOwner == ClntObjMgrGetActivePlayer()) {
        CGActionBar::UpdateItem(item.Entry());
        CGContainerInfo::UpdateCooldowns();
    }

    return 1;
}

static void ItemIDChangedCacheCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    if (success) {
        CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

        if (player) {
            int32_t slot = player->State().m_items.m_bag.FindItemSlot(guid);

            if (slot == INVSLOT_MAINHAND || slot == INVSLOT_OFFHAND) {
                CGActionBar::UpdateAttackAction();
            } else if (slot == INVSLOT_RANGED) {
                CGActionBar::UpdateRangedAttackAction();
            }
        }

        CGActionBar::UpdateItem(id);
        CGContainerInfo::UpdateItem(guid);
        CGCharacterInfo::UpdateItem(guid);
    }
}

static int32_t OnUpdateItemID(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Item item = Item::Find(guid);

    if (item && item.Fields().m_itemFieldOwner == ClntObjMgrGetActivePlayer()) {
        int32_t oldItemId = *static_cast<const int32_t*>(oldValue);
        CGActionBar::UpdateItem(oldItemId);
        g_itemDBCache.Invalidate(oldItemId);

        WOWGUID itemGuid = item.Guid();

        if (g_itemDBCache.GetRecord(item.Entry(), itemGuid, ItemIDChangedCacheCallback, nullptr, false)) {
            itemGuid = item.Guid();
            ItemIDChangedCacheCallback(item.Entry(), itemGuid, nullptr, true);
        }

        Script_SendUniqueSignal(SCRIPT_EVENT_QUEST_LOG_UPDATE);
    }

    return 1;
}

static int32_t OnUpdateDynamicFlags(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Item item = Item::Find(guid);

    if (item && ((*static_cast<const uint8_t*>(oldValue) ^ item.Fields().m_itemFieldFlags) & ITEM_DYNAMIC_FLAGS::ITEM_DFLAG_UNUSABLE)) {
        CGPlayer_C* owner = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(item.Fields().m_itemFieldOwner, TYPE_PLAYER, __FILE__, __LINE__));

        if (owner && Units::IsActivePlayer(owner) && static_cast<uint32_t>(owner->GetBag()->FindItemSlot(item.Guid())) <= 18) {
            CGCharacterInfo::UpdateInventoryAlerts();
        }
    }

    return 1;
}

static int32_t OnUpdateDurability(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Item item = Item::Find(guid);

    if (item) {
        CGPlayer_C* owner = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(item.Fields().m_itemFieldOwner, TYPE_PLAYER, __FILE__, __LINE__));

        if (owner) {
            int32_t oldDurability = *static_cast<const int32_t*>(oldValue);

            if ((item.Fields().m_itemFieldFlags & ITEM_DYNAMIC_FLAGS::ITEM_DFLAG_WRAPPED) || !item.Fields().m_itemFieldDurability) {
                int32_t invSlot = -1;
                int32_t slot = owner->GetBag()->FindItemSlot(item.Guid());

                if (slot == INVSLOT_MAINHAND) {
                    invSlot = INVSLOT_MAINHAND;
                } else if (slot == INVSLOT_OFFHAND) {
                    invSlot = INVSLOT_OFFHAND;
                } else if (slot == INVSLOT_RANGED) {
                    invSlot = (item.State().m_look.m_inventoryType != INVTYPE_RANGEDRIGHT) + 15;
                }

                if (oldDurability > 0) {
                    CCharacterComponent::RemoveHandItem(owner->m_worldModel, static_cast<INVENTORY_SLOTS>(invSlot), static_cast<SHEATHE_TYPE>(item.State().m_look.m_sheatheType), item.State().m_look.m_inventoryType == INVTYPE_SHIELD);

                    WOWGUID ownerGuid = owner->m_obj->m_guid;
                    CGGameUI::UnitModelUpdate(ownerGuid, UI_MODEL_UPDATE_ALL);
                }
            } else if (!(item.Fields().m_itemFieldFlags & ITEM_DYNAMIC_FLAGS::ITEM_DFLAG_WRAPPED) && item.Fields().m_itemFieldDurability && !oldDurability) {
                owner->EquipItem(item);

                WOWGUID ownerGuid = owner->m_obj->m_guid;
                CGGameUI::UnitModelUpdate(ownerGuid, UI_MODEL_UPDATE_ALL);
            }
        }
    }

    CGCharacterInfo::UpdateInventoryAlerts();

    return 1;
}

static int32_t OnUpdateEnchantments(WOWGUID guid, uint32_t fieldOffset, uint32_t fieldSize, const void* oldValue, void* param) {
    Item item = Item::Find(guid);

    if (item) {
        Items::UpdateEnchantments(item);
    }

    return 1;
}

void Items::ConfirmBindOnUse() {
    Item item = Item::Find(s_bindOnUseItem);

    if (item) {
        Items::UseItem(item, s_bindOnUseTarget, true);
    }

    s_bindOnUseItem = WOWGUID();
}

void Items::Initialize() {
    ClntObjMgrSetTypeMirrorHandler(ID_ITEM, offsetof(CGItemData, m_itemFieldStackCount), sizeof(uint32_t), OnUpdateStackCount, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_ITEM, offsetof(CGItemData, m_itemFieldSpellCharges), sizeof(CGItemData::m_itemFieldSpellCharges), OnUpdateSpellCharges, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_ITEM, offsetof(CGItemData, m_itemFieldEnchantment), sizeof(CGItemData::m_itemFieldEnchantment), OnUpdateEnchantments, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_OBJECT, offsetof(CGObjectData, m_entryID), sizeof(uint32_t), OnUpdateItemID, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_ITEM, offsetof(CGItemData, m_itemFieldFlags), sizeof(uint16_t), OnUpdateDynamicFlags, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_ITEM, offsetof(CGItemData, m_itemFieldDurability), sizeof(uint32_t), OnUpdateDurability, nullptr, HANDLER_PRIORITY_NORMAL, 0);
}

void Items::Shutdown() {
    ClntObjMgrUnsetTypeMirrorHandler(ID_ITEM, offsetof(CGItemData, m_itemFieldStackCount), OnUpdateStackCount, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_ITEM, offsetof(CGItemData, m_itemFieldSpellCharges), OnUpdateSpellCharges, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_ITEM, offsetof(CGItemData, m_itemFieldEnchantment), OnUpdateEnchantments, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_OBJECT, offsetof(CGObjectData, m_entryID), OnUpdateItemID, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_ITEM, offsetof(CGItemData, m_itemFieldFlags), OnUpdateDynamicFlags, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_ITEM, offsetof(CGItemData, m_itemFieldDurability), OnUpdateDurability, nullptr);
    s_inventoryArt.Clear();
    s_itemByName.Clear();
}

static void LoadItemCacheCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    Item item = Item::Find(guid);

    if (!item || !success) {
        return;
    }

    Items::PostInitWithStats(item);

    CGPlayer_C* owner = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(item.Fields().m_itemFieldOwner, TYPE_PLAYER, __FILE__, __LINE__));

    if (owner) {
        owner->State().m_items.m_pendingItemCacheCount--;
    }
}

// The look of an item, as its record says it.
static void ReadLook(Item item, const ItemRec* rec) {
    CGUnitVirtualItem& look = item.State().m_look;

    look.m_classID = rec ? rec->m_classID : 0;
    look.m_subclassID = rec ? rec->m_subclassID : 0;
    look.m_material = rec ? rec->m_material : 0;
    look.m_inventoryType = rec ? rec->m_inventoryType : INVTYPE_NON_EQUIP;
    look.m_sheatheType = rec ? rec->m_sheatheType : 0;
    look.m_soundOverrideSubclassID = rec ? rec->m_soundOverrideSubclassID : -1;
}

void Items::Born(CGObject_C* object) {
    ItemState* state = new ItemState();
    AttachObjectBox(*object, Ecs::BOX_ITEM, state);
    object->m_state = state;
    object->m_behaviour = &g_behaviour;
    Item item = Item::From(object);

    ClntObjMgrHideObject(item.Guid());
    ReadLook(item, g_itemDB.GetRecord(item.Entry()));

    STORM_ASSERT(g_itemDBCache.GetRecord(item.Entry(), WOWGUID(), nullptr, nullptr, false));

    if (object->m_typeId == ID_CONTAINER) {
        CGContainerData& container = static_cast<ContainerFields*>(object->m_obj)->m_container;
        CGBag_C* bag = new CGBag_C();
        bag->m_numSlots = container.m_numSlots;
        bag->m_slots = container.m_slots;
        bag->m_guid = item.Guid();
        bag->m_hasBank = 0;
        state->m_bag = bag;
        AttachObjectBox(*object, Ecs::BOX_BAG, bag);
    }
}

void Items::Dying(Item item) {
    CGObject_C* object = item.Object();

    if (!item.State().m_statsInitialized) {
        g_itemDBCache.CancelCallback(item.Entry(), &LoadItemCacheCallback, object);
    }

    // The entity frees the boxes once the destructor of the object is done. An object without entity has none: they go now.
    if (!object->m_entity) {
        delete item.Bag();
        delete &item.State();
    }

    // From here on the object is an item for nobody.
    object->m_behaviour = &g_commonBehaviour;
    object->m_state = nullptr;
}

void Items::RequestItemCacheInfo(Item item) {
    WOWGUID guid = item.Guid();

    if (g_itemDBCache.GetRecord(item.Entry(), guid, &LoadItemCacheCallback, item.Object(), false)) {
        PostInitWithStats(item);
        return;
    }

    CGPlayer_C* owner = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(item.Fields().m_itemFieldOwner, TYPE_PLAYER, __FILE__, __LINE__));

    if (owner) {
        owner->State().m_items.m_pendingItemCacheCount++;
    }
}

static void Reenable(CGObject_C& object) {
    ObjectBase::Reenable(object);
    Item item = Item::From(&object);

    // What a bag holds comes back with it.
    if (const CGBag_C* bag = item.Bag()) {
        for (int32_t i = 0; i < bag->m_numSlots; i++) {
            if (bag->m_slots[i]) {
                ClntObjMgrReenableObject(bag->m_slots[i]);
            }
        }
    }
}

static void PostReenable(CGObject_C& object) {
    // The common one does not run: the flag of a pending PostReenable stays on an item that came back.
    Items::RequestItemCacheInfo(Item::From(&object));
}

void Items::PostInit(Item item, uint32_t time, const CClientObjCreate& create, bool reenable) {
    item.Object()->PostInit(time, create, reenable);
    RequestItemCacheInfo(item);
}

void Items::SetItemPurchaseData(Item item, std::unique_ptr<ItemPurchaseData> data) {
    ItemState& state = item.State();
    state.m_purchaseData = std::move(data);

    if (state.m_purchaseData) {
        state.m_purchaseDataPending = false;
    }
}

uint32_t Items::GetSpellItemEnchantmentId(Item item) {
    for (uint32_t i = 0; i < CGItemData::NUM_ENCHANTMENTS; i++) {
        uint32_t id = item.Fields().m_itemFieldEnchantment[i].id;

        if (!id) {
            continue;
        }

        SpellItemEnchantmentRec* rec = g_spellItemEnchantmentDB.GetRecord(id);

        if (!rec) {
            continue;
        }

        for (uint32_t j = 0; j < NUM_SPELL_ITEM_ENCHANTMENT_EFFECTS; j++) {
            if (rec->m_effectArg[j] && rec->m_effect[j] == ITEM_ENCHANTMENT_EFFECT::ENCHANTMENT_EFFECT_USE_SPELL) {
                return item.Fields().m_itemFieldEnchantment[i].id;
            }
        }
    }

    return 0;
}

bool Items::IsMetal(int32_t materialId) {
    MaterialRec* rec = g_materialDB.GetRecord(materialId);

    if (rec && (rec->m_flags & MATERIAL_FLAG_METAL)) {
        return true;
    }

    return false;
}

void Items::SetTranslated(Item item) {
    item.Fields().m_itemFieldFlags |= ITEM_DYNAMIC_FLAGS::ITEM_DFLAG_TRANSLATED;
}

void Items::UpdateExpirationTime(Item item, int32_t timeLeft) {
    if (timeLeft > 0) {
        item.State().m_expirationTime = timeLeft + static_cast<uint32_t>(time(nullptr));
    } else {
        item.State().m_expirationTime = 0;
    }
}

uint32_t Items::GetExpirationTimeLeft(Item item) {
    if (!item.State().m_expirationTime) {
        return 0;
    }

    int32_t left = item.State().m_expirationTime - static_cast<uint32_t>(time(nullptr));

    return left > 0 ? left : 0;
}

void Items::UpdateEnchantmentTime(Item item, int32_t slot, int32_t timeLeft) {
    STORM_ASSERT((slot >= 0) && (slot < CGItemData::NUM_ENCHANTMENTS));

    // The slot comes from a packet.
    if (static_cast<uint32_t>(slot) >= CGItemData::NUM_ENCHANTMENTS) {
        return;
    }

    if (timeLeft > 0) {
        item.State().m_enchantmentExpiration[slot] = FrameTime::s_curTimeMs + 1000 * timeLeft;
    } else {
        item.State().m_enchantmentExpiration[slot] = 0;
    }
}

uint32_t Items::GetEnchantmentTimeLeft(Item item, int32_t slot) {
    STORM_ASSERT((slot >= 0) && (slot < CGItemData::NUM_ENCHANTMENTS));

    uint32_t expiration = item.State().m_enchantmentExpiration[slot];

    if (expiration && static_cast<int32_t>(FrameTime::s_curTimeMs - expiration) < 0) {
        return expiration - FrameTime::s_curTimeMs;
    }

    return 0;
}

uint32_t Items::GetClassID(Item item) {
    ItemRec* rec = g_itemDB.GetRecord(item.Entry());

    return rec ? rec->m_classID : 0;
}

uint32_t Items::GetSubtypeID(Item item) {
    ItemRec* rec = g_itemDB.GetRecord(item.Entry());

    return rec ? rec->m_subclassID : 0;
}

INVENTORY_TYPES Items::GetInventoryType(Item item) {
    ItemRec* rec = g_itemDB.GetRecord(item.Entry());

    return rec ? rec->m_inventoryType : INVTYPE_NON_EQUIP;
}

uint32_t Items::GetDisplayID(Item item) {
    ItemRec* rec = g_itemDB.GetRecord(item.Entry());

    return rec ? rec->m_displayInfoID : 0;
}

SHEATHE_TYPE Items::GetSheatheType(Item item) {
    ItemRec* rec = g_itemDB.GetRecord(item.Entry());

    return rec ? static_cast<SHEATHE_TYPE>(rec->m_sheatheType) : SHEATHE_NONE;
}

bool Items::IsPetition(Item item) {
    return GetItemStaticFlags(item, 0) & ITEM_STATIC_FLAGS::ITEM_FLAG_PETITION;
}

bool Items::HasSoulboundEnchant(Item item) {
    if (IsPetition(item)) {
        return false;
    }

    for (uint32_t i = 0; i < CGItemData::NUM_ENCHANTMENTS; i++) {
        uint32_t id = item.Fields().m_itemFieldEnchantment[i].id;

        if (!id) {
            continue;
        }

        SpellItemEnchantmentRec* rec = g_spellItemEnchantmentDB.GetRecord(id);

        if (rec && (rec->m_flags & ENCHANTMENT_FLAG_SOULBOUND)) {
            return true;
        }
    }

    return false;
}

int32_t Items::GetRandomItemSlot(Item item) {
    ItemRec* rec = g_itemDB.GetRecord(item.Entry());
    uint32_t inventoryType = rec ? rec->m_inventoryType : INVTYPE_NON_EQUIP;

    switch (inventoryType) {
        case INVTYPE_NON_EQUIP:
        case INVTYPE_BAG:
        case INVTYPE_TABARD:
        case INVTYPE_AMMO:
        case INVTYPE_QUIVER:
        case INVTYPE_RELIC:
            return -1;

        case INVTYPE_HEAD:
        case INVTYPE_BODY:
        case INVTYPE_CHEST:
        case INVTYPE_LEGS:
        case INVTYPE_2HWEAPON:
        case INVTYPE_ROBE:
            return 0;

        case INVTYPE_NECK:
        case INVTYPE_WRISTS:
        case INVTYPE_FINGER:
        case INVTYPE_SHIELD:
        case INVTYPE_CLOAK:
        case INVTYPE_HOLDABLE:
            return 2;

        case INVTYPE_SHOULDERS:
        case INVTYPE_WAIST:
        case INVTYPE_FEET:
        case INVTYPE_HANDS:
        case INVTYPE_TRINKET:
            return 1;

        case INVTYPE_WEAPON:
        case INVTYPE_WEAPONMAINHAND:
        case INVTYPE_WEAPONOFFHAND:
            return 3;

        case INVTYPE_RANGED:
        case INVTYPE_THROWN:
        case INVTYPE_RANGEDRIGHT:
            return 4;

        default:
            return -1;
    }
}

int32_t Items::GetPrismaticSocketCount(Item item) {
    if (IsPetition(item)) {
        return 0;
    }

    uint32_t id = item.Fields().m_itemFieldEnchantment[CGItemData::ENCHANTMENT_SLOT::PRISMATIC].id;

    if (!id) {
        return 0;
    }

    SpellItemEnchantmentRec* rec = g_spellItemEnchantmentDB.GetRecord(id);

    if (!rec) {
        return 0;
    }

    for (uint32_t i = 0; i < NUM_SPELL_ITEM_ENCHANTMENT_EFFECTS; i++) {
        if (rec->m_effect[i] == ITEM_ENCHANTMENT_EFFECT::ENCHANTMENT_EFFECT_PRISMATIC_SOCKET) {
            return rec->m_effectPointsMin[i];
        }
    }

    return 0;
}

void Items::OnRightClick(Item item) {
    Unit player = Unit::From(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (player && !Units::IsDeadOrGhost(player)) {
        CDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_AUTOSTORE_GROUND_ITEM));
        msg.Put(item.Guid().m_guid);
        msg.Finalize();
        ClientServices::Send2(&msg);
    }
}

void Items::RequestItemPurchaseData(Item item) {
    if (item.State().m_purchaseDataPending) {
        return;
    }

    item.State().m_purchaseDataPending = true;

    WDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_GET_ITEM_PURCHASE_DATA));
    msg.Put(item.Guid().m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

bool Items::HasEnchantments(Item item) {
    if (!IsPetition(item) && item.Fields().m_itemFieldEnchantment[CGItemData::ENCHANTMENT_SLOT::PERMANENT].id) {
        return true;
    }

    for (uint32_t i = CGItemData::ENCHANTMENT_SLOT::SOCKET_1; i < CGItemData::ENCHANTMENT_SLOT::SOCKET_3; i++) {
        if (!IsPetition(item) && item.Fields().m_itemFieldEnchantment[i].id) {
            return true;
        }
    }

    return !IsPetition(item) && item.Fields().m_itemFieldEnchantment[CGItemData::ENCHANTMENT_SLOT::PRISMATIC].id;
}

int32_t Items::NumBaseCharges(int32_t itemId) {
    WOWGUID guid = WOWGUID();
    ItemStats_C* stats = g_itemDBCache.GetRecord(itemId, guid, nullptr, nullptr, false);

    if (!stats) {
        return 0;
    }

    for (uint32_t i = 0; i < NUM_ITEM_SPELLS; i++) {
        if (stats->m_spellId[i] && stats->m_spellTrigger[i] == ITEM_SPELL_TRIGGER::ITEM_SPELL_TRIGGER_ON_USE) {
            return stats->m_spellCharges[i];
        }
    }

    return 0;
}

void Items::GetCooldowns(int32_t itemId, uint32_t& cooldown, uint32_t& categoryCooldown, uint32_t& category) {
    cooldown = 0;
    categoryCooldown = 0;
    category = 0;

    WOWGUID guid = WOWGUID();
    ItemStats_C* stats = g_itemDBCache.GetRecord(itemId, guid, nullptr, nullptr, false);

    if (!stats) {
        return;
    }

    for (uint32_t i = 0; i < NUM_ITEM_SPELLS; i++) {
        if (stats->m_spellId[i] && stats->m_spellTrigger[i] == ITEM_SPELL_TRIGGER::ITEM_SPELL_TRIGGER_ON_USE) {
            cooldown = stats->m_spellCooldown[i];
            categoryCooldown = stats->m_spellCategoryCooldown[i];
            category = stats->m_spellCategory[i];
            return;
        }
    }
}

char* Items::BuildItemName(char* buffer, uint32_t size, int32_t itemId, int32_t randomPropertiesId) {
    *buffer = '\0';

    WOWGUID guid = WOWGUID();
    ItemStats_C* stats = g_itemDBCache.GetRecord(itemId, guid, nullptr, nullptr, false);

    if (!stats) {
        return nullptr;
    }

    const char* name = stats->m_name[0];

    if (!name) {
        return nullptr;
    }

    if (randomPropertiesId > 0) {
        ItemRandomPropertiesRec* rec = g_itemRandomPropertiesDB.GetRecord(randomPropertiesId);

        if (rec && rec->m_nameLang && *rec->m_nameLang) {
            SStrPrintf(buffer, size, FrameScript_GetFormat("ITEM_SUFFIX_TEMPLATE", -1, GENDER_NOT_APPLICABLE), name, rec->m_nameLang);

            return buffer;
        }
    }

    if (randomPropertiesId < 0) {
        ItemRandomSuffixRec* rec = g_itemRandomSuffixDB.GetRecord(-randomPropertiesId);
        const char* suffix = rec ? rec->m_name : "";
        SStrPrintf(buffer, size, FrameScript_GetFormat("ITEM_SUFFIX_TEMPLATE", -1, GENDER_NOT_APPLICABLE), name, suffix);

        return buffer;
    }

    SStrCopy(buffer, name, size);

    return buffer;
}

int32_t Items::GetOnUseSlot(Item item) {
    WOWGUID guid = ClntObjMgrGetActivePlayer();
    ItemStats_C* stats = g_itemDBCache.GetRecord(item.Entry(), guid, nullptr, nullptr, false);

    if (!stats) {
        return -1;
    }

    for (int32_t i = 0; i < NUM_ITEM_SPELLS; i++) {
        if (stats->m_spellId[i] && stats->m_spellTrigger[i] == ITEM_SPELL_TRIGGER::ITEM_SPELL_TRIGGER_ON_USE) {
            return i;
        }
    }

    return -1;
}

int32_t Items::GetUsableSpellCharges(Item item) {
    uint32_t id = GetSpellItemEnchantmentId(item);

    if (id) {
        SpellItemEnchantmentRec* rec = g_spellItemEnchantmentDB.GetRecord(id);

        if (rec) {
            for (uint32_t i = 0; i < NUM_SPELL_ITEM_ENCHANTMENT_EFFECTS; i++) {
                if (rec->m_effectArg[i] && rec->m_effect[i] == ITEM_ENCHANTMENT_EFFECT::ENCHANTMENT_EFFECT_USE_SPELL) {
                    return rec->m_charges;
                }
            }
        }
    }

    return NumBaseCharges(item.Entry());
}

int32_t Items::GetPageTextID(int32_t itemId, const WOWGUID& guid, void (*callback)(int32_t, const WOWGUID&, void*, bool)) {
    ItemStats_C* stats = g_itemDBCache.GetRecord(itemId, guid, callback, nullptr, false);

    return stats ? stats->m_pageText : 0;
}

const char* Items::GetObjectName(int32_t itemId) {
    WOWGUID guid = WOWGUID();
    ItemStats_C* stats = g_itemDBCache.GetRecord(itemId, guid, nullptr, nullptr, false);

    return stats ? stats->m_name[0] : nullptr;
}

uint32_t Items::GetBagFamily(Item item) {
    WOWGUID guid = WOWGUID();
    ItemStats_C* stats = g_itemDBCache.GetRecord(item.Entry(), guid, nullptr, nullptr, false);

    return stats ? stats->m_bagFamily : 0;
}

ItemStats_C* Items::GetStats(Item item) {
    WOWGUID guid = WOWGUID();

    return g_itemDBCache.GetRecord(item.Entry(), guid, nullptr, nullptr, false);
}

uint32_t Items::GetItemStaticFlags(Item item, int32_t index) {
    STORM_ASSERT(index >= 0 && index < NUM_ITEM_FLAG_FIELDS);

    WOWGUID guid = WOWGUID();
    ItemStats_C* stats = g_itemDBCache.GetRecord(item.Entry(), guid, nullptr, nullptr, false);

    return stats ? stats->m_flags[index] : 0;
}

bool Items::IsZoneBound(Item item) {
    WOWGUID guid = WOWGUID();
    ItemStats_C* stats = g_itemDBCache.GetRecord(item.Entry(), guid, nullptr, nullptr, false);

    return stats && stats->m_area;
}

bool Items::IsInstanceBound(Item item) {
    WOWGUID guid = WOWGUID();
    ItemStats_C* stats = g_itemDBCache.GetRecord(item.Entry(), guid, nullptr, nullptr, false);

    return stats && stats->m_map;
}

char* Items::GetFullItemName(Item item, char* buffer, uint32_t size) {
    int32_t randomPropertiesId = ((item.Fields().m_itemFieldFlags & ITEM_DYNAMIC_FLAGS::ITEM_DFLAG_WRAPPED) != 0) ? 0 : item.Fields().m_itemFieldRandomPropertiesId;

    return BuildItemName(buffer, size, item.Entry(), randomPropertiesId);
}

int32_t Items::GetRandomPropertyPoints(Item item) {
    WOWGUID guid = WOWGUID();
    ItemStats_C* stats = g_itemDBCache.GetRecord(item.Entry(), guid, nullptr, nullptr, false);

    if (!stats) {
        return 0;
    }

    uint32_t itemLevel = stats->m_itemLevel;
    uint32_t quality = stats->m_quality;
    uint32_t slot = GetRandomItemSlot(item);

    if (slot >= NUM_RAND_PROP_POINTS) {
        return 0;
    }

    RandPropPointsRec* rec = g_randPropPointsDB.GetRecord(itemLevel);

    if (!rec) {
        return 0;
    }

    switch (quality) {
        case ITEM_QUALITY_UNCOMMON:
            return rec->m_good[slot];

        case ITEM_QUALITY_RARE:
            return rec->m_superior[slot];

        case ITEM_QUALITY_EPIC:
            return rec->m_epic[slot];

        default:
            return 0;
    }
}

bool Items::HasOnUseEnchant(Item item) {
    return GetSpellItemEnchantmentId(item) != 0;
}

int32_t Items::GetCurrentSpellCharges(Item item) {
    if (GetSpellItemEnchantmentId(item)) {
        SpellItemEnchantmentRec* rec = g_spellItemEnchantmentDB.GetRecord(GetSpellItemEnchantmentId(item));

        if (rec) {
            for (uint32_t i = 0; i < NUM_SPELL_ITEM_ENCHANTMENT_EFFECTS; i++) {
                if (rec->m_effect[i] == ITEM_ENCHANTMENT_EFFECT::ENCHANTMENT_EFFECT_USE_SPELL && rec->m_effectArg[i]) {
                    if (!IsPetition(item)) {
                        return item.Fields().m_itemFieldEnchantment[i].charges;
                    }

                    return 0;
                }
            }
        }
    }

    int32_t slot = GetOnUseSlot(item);

    if (slot >= 0) {
        return GetSpellCharges(item, slot);
    }

    return 0;
}

bool Items::HasUseEffect(Item item) {
    if (GetItemStaticFlags(item, 0) & ITEM_STATIC_FLAGS::ITEM_FLAG_PLAYERCAST) {
        return true;
    }

    return GetSpellItemEnchantmentId(item) ? 1 : 0;
}

bool Items::IsBound(Item item) {
    if (item.Fields().m_itemFieldFlags & ITEM_DYNAMIC_FLAGS::ITEM_DFLAG_BOUND) {
        return true;
    }

    return HasSoulboundEnchant(item);
}

bool Items::IsPermanentlyBoundForTrade(Item item) {
    if (!(item.Fields().m_itemFieldFlags & ITEM_DYNAMIC_FLAGS::ITEM_DFLAG_BOUND) && !HasSoulboundEnchant(item)) {
        return false;
    }

    if ((item.Fields().m_itemFieldFlags & ITEM_DYNAMIC_FLAGS::ITEM_DFLAG_TIMED_BOUND_TRADE) != 0) {
        CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

        if (player && (item.Fields().m_itemFieldOwner) == player->m_obj->m_guid) {
            int32_t createPlayedTime = item.Fields().m_itemFieldCreatePlayedTime;

            return createPlayedTime - player->GetPlayedTime() + BIND_TRADE_PERIOD_SECONDS <= 0;
        }
    }

    return true;
}

int32_t Items::GetNumSockets(Item item) {
    int32_t sockets = 0;

    WOWGUID guid = WOWGUID();
    ItemStats_C* stats = g_itemDBCache.GetRecord(item.Entry(), guid, nullptr, nullptr, false);

    if (stats) {
        if (stats->m_socketColor[0]) {
            sockets = 1;
        }

        if (stats->m_socketColor[1]) {
            sockets++;
        }

        if (stats->m_socketColor[2]) {
            sockets++;
        }
    }

    return sockets + GetPrismaticSocketCount(item);
}

bool Items::IsBoundForTrade(Item item) {
    return IsPermanentlyBoundForTrade(item) || HasSoulboundEnchant(item);
}

int32_t Items::GetUseSpell(int32_t itemId) {
    WOWGUID none = { 0 };
    ItemStats_C* stats = g_itemDBCache.GetRecord(itemId, none, nullptr, nullptr, false);

    if (!stats) {
        return 0;
    }

    for (uint32_t i = 0; i < sizeof(stats->m_spellId) / sizeof(stats->m_spellId[0]); i++) {
        if (stats->m_spellId[i] && stats->m_spellTrigger[i] == ITEM_SPELL_TRIGGER::ITEM_SPELL_TRIGGER_ON_USE) {
            return stats->m_spellId[i];
        }
    }

    return 0;
}

void Items::RemoveNameFromCache(const char* name) {
    ItemByName* entry = s_itemByName.Ptr(name);

    if (entry) {
        s_itemByName.Delete(entry);
    }
}

void Items::GetSpellCooldownInfo(Item item, uint32_t& cooldown, uint32_t& categoryCooldown, uint32_t& category) {
    cooldown = 0;
    categoryCooldown = 0;
    category = 0;

    if (GetSpellItemEnchantmentId(item)) {
        SpellRec spell;

        if (g_spellDB.GetRecord(GetEnchantmentSpell(item, SPELL_EFFECT_NONE), &spell)) {
            cooldown = spell.m_recoveryTime;
            categoryCooldown = spell.m_categoryRecoveryTime;
            category = spell.m_category;
            return;
        }
    }

    GetCooldowns(item.Entry(), cooldown, categoryCooldown, category);
}

static void AddInventoryArtHash(int32_t displayId, const char* texture) {
    if (s_inventoryArt.Ptr(displayId, HASHKEY_NONE())) {
        return;
    }

    InventoryArt* art = s_inventoryArt.New(displayId, HASHKEY_NONE(), 0, 0);

    if (art->m_texture) {
        SMemFree(art->m_texture, __FILE__, __LINE__, 0);
        art->m_texture = nullptr;
    }

    if (texture && *texture) {
        art->m_texture = SStrDupA(texture, __FILE__, __LINE__);
    }
}

const char* Items::GetInventoryArt(int32_t displayId) {
    InventoryArt* art = s_inventoryArt.Ptr(displayId, HASHKEY_NONE());

    if (art && art->m_texture) {
        return art->m_texture;
    }

    ItemDisplayInfoRec display;

    if (g_itemDisplayInfoDB.GetRecord(displayId, &display)) {
        const char* icon = ViolenceGetLevel() >= VIOLENCELEVEL_HIGH || !*display.m_inventoryIcon[1] ? display.m_inventoryIcon[0] : display.m_inventoryIcon[1];

        if (icon) {
            if (*icon) {
                char buffer[260];

                if (TextureDiscoverFileType(icon) == TEXFILETYPE_TGA) {
                    TexturePickAlternateFilename(icon, TEXFILETYPE_TGA, buffer, sizeof(buffer));
                    icon = buffer;
                }

                AddInventoryArtHash(displayId, icon);
                art = s_inventoryArt.Ptr(displayId, HASHKEY_NONE());
                icon = art ? art->m_texture : nullptr;
            }

            if (icon && *icon) {
                return icon;
            }
        }
    }

    SysMsgPrintf(SYSMSG_ERROR, SYSMSG_FILTER_WORLD, "NOINVENTORYICON|%d", displayId);
    return "INV_Misc_QuestionMark";
}

const char* Items::GetInventoryArt(Item item) {
    ItemRec* rec = g_itemDB.GetRecord(item.Entry());

    if (rec) {
        return GetInventoryArt(rec->m_displayInfoID);
    }

    return GetInventoryArt(0);
}

void Items::GetInventoryArtPath(char* buffer, uint32_t size, int32_t displayId) {
    const char* path = ClientDBStringLookup(SLOOKUP_INVENTORYICONPATH);
    SStrPrintf(buffer, size, "%s%s%s", path, *path ? "\\" : "", GetInventoryArt(displayId));
}

void Items::GetInventoryArtPath(Item item, char* buffer, uint32_t size) {
    const char* path = ClientDBStringLookup(SLOOKUP_INVENTORYICONPATH);
    SStrPrintf(buffer, size, "%s%s%s", path, *path ? "\\" : "", GetInventoryArt(item));
}

bool Items::IsUsable(Item item) {
    const CGItemData& fields = item.Fields();
    bool wrapped = fields.m_itemFieldFlags & ITEM_DYNAMIC_FLAGS::ITEM_DFLAG_WRAPPED;

    return (wrapped || !fields.m_itemFieldMaxdurability || fields.m_itemFieldDurability) && !(fields.m_itemFieldFlags & ITEM_DYNAMIC_FLAGS::ITEM_DFLAG_UNUSABLE);
}

// A petition keeps its number and its signatures where the other items keep their first enchantment.
uint32_t Items::GetEnchantmentId(Item item, int32_t slot) {
    return IsPetition(item) ? 0 : item.Fields().m_itemFieldEnchantment[slot].id;
}

uint32_t Items::GetEnchantmentDuration(Item item, int32_t slot) {
    return IsPetition(item) ? 0 : item.Fields().m_itemFieldEnchantment[slot].duration;
}

int32_t Items::GetEnchantmentCharges(Item item, int32_t slot) {
    return IsPetition(item) ? 0 : item.Fields().m_itemFieldEnchantment[slot].charges;
}

int32_t Items::GetSpellCharges(Item item, int32_t slot) {
    STORM_ASSERT(slot < NUM_ITEM_SPELLS);

    return item.Fields().m_itemFieldSpellCharges[slot];
}

uint32_t Items::GetDurability(Item item) {
    if (item.Fields().m_itemFieldFlags & ITEM_DYNAMIC_FLAGS::ITEM_DFLAG_WRAPPED) {
        return 0;
    }

    return item.Fields().m_itemFieldDurability;
}

uint32_t Items::GetMaxDurability(Item item) {
    if (item.Fields().m_itemFieldFlags & ITEM_DYNAMIC_FLAGS::ITEM_DFLAG_WRAPPED) {
        return 0;
    }

    return item.Fields().m_itemFieldMaxdurability;
}

int32_t Items::GetPetitionSignatures(Item item) {
    if (GetItemStaticFlags(item, 0) & ITEM_STATIC_FLAGS::ITEM_FLAG_PETITION) {
        return item.Fields().m_itemFieldEnchantment[CGItemData::ENCHANTMENT_SLOT::PETITION].duration;
    }

    return 0;
}

int32_t Items::GetRandomPropertyValue(int32_t slot, int32_t randomPropertiesId, int32_t points) {
    float value = 0.0f;

    if (randomPropertiesId < 0) {
        ItemRandomSuffixRec* suffix = g_itemRandomSuffixDB.GetRecord(-randomPropertiesId);
        uint32_t index = slot - CGItemData::ENCHANTMENT_SLOT::RANDOM_PROPERTY_1;

        if (suffix && static_cast<int32_t>(index) >= 0 && index < 5) {
            value = suffix->m_allocationPct[index] * 0.0001f * points;
        }
    }

    return CMath::ftrunc(value);
}

int32_t Items::GetEnchantmentSpell(Item item, SPELL_EFFECT effect) {
    SpellRec spell;
    int32_t spellId = 0;
    ItemStats_C* stats = g_itemDBCache.GetRecord(item.Entry(), WOWGUID{ 0 }, nullptr, nullptr, false);

    if (!stats) {
        return 0;
    }

    for (uint32_t i = 0; i < NUM_ITEM_SPELLS; i++) {
        if (!stats->m_spellId[i] || stats->m_spellTrigger[i] != ITEM_SPELL_TRIGGER::ITEM_SPELL_TRIGGER_ON_USE) {
            continue;
        }

        bool match = effect == SPELL_EFFECT_NONE;

        if (!match && g_spellDB.GetRecord(stats->m_spellId[i], &spell)) {
            for (uint32_t j = 0; j < NUM_SPELL_EFFECTS; j++) {
                if (spell.m_effect[j] == effect) {
                    match = true;
                    break;
                }
            }
        }

        if (match) {
            spellId = stats->m_spellId[i];

            if (spellId) {
                return spellId;
            }

            break;
        }
    }

    for (uint32_t slot = 0; slot < CGItemData::NUM_ENCHANTMENTS; slot++) {
        SpellItemEnchantmentRec* enchant = g_spellItemEnchantmentDB.GetRecord(item.Fields().m_itemFieldEnchantment[slot].id);

        if (enchant) {
            for (uint32_t i = 0; i < NUM_SPELL_ITEM_ENCHANTMENT_EFFECTS; i++) {
                if (enchant->m_effect[i] == ITEM_ENCHANTMENT_EFFECT::ENCHANTMENT_EFFECT_USE_SPELL) {
                    spellId = enchant->m_effectArg[i];
                    break;
                }
            }
        }

        if (spellId) {
            break;
        }
    }

    return spellId;
}

int32_t Items::GetRepairCost(Item item) {
    ItemStats_C* stats = g_itemDBCache.GetRecord(item.Entry(), WOWGUID{ 0 }, nullptr, nullptr, false);

    if (!stats) {
        return 0;
    }

    // Nothing to repair: a wrapped item and one that does not wear are at 0 of 0.
    if (GetDurability(item) >= GetMaxDurability(item)) {
        return 0;
    }

    DurabilityCostsRec* costs = g_durabilityCostsDB.GetRecord(stats->m_itemLevel);

    if (!costs) {
        return 0;
    }

    uint32_t itemClass = GetClassID(item);

    if (itemClass != ITEM_CLASS::ITEM_CLASS_WEAPON && itemClass != ITEM_CLASS::ITEM_CLASS_ARMOR) {
        return 0;
    }

    uint32_t subClass = GetSubtypeID(item);
    int32_t cost;

    if (itemClass == ITEM_CLASS::ITEM_CLASS_WEAPON) {
        if (subClass > DurabilityCostsRec::NUM_WEAPON_SUBCLASS_COSTS) {
            return 0;
        }

        cost = costs->m_weaponSubClassCost[subClass];
    } else {
        if (itemClass != ITEM_CLASS::ITEM_CLASS_ARMOR || subClass > DurabilityCostsRec::NUM_ARMOR_SUBCLASS_COSTS) {
            return 0;
        }

        cost = costs->m_armorSubClassCost[subClass];
    }

    DurabilityQualityRec* quality = g_durabilityQualityDB.GetRecordByIndex(2 * stats->m_quality + 1);

    if (!quality) {
        return 0;
    }

    int32_t lost = GetMaxDurability(item) - GetDurability(item);
    int32_t result = CMath::fint_n(lost * quality->m_data * cost);
    return result ? result : 1;
}

bool Items::IsLocked(const LockRec* lock, int32_t itemLevel, int32_t* spellId, int32_t* skillValue, int32_t* requiredSkill, int32_t* lockIndex, Item* key, int32_t* entry) {
    bool locked = false;
    SpellRec spell;

    for (int32_t i = 0; i < NUM_LOCK_KEYS; i++) {
        LOCK_KEY_TYPE type = lock->m_type[i];

        if (!type) {
            continue;
        }

        if (type == LOCK_KEY_SKILL) {
            locked = true;

            for (uint32_t j = 0; j < s_openLockSpells.m_count; j++) {
                g_spellDB.GetRecord(s_openLockSpells.m_data[j], &spell);

                for (uint32_t effect = 0; effect < NUM_SPELL_EFFECTS; effect++) {
                    if (spell.m_effect[effect] != SPELL_EFFECT_OPEN_LOCK || spell.m_effectMiscValue[effect] != lock->m_Index[i]) {
                        continue;
                    }

                    int32_t required = lock->m_Skill[i] ? lock->m_Skill[i] : 5 * itemLevel;
                    int32_t minPoints;
                    int32_t maxPoints;
                    Spell_C_GetMinMaxPoints(&spell, effect, &minPoints, &maxPoints, 0, 0, 0, 0);

                    if (spellId) {
                        *spellId = s_openLockSpells.m_data[j];
                    }

                    if (skillValue) {
                        *skillValue = minPoints;
                    }

                    if (requiredSkill) {
                        *requiredSkill = required;
                    }

                    if (lockIndex) {
                        *lockIndex = lock->m_Index[i];
                    }

                    if (minPoints >= required) {
                        if (entry) {
                            *entry = i;
                        }

                        return false;
                    }
                }
            }
        } else if (type == LOCK_KEY_SPELL) {
            locked = true;

            g_spellDB.GetRecord(lock->m_Index[i], &spell);

            for (uint32_t effect = 0; effect < NUM_SPELL_EFFECTS; effect++) {
                if (spell.m_effect[effect] == SPELL_EFFECT_OPEN_LOCK) {
                    if (spellId) {
                        *spellId = spell.m_ID;
                    }

                    if (entry) {
                        *entry = i;
                    }

                    return false;
                }
            }
        } else if (type == LOCK_KEY_ITEM) {
            CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

            if (player) {
                locked = true;
                Item item = player->State().m_items.m_bag.FindItemOfType(lock->m_Index[i], BAG_SEARCH_NONE);

                if (item) {
                    if (spellId) {
                        *spellId = Items::GetEnchantmentSpell(item, SPELL_EFFECT_NONE);
                    }

                    if (key) {
                        *key = item;
                    }

                    if (entry) {
                        *entry = i;
                    }

                    return false;
                }
            }
        }
    }

    return locked;
}

int32_t Items::GetRandomPropertyValue(Item item, int32_t slot) {
    return GetRandomPropertyValue(slot, item.Fields().m_itemFieldRandomPropertiesId, GetRandomPropertyPoints(item));
}

bool Items::CanBeUsed(Item item) {
    return GetEnchantmentSpell(item, SPELL_EFFECT_NONE) != 0;
}

// Finds one item among those of a bag: `param` is the item itself.
static int32_t FindItemCallback(Item item, void* param) {
    return item == *static_cast<const Item*>(param);
}

static void SignalEvent(Item item, uint32_t event) {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (!player) {
        return;
    }

    CGBag_C* bag = &player->State().m_items.m_bag;

    if (!bag) {
        return;
    }

    WOWGUID container;
    uint32_t slot;

    if (!bag->FindItem(FindItemCallback, &item, container, slot, BAG_SEARCH_IGNORE_ITEM_STATE | BAG_SEARCH_BANK)) {
        return;
    }

    if (container == player->State().m_items.m_bag.m_guid) {
        if (slot <= INVSLOT_BAG3) {
            FrameScript_SignalEvent(event, "%d", slot + 1);
        } else if (slot >= BACKPACK_FIRST && slot <= BACKPACK_LAST) {
            FrameScript_SignalEvent(event, "%d%d", BACKPACK_CONTAINER, slot - BACKPACK_FIRST + 1);
        } else if ((slot >= BANKGENERIC_FIRST && slot <= BANKGENERIC_LAST) || (slot >= BANKBAG_FIRST && slot <= BANKBAG_LAST)) {
            FrameScript_SignalEvent(event, "%d%d", BANK_CONTAINER, slot - BANKGENERIC_FIRST + 1);
        } else if (slot >= KEYRING_FIRST && slot <= KEYRING_LAST) {
            FrameScript_SignalEvent(event, "%d%d", KEYRING_CONTAINER, slot - KEYRING_FIRST + 1);
        } else if (slot >= CURRENCYTOKEN_FIRST && slot <= CURRENCYTOKEN_LAST) {
            FrameScript_SignalEvent(event, "%d%d", CONTAINER_CURRENCY_TOKEN, slot - CURRENCYTOKEN_FIRST + 1);
        }

        return;
    }

    for (uint32_t i = 0; i < NUM_BAG_SLOTS; i++) {
        WOWGUID guid = WOWGUID{ bag->GetItemGuid(i + INVSLOT_BAG0) };

        if (guid == container) {
            FrameScript_SignalEvent(event, "%d%d", i + 1, slot + 1);
            return;
        }
    }

    for (uint32_t i = 0; i < NUM_BANKBAG_SLOTS; i++) {
        WOWGUID guid = WOWGUID{ bag->GetItemGuid(i + BANKBAG_FIRST) };

        if (guid == container) {
            FrameScript_SignalEvent(event, "%d%d", i + NUM_BAG_SLOTS + 1, slot + 1);
            return;
        }
    }
}

void Items::Lock(Item item) {
    if (!item.State().m_locked) {
        item.State().m_locked = true;
        SignalEvent(item, SCRIPT_EVENT_ITEM_LOCK_CHANGED);
        SignalEvent(item, SCRIPT_EVENT_ITEM_LOCKED);
    }
}

void Items::Unlock(Item item) {
    if (item.State().m_locked) {
        item.State().m_locked = false;
        SignalEvent(item, SCRIPT_EVENT_ITEM_LOCK_CHANGED);
        SignalEvent(item, SCRIPT_EVENT_ITEM_UNLOCKED);
    }
}

int32_t Items::UseItem(Item item, const WOWGUID& target, bool confirmed) {
    if (item.IsBag() || item.State().m_locked) {
        return 0;
    }

    WOWGUID none = WOWGUID();
    ItemStats_C* stats = g_itemDBCache.GetRecord(item.Entry(), none, nullptr, nullptr, false);

    if (!stats) {
        return 0;
    }

    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (!player) {
        return 0;
    }

    int32_t spellId = GetEnchantmentSpell(item, SPELL_EFFECT_NONE);
    SpellRec spell;
    int32_t hasSpell = g_spellDB.GetRecord(spellId, &spell);
    int16_t overrideId = static_cast<int16_t>(player->PlayerData().m_overrideSpellsID);

    if (overrideId) {
        OverrideSpellDataRec* overrideRec = g_overrideSpellDataDB.GetRecord(overrideId);

        if (overrideRec && !(overrideRec->m_flags & OVERRIDE_SPELL_DATA_FLAG_ALLOW_ITEMS)) {
            CGGameUI::DisplayError(ERR_CLIENT_LOCKED_OUT);
            return 0;
        }
    }

    if (Units::HasVehicleTransport(player) && !hasSpell) {
        WOWGUID transport;
        transport.m_guid = player->GetTransportGUID();
        Unit vehicle = Unit::Find(transport);

        if (vehicle) {
            VehicleSeatRec* seat = Units::GetVehicleSeatRec(vehicle, player->State().m_movement->m_transportSeat);

            if (seat && !(seat->m_flags & VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_CAN_ATTACK)) {
                CGGameUI::DisplayError(ERR_CLIENT_LOCKED_OUT);
                return 0;
            }
        }
    }

    if (Spell_C_IsTargeting() && Spell_C_CanTargetItems()) {
        CGGameUI::CastItemSpell(item.Guid(), 0);
        return 0;
    }

    if (stats->m_flags[0] & ITEM_STATIC_FLAGS::ITEM_FLAG_IS_WRAPPER) {
        if (item.Fields().m_itemFieldFlags & ITEM_DYNAMIC_FLAGS::ITEM_DFLAG_WRAPPED) {
            player->OpenWrappedItem(item);
        } else {
            CGPlayer_C::StartGiftWrap(item);
        }

        return 0;
    }

    if (stats->m_startQuest) {
        CGPlayer_C::QueryQuest(item.Guid(), stats->m_startQuest);
        return 0;
    }

    MapRec* map = g_mapDB.GetRecord(CGGameUI::m_iCurrentMapID);

    if (map && map->m_instanceType == MAP_INSTANCE_TYPE::MAP_INSTANCE_TYPE_ARENA_BATTLEFIELD && !(stats->m_flags[0] & ITEM_STATIC_FLAGS::ITEM_FLAG_IGNORE_DEFAULT_ARENA_RESTRICTIONS)) {
        uint32_t cooldown;
        uint32_t categoryCooldown;
        uint32_t category;

        if (stats->m_bonding == ITEM_BINDING::ITEM_BINDING_QUEST || (stats->m_flags[0] & ITEM_STATIC_FLAGS::ITEM_FLAG_NOT_USEABLE_IN_ARENA) || (GetSpellCooldownInfo(item, cooldown, categoryCooldown, category), GetUsableSpellCharges(item) < 0) || cooldown > 900000 || categoryCooldown > 900000) {
            CGGameUI::DisplayError(ERR_CANT_USE_ITEM_IN_ARENA);
            return 0;
        }
    }

    int32_t error = ERR_MAX_VALUE;

    if (!player->CanUseItem(stats, error)) {
        if (error != ERR_CANT_EQUIP_LEVEL_I) {
            CGGameUI::DisplayError(static_cast<UIErrors>(error));
        } else {
            CGGameUI::DisplayError(ERR_CANT_EQUIP_LEVEL_I, stats->m_requiredLevel);
        }

        return 0;
    }

    uint32_t enchantId = GetSpellItemEnchantmentId(item);

    if (enchantId) {
        SpellItemEnchantmentRec* enchant = g_spellItemEnchantmentDB.GetRecord(enchantId);

        if (enchant && enchant->m_requiredSkillID && static_cast<int32_t>(player->GetSkillValue(player->GetSkillIndex(enchant->m_requiredSkillID))) < enchant->m_requiredSkillRank) {
            CGGameUI::DisplayError(static_cast<UIErrors>(GetDisplayErrorByInventoryError(BAG_CANT_EQUIP_SKILL)));
            return 0;
        }
    }

    if (stats->m_pageText || (item.Fields().m_itemFieldFlags & ITEM_DYNAMIC_FLAGS::ITEM_DFLAG_HAS_ITEM_TEXT)) {
        CGItemText::SetItem(item.Guid(), 0);
        return 0;
    }

    if (!CGGameUI::m_hasControl) {
        int32_t allowed = 0;

        if (!hasSpell) {
            CGGameUI::DisplayError(ERR_CLIENT_LOCKED_OUT);
            return 0;
        }

        if ((player->Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_FLEEING) && ((spell.m_attributesExE & SPELL_ATTR5::SPELL_ATTR5_ALLOW_WHILE_FLEEING) || Spell_C_CancelsFear(player, &spell, nullptr))) {
            allowed = 1;
        }

        if ((player->Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_CONFUSED) && ((spell.m_attributesExE & SPELL_ATTR5::SPELL_ATTR5_ALLOW_WHILE_CONFUSED) || Spell_C_CancelsConfuse(player, &spell, nullptr))) {
            allowed = 1;
        }

        int32_t charmAllowed = Units::IsCharmed(player) && Spell_C_CancelsCharm(player, &spell, nullptr) ? 1 : allowed;

        if ((!(player->Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_ON_TAXI) || !(spell.m_attributes & SPELL_ATTR0::SPELL_ATTR0_ALLOW_WHILE_MOUNTED)) && !charmAllowed) {
            CGGameUI::DisplayError(ERR_CLIENT_LOCKED_OUT);
            return 0;
        }
    }

    if (stats->m_flags[0] & ITEM_STATIC_FLAGS::ITEM_FLAG_HAS_LOOT) {
        player->OpenLootItem(item);
        return 0;
    }

    if (stats->m_flags[0] & ITEM_STATIC_FLAGS::ITEM_FLAG_PETITION) {
        CGPlayer_C::RequestPetitionSignatures(item.Guid());
        return 0;
    }

    if (!GetEnchantmentSpell(item, SPELL_EFFECT_NONE)) {
        return 0;
    }

    if (GetInventoryType(item)) {
        if (item.Fields().m_itemFieldContained != ClntObjMgrGetActivePlayer()) {
            CGGameUI::DisplayError(ERR_MUST_EQUIP_ITEM);
            return 0;
        }

        if (GetMaxDurability(item) && !GetDurability(item)) {
            CGGameUI::DisplayError(ERR_MUST_REPAIR_DURABILITY);
            return 0;
        }

        int32_t slot = player->GetBag()->FindItemSlot(item.Guid());

        if (slot == INVSLOT_MAINHAND) {
            if (Units::IsDisarmed(player, 0)) {
                CGGameUI::DisplayError(ERR_CANT_USE_DISARMED);
                return 0;
            }
        } else if (slot == INVSLOT_OFFHAND) {
            if (Units::IsDisarmed(player, 1)) {
                CGGameUI::DisplayError(ERR_CANT_USE_DISARMED);
                return 0;
            }
        } else if (slot >= BACKPACK_FIRST) {
            CGGameUI::DisplayError(ERR_MUST_EQUIP_ITEM);
            return 0;
        }
    }

    if (hasSpell) {
        if (Spell_C_IsActiveSpell(&spell, player)) {
            if (!Spell_C_WasItemRecentlyUsed(item.Entry())) {
                Spell_C_CancelAura(&spell, player, -1);
            }

            return 0;
        }

        if (GetUsableSpellCharges(item) > 0 && !GetCurrentSpellCharges(item)) {
            CGGameUI::DisplayError(ERR_SPELL_FAILED_S, FrameScript_GetText("SPELL_FAILED_NO_CHARGES_REMAIN", -1, GENDER_NOT_APPLICABLE));
            return 0;
        }

        if (SpellRec::HasAura(&spell, SPELL_AURA_MOUNTED) && !Units::CanCurrentFormMount(player) && Units::CanAutoUnshift(player)) {
            Units::CancelShapeshiftForMount(player);
        }
    }

    if (Units::IsShapeShifted(player)) {
        SpellShapeshiftFormRec* form = g_spellShapeshiftFormDB.GetRecord(Units::GetShapeshiftForm(player));

        if (form && !(form->m_flags & SPELL_SHAPESHIFT_FORM_FLAG_CAN_USE_ITEMS) && (!(form->m_flags & SPELL_SHAPESHIFT_FORM_FLAG_CAN_USE_EQUIPPED_ITEMS) || !GetInventoryType(item)) && !(stats->m_flags[0] & ITEM_STATIC_FLAGS::ITEM_FLAG_USE_WHEN_SHAPESHIFTED)) {
            if (!Units::CanAutoUnshift(player)) {
                CGGameUI::DisplayError(ERR_NO_ITEMS_WHILE_SHAPESHIFTED);
                return 0;
            }

            Units::CancelShapeshift(player);
        }
    }

    if (stats->m_bonding != ITEM_BINDING::ITEM_BINDING_ON_USE || IsBound(item) || confirmed) {
        return Spell_C::CastSpell(spellId, item, target, false);
    }

    s_bindOnUseItem = item.Guid();
    s_bindOnUseTarget = target;
    FrameScript_SignalEvent(SCRIPT_EVENT_USE_BIND_CONFIRM, nullptr);
    return 0;
}

void Items::PostInitWithStats(Item item) {
    item.State().m_statsInitialized = true;
    ItemRec* rec = g_itemDB.GetRecord(item.Entry());
    ReadLook(item, rec);
    ItemDisplayInfoRec display;

    if (g_itemDisplayInfoDB.GetRecord(rec ? rec->m_displayInfoID : 0, &display)) {
        item.State().m_groupSounds = g_itemGroupSoundsDB.GetRecord(display.m_groupSoundIndex);
    } else {
        item.State().m_groupSounds = nullptr;
    }

    char name[1024];
    BuildItemName(name, sizeof(name), item.Entry(), (item.Fields().m_itemFieldFlags & ITEM_DYNAMIC_FLAGS::ITEM_DFLAG_WRAPPED) ? 0 : item.Fields().m_itemFieldRandomPropertiesId);

    if (!s_itemByName.Ptr(name)) {
        ItemByName* entry = s_itemByName.New(name, 0, 0);
        entry->m_itemId = item.Entry();
    }

    if (!CGGameUI::s_inWorld) {
        return;
    }

    if (item.Fields().m_itemFieldOwner == ClntObjMgrGetActivePlayer()) {
        WOWGUID none = WOWGUID();
        ItemStats_C* stats = g_itemDBCache.GetRecord(item.Entry(), none, nullptr, nullptr, false);
        CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

        if (stats->m_stackable <= 1) {
            CGGameUI::UnlockItem(item.Guid());
        } else if (player) {
            player->State().m_items.m_bag.UnlockItemsOfType(item.Entry(), 0);
        }

        if (player) {
            player->GetPendingEnchantTime(item);
            int32_t slot = player->State().m_items.m_bag.FindItemSlot(item.Guid());

            if (slot == INVSLOT_MAINHAND || slot == INVSLOT_OFFHAND) {
                CGActionBar::UpdateAttackAction();
            } else if (slot == INVSLOT_RANGED) {
                CGActionBar::UpdateRangedAttackAction();
            }
        }

        CGTradeSkillInfo::RefreshList(0);
        CGActionBar::UpdateItem(item.Entry());
        CGQuestLog::UpdateQuestItem(item.Entry());
        CGContainerInfo::UpdateItem(item.Guid());

        if ((stats->m_flags[0] & ITEM_STATIC_FLAGS::ITEM_FLAG_ITEM_PURCHASE_RECORD) && !item.State().m_purchaseData && !item.State().m_purchaseDataPending) {
            RequestItemPurchaseData(item);
        }

        if (CGActionBar::GetMultiCastSlotMaskForTotemCategory(stats->m_totemCategory)) {
            CGActionBar::UpdateMultiCastBar();
        }
    }

    Script_SendUnitSignal(item.Fields().m_itemFieldOwner, SCRIPT_EVENT_UNIT_INVENTORY_CHANGED);
}

bool Items::CanGoInSlot(int32_t itemId, uint32_t slot, int32_t bypass) {
    WOWGUID none = WOWGUID();
    ItemStats_C* stats = g_itemDBCache.GetRecord(itemId, none, nullptr, nullptr, false);

    if (!stats) {
        return false;
    }

    ItemRec* rec = g_itemDB.GetRecord(itemId);

    if (!rec) {
        return false;
    }

    if (slot == 0xFFFFFFFF) {
        return rec->m_classID == ITEM_CLASS::ITEM_CLASS_PROJECTILE;
    }

    if (static_cast<uint32_t>(rec->m_inventoryType) >= INVTYPE_COUNT) {
        return false;
    }

    if (slot == INVSLOT_RANGED) {
        if (bypass != (rec->m_inventoryType == INVTYPE_RELIC)) {
            return false;
        }

        return (s_inventoryTypeSlots[rec->m_inventoryType] & (1 << slot)) != 0;
    }

    if ((slot != INVSLOT_MAINHAND && slot != INVSLOT_OFFHAND) || rec->m_classID != ITEM_CLASS::ITEM_CLASS_WEAPON) {
        if (slot >= BACKPACK_FIRST) {
            return true;
        }

        return (s_inventoryTypeSlots[rec->m_inventoryType] & (1 << slot)) != 0;
    }

    if (slot == INVSLOT_OFFHAND) {
        if (rec->m_inventoryType != INVTYPE_2HWEAPON && rec->m_inventoryType != INVTYPE_WEAPONMAINHAND) {
            return (s_inventoryTypeSlots[rec->m_inventoryType] & (1 << slot)) != 0;
        }
    } else if (rec->m_inventoryType != INVTYPE_WEAPONOFFHAND) {
        return (s_inventoryTypeSlots[rec->m_inventoryType] & (1 << slot)) != 0;
    }

    if ((stats->m_flags[0] & ITEM_STATIC_FLAGS::ITEM_FLAG_REPORT_TO_GUILD_CHAT) || rec->m_subclassID == ITEM_SUBCLASS_WEAPON::ITEM_SUBCLASS_WEAPON_FIST_WEAPON) {
        return false;
    }

    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

    for (uint32_t i = 0; i < player->State().m_knowledge.m_equipBypassSkills.m_count; i++) {
        SpellRec spell;

        if (!g_spellDB.GetRecord(player->GetEquipBypassSkill(i), &spell) || rec->m_classID != spell.m_equippedItemClass || !((1 << rec->m_subclassID) & spell.m_equippedItemSubclass)) {
            continue;
        }

        bool found = false;

        for (int32_t invType = INVTYPE_NON_EQUIP; invType < INVTYPE_COUNT; invType++) {
            if (((1 << invType) & spell.m_equippedItemInvTypes) && (s_inventoryTypeSlots[invType] & (1 << slot))) {
                found = true;
            }
        }

        if (found) {
            return true;
        }
    }

    return false;
}

bool Items::CanGoInSlot(Item item, uint32_t slot, int32_t bypass) {
    return CanGoInSlot(item.Entry(), slot, bypass);
}

int32_t GetItemIDByName(const char* name) {
    const char* link = SStrStr(name, "item:");

    if (link) {
        return SStrToInt(link + 5);
    }

    ItemByName* entry = s_itemByName.Ptr(name);

    if (entry) {
        return entry->m_itemId;
    }

    return 0;
}

void Items::UpdateEnchantments(Item item) {
    if (IsPetition(item)) {
        return;
    }

    CGPlayer_C* owner = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(item.Fields().m_itemFieldOwner, TYPE_PLAYER, __FILE__, __LINE__));

    if (!owner) {
        return;
    }

    if (Units::IsActivePlayer(owner)) {
        CGActionBar::UpdateItem(item.Entry());
        CGTradeInfo::UpdatePlayerItem(item.Guid());
        CGContainerInfo::UpdateItem(item.Guid());
        CGCharacterInfo::UpdateItem(item.Guid());
        CGCharacterInfo::UpdateInventoryAlerts();
        CGItemSocketInfo::UpdateItem(item.Guid());
    }

    uint8_t slot = owner->FindSlotIndex(item.Guid());

    if (slot <= EQUIPPED_LAST) {
        owner->UpdateObjComponentVisualsSlot(owner->GetVisibleItem(slot), slot);
    }
}

int32_t Items::GetItemEnchantmentVisualID(Item item) {
    ItemDisplayInfoRec displayRec;
    ItemRec* rec = g_itemDB.GetRecord(item.Entry());
    int32_t displayId = rec ? rec->m_displayInfoID : 0;

    if (!g_itemDisplayInfoDB.GetRecord(displayId, &displayRec)) {
        return 0;
    }

    if (g_itemVisualsDB.GetRecord(displayRec.m_itemVisual)) {
        return -1;
    }

    for (uint32_t i = 0; i < CGItemData::NUM_ENCHANTMENTS; i++) {
        SpellItemEnchantmentRec* enchantment = g_spellItemEnchantmentDB.GetRecord(item.Fields().m_itemFieldEnchantment[i].id);

        if (enchantment && enchantment->m_itemVisual) {
            return enchantment->m_itemVisual;
        }
    }

    return 0;
}

void Items::UpdateSockets(Item item, uint32_t gem1, uint32_t gem2, uint32_t gem3, uint32_t socketBonus) {
    if (gem1) {
        item.Fields().m_itemFieldEnchantment[CGItemData::ENCHANTMENT_SLOT::SOCKET_1].id = gem1;
    }

    if (gem2) {
        item.Fields().m_itemFieldEnchantment[CGItemData::ENCHANTMENT_SLOT::SOCKET_2].id = gem2;
    }

    if (gem3) {
        item.Fields().m_itemFieldEnchantment[CGItemData::ENCHANTMENT_SLOT::SOCKET_3].id = gem3;
    }

    if (socketBonus) {
        item.Fields().m_itemFieldEnchantment[CGItemData::ENCHANTMENT_SLOT::SOCKET_BONUS].id = socketBonus;
    }

    UpdateEnchantments(item);
}

// The item goes out of range or is about to be destroyed: whatever shows it or waits for it lets go.
static void Disable(CGObject_C& object) {
    ObjectBase::Disable(object);
    Item item = Item::From(&object);

    if (CGLootInfo::m_lootObj == item.Guid()) {
        CGGameUI::CloseLoot(true, false, false);
    }

    WOWGUID guid = item.Guid();
    Spell_C_CancelSpellByCaster(guid);

    if (item.Guid() == CGGameUI::GetCursorItem()) {
        CGGameUI::ClearCursor(1, 1);
    }

    if (item.Guid() == CGItemText::m_itemGUID) {
        CGItemText::SetItem(WOWGUID(), 0);
    }

    if (!item.State().m_statsInitialized) {
        g_itemDBCache.CancelCallback(item.Entry(), &LoadItemCacheCallback, item.Object());
        CGPlayer_C* owner = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(item.Fields().m_itemFieldOwner, TYPE_PLAYER, __FILE__, __LINE__));

        if (owner) {
            owner->State().m_items.m_pendingItemCacheCount--;
        }
    }

    if (item.Fields().m_itemFieldOwner == ClntObjMgrGetActivePlayer()) {
        CGTradeSkillInfo::RefreshList(0);
        CGActionBar::UpdateItem(item.Entry());
        CGTradeInfo::RemovePlayerItem(item.Guid());
        CGQuestLog::UpdateQuestItem(item.Entry());
        CGCharacterInfo::UpdateItem(item.Guid());
        CGItemSocketInfo::RemoveItem(item.Guid());
    }
}

static void OnRightClick(CGObject_C& object) {
    Items::OnRightClick(Item::From(&object));
}

static const char* GetObjectName(const CGObject_C& object) {
    return Items::GetObjectName(object.GetEntryID());
}

static int32_t GetPageTextID(const CGObject_C& object, void (*callback)(int32_t, const WOWGUID&, void*, bool)) {
    return Items::GetPageTextID(object.GetEntryID(), object.m_obj->m_guid, callback);
}

CGBag_C* Items::BagOf(const CGObject_C& object) {
    return object.m_behaviour == &g_behaviour ? static_cast<const ItemState*>(object.m_state)->m_bag : nullptr;
}

constinit const ObjectBehaviour Items::g_behaviour = {
    .m_disable = &Disable,
    .m_reenable = &Reenable,
    .m_postReenable = &PostReenable,
    .m_onRightClick = &::OnRightClick,
    .m_getObjectName = &::GetObjectName,
    .m_getPageTextID = &::GetPageTextID,
};
