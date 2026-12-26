#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <windows.h>
#include "game/entities/appearance/Types.h"
#include "game/entities/items/Bag_C.h"
#include "game/entities/items/Container.h"
#include "game/entities/items/Item.h"
#include "game/entities/objects/ObjectBehaviour.h"
#include "game/entities/objects/Object_C.h"
#include "engine/math/CImVector.h"
#include "game/entities/units/UnitState.h"
#include "game/spells/SpellEnums.h"

struct CClientObjCreate;
class CImVector;
class ItemGroupSoundsRec;
class ItemStats_C;
class LockRec;

int32_t GetItemIDByName(const char* name);

/** The equipment slots each inventory type goes in, as a mask of 1 << INVENTORY_SLOTS. */
extern const uint32_t s_inventoryTypeSlots[INVTYPE_COUNT];

/** What an item bought for more than money cost, as the server told it: it can be given back for a while. */
struct ItemPurchaseData {
    static constexpr int32_t NUM_REFUND_ITEMS = 5;
    static constexpr int32_t REFUND_PERIOD_SECONDS = 7200;

    uint32_t m_money = 0;
    uint32_t m_honorPoints = 0;
    uint32_t m_arenaPoints = 0;
    uint32_t m_itemId[NUM_REFUND_ITEMS] = {};
    uint32_t m_itemCount[NUM_REFUND_ITEMS] = {};
    uint32_t m_unknown = 0;
    uint32_t m_purchasePlayedTime = 0; // the played time of the buyer then: the period counts from it
};

/**
 * What the client keeps of an item beside the fields the server sends: a box of its entity, from Items::Born to the
 * end of the object. It does not move: the look of the item is handed out by its address.
 */
struct ItemState : ObjectState {
    bool m_locked = false;              // the player waits for the server, or a window holds the item
    bool m_statsInitialized = false;    // its record came, and Items::PostInitWithStats ran
    bool m_purchaseDataPending = false; // the server was asked what it cost
    CGUnitVirtualItem m_look = {};      // what its record says of how it is held, shown and heard
    uint32_t m_expirationTime = 0;      // the second of the calendar it goes at, 0 without one
    uint32_t m_enchantmentExpiration[CGItemData::NUM_ENCHANTMENTS] = {}; // on the clock of the frames, 0 without one
    std::unique_ptr<ItemPurchaseData> m_purchaseData;
    const ItemGroupSoundsRec* m_groupSounds = nullptr;
    CGBag_C* m_bag = nullptr; // what a bag holds, a box of its own; null for the other items
};

/**
 * An item in the world of the client, or none: what a function takes and gives back. It is as good as the object
 * behind it: valid until the object goes, so what may destroy an item is followed by Item::Find with its GUID.
 */
class Item {
    public:
    Item() = default;
    /** None. */
    Item(std::nullptr_t) {}

    /** The item with this GUID; none when it is not there or is something else. */
    static Item Find(WOWGUID guid);
    /** The object itself when it is an item. */
    static Item From(CGObject_C* object);
    /** The item with this GUID when it is a bag. */
    static Item FindBag(WOWGUID guid);

    explicit operator bool() const {
        return this->m_object != nullptr;
    }

    bool operator==(const Item& other) const = default;

    CGObject_C* Object() const {
        return this->m_object;
    }

    WOWGUID Guid() const {
        return this->m_object->m_obj->m_guid;
    }

    uint32_t Entry() const {
        return this->m_object->m_obj->m_entryID;
    }

    /** The fields the server sends. */
    CGItemData& Fields() const {
        return static_cast<ItemFields*>(this->m_object->m_obj)->m_item;
    }

    ItemState& State() const {
        return static_cast<ItemState&>(*this->m_object->m_state);
    }

    /** What it holds, when it is a bag. */
    CGBag_C* Bag() const {
        return this->State().m_bag;
    }

    bool IsBag() const {
        return this->State().m_bag != nullptr;
    }

    private:
    explicit Item(CGObject_C* object) : m_object(object) {}

    CGObject_C* m_object = nullptr;
};

/** What is done with items and asked of them. An `item` is one that is there, unless a function says otherwise. */
namespace Items {
    constexpr int32_t BIND_TRADE_PERIOD_SECONDS = 7200;

    void Initialize();
    void Shutdown();

    /** What an item does otherwise than the other objects. */
    extern const ObjectBehaviour g_behaviour;
    /** What an object holds when it is a bag, null for any other. */
    CGBag_C* BagOf(const CGObject_C& object);

    // ---- The life of an item, as the object manager calls it: the object and its fields are there in each of them.

    void Born(CGObject_C* object);
    void PostInit(Item item, uint32_t time, const CClientObjCreate& create, bool reenable);
    /** Before the destructor of the object: what waits for the item is told, and what the client keeps of it goes. */
    void Dying(Item item);

    // ---- Records of items, by their number.

    char* BuildItemName(char* buffer, uint32_t size, int32_t itemId, int32_t randomPropertiesId);
    void GetCooldowns(int32_t itemId, uint32_t& cooldown, uint32_t& categoryCooldown, uint32_t& category);
    bool IsMetal(int32_t materialId);
    int32_t NumBaseCharges(int32_t itemId);
    void RemoveNameFromCache(const char* name);
    const char* GetInventoryArt(int32_t displayId);
    /** The icon of a display with the folder of the icons before it. */
    void GetInventoryArtPath(char* buffer, uint32_t size, int32_t displayId);
    /** With `bypass`, the slot of the ranged weapon takes a relic and nothing else. */
    bool CanGoInSlot(int32_t itemId, uint32_t slot, int32_t bypass);
    int32_t GetUseSpell(int32_t itemId);
    int32_t GetRandomPropertyValue(int32_t slot, int32_t randomPropertiesId, int32_t points);
    char* GetStatName(uint32_t stat, char* buffer, int32_t size);
    /** Whether the player cannot open a lock; what would open it goes to the pointers that are not null. */
    bool IsLocked(const LockRec* lock, int32_t itemLevel, int32_t* spellId, int32_t* skillValue, int32_t* requiredSkill, int32_t* lockIndex, Item* key, int32_t* entry);

    const char* GetObjectName(int32_t itemId);
    /** The first page of its text. Without a record yet, the callback is told when it comes. */
    int32_t GetPageTextID(int32_t itemId, const WOWGUID& guid, void (*callback)(int32_t, const WOWGUID&, void*, bool));

    // ---- What an item is.

    ItemStats_C* GetStats(Item item);
    char* GetFullItemName(Item item, char* buffer, uint32_t size);
    uint32_t GetItemStaticFlags(Item item, int32_t index);
    uint32_t GetClassID(Item item);
    uint32_t GetSubtypeID(Item item);
    uint32_t GetDisplayID(Item item);
    INVENTORY_TYPES GetInventoryType(Item item);
    SHEATHE_TYPE GetSheatheType(Item item);
    uint32_t GetBagFamily(Item item);
    const char* GetInventoryArt(Item item);
    void GetInventoryArtPath(Item item, char* buffer, uint32_t size);
    bool CanGoInSlot(Item item, uint32_t slot, int32_t bypass);
    bool IsPetition(Item item);
    int32_t GetPetitionSignatures(Item item);
    bool IsInstanceBound(Item item);
    bool IsZoneBound(Item item);

    // ---- The state it is in.

    bool IsUsable(Item item);
    uint32_t GetDurability(Item item);
    uint32_t GetMaxDurability(Item item);
    int32_t GetRepairCost(Item item);
    uint32_t GetExpirationTimeLeft(Item item);
    void UpdateExpirationTime(Item item, int32_t timeLeft);
    bool IsBound(Item item);
    bool IsBoundForTrade(Item item);
    bool IsPermanentlyBoundForTrade(Item item);
    bool HasSoulboundEnchant(Item item);
    void SetTranslated(Item item);
    /** Tells the interface that the lock of the item changed, when it did. */
    void Lock(Item item);
    void Unlock(Item item);
    void SetItemPurchaseData(Item item, std::unique_ptr<ItemPurchaseData> data);
    void RequestItemPurchaseData(Item item);
    /** Its record came: what it says of the item is read, and whatever shows the item is told. */
    void PostInitWithStats(Item item);
    void RequestItemCacheInfo(Item item);

    // ---- Its enchantments and its sockets.

    uint32_t GetEnchantmentId(Item item, int32_t slot);
    uint32_t GetEnchantmentDuration(Item item, int32_t slot);
    int32_t GetEnchantmentCharges(Item item, int32_t slot);
    uint32_t GetEnchantmentTimeLeft(Item item, int32_t slot);
    void UpdateEnchantmentTime(Item item, int32_t slot, int32_t timeLeft);
    void UpdateEnchantments(Item item);
    int32_t GetItemEnchantmentVisualID(Item item);
    uint32_t GetSpellItemEnchantmentId(Item item);
    bool HasEnchantments(Item item);
    bool HasOnUseEnchant(Item item);
    int32_t GetNumSockets(Item item);
    int32_t GetPrismaticSocketCount(Item item);
    void UpdateSockets(Item item, uint32_t gem1, uint32_t gem2, uint32_t gem3, uint32_t socketBonus);
    int32_t GetRandomItemSlot(Item item);
    int32_t GetRandomPropertyPoints(Item item);
    int32_t GetRandomPropertyValue(Item item, int32_t slot);

    // ---- Its use.

    int32_t UseItem(Item item, const WOWGUID& target, bool confirmed);
    void ConfirmBindOnUse();
    bool CanBeUsed(Item item);
    bool HasUseEffect(Item item);
    int32_t GetOnUseSlot(Item item);
    int32_t GetSpellCharges(Item item, int32_t slot);
    int32_t GetUsableSpellCharges(Item item);
    int32_t GetCurrentSpellCharges(Item item);
    /** The spell of its use that has this effect, any with SPELL_EFFECT_NONE; else the one of an enchantment. */
    int32_t GetEnchantmentSpell(Item item, SPELL_EFFECT effect);
    void GetSpellCooldownInfo(Item item, uint32_t& cooldown, uint32_t& categoryCooldown, uint32_t& category);
    void OnRightClick(Item item);
}
