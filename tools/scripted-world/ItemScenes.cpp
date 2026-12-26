#include "tools/scripted-world/ScriptedWorld.h"

#include <cmath>
#include "game/data/dbc/DBClient.h"
#include "game/ecs/Ecs.h"
#include "game/entities/items/Items.h"
#include "game/data/records/StationeryRec.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/objects/Types.h"
#include <cstdint>
#include "game/entities/items/Bag_C.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/units/Types.h"
#include "game/network/Types.h"
#include "game/spells/PendingSpellCastData.h"
#include "game/spells/SpellEnums.h"
#include "game/spells/Types.h"
#include "tools/scripted-world/Fields.h"

// Scene "items": the items and the bags of the character, as a player and an addon meet them. The character arrives
// with equipment, bags and a bank; items are made, moved, stacked, split, worn, taken off, enchanted, get gems, wear
// out, are used, locked, sold and bought back, traded, sent, read, looted, and are destroyed, some of them while a
// window shows them. The client does what a player would do, by the script functions; what it sends is in the trace;
// the scene then answers as a server does. The addon ScriptedWorldItems writes every event and what the script
// functions and the tooltips answer.
//
// The character stands on a map with nobody else but one person of every trade and one other player.

static const float PLACE[4] = { -8833.38f, 628.63f, 94.01f, 0.6f };

enum : uint16_t {
    F_ITEM_CREATOR = F_ITEM + CGItemData::ITEM_FIELD_CREATOR,
    F_ITEM_GIFTCREATOR = F_ITEM + CGItemData::ITEM_FIELD_GIFTCREATOR,
    F_ITEM_DURATION = F_ITEM + CGItemData::ITEM_FIELD_DURATION,
    F_ITEM_SPELL_CHARGES = F_ITEM + CGItemData::ITEM_FIELD_SPELL_CHARGES,
    F_ITEM_ENCHANTMENT = F_ITEM + CGItemData::ITEM_FIELD_ENCHANTMENT_1_1,
    F_PLAYER_BUYBACK_PRICE = F_PLAYER + CGPlayerLocalData::PLAYER_FIELD_BUYBACK_PRICE_1,
    F_PLAYER_BUYBACK_TIMESTAMP = F_PLAYER + CGPlayerLocalData::PLAYER_FIELD_BUYBACK_TIMESTAMP_1,
};

// The places of the character, as its fields count them from the head.
enum : uint16_t {
    SLOT_HEAD = 0,
    SLOT_CHEST = 4,
    SLOT_MAIN_HAND = 15,
    SLOT_BAG_1 = 19,
    SLOT_BAG_3 = 21,
    SLOT_BAG_4 = 22,
    SLOT_PACK = 22, // the first place of the backpack is 1
    SLOT_BANK = 39,
    SLOT_BANK_BAG = 67,
    SLOT_SOLD = 74,
    SLOT_KEY = 86,
    SLOT_TOKEN = 118,
};

// The places of an enchantment in an item.
enum : uint32_t { ENCHANT_LASTING = 0, ENCHANT_PASSING = 1, ENCHANT_GEM_1 = 2, ENCHANT_GEM_2 = 3, ENCHANT_GEM_3 = 4, ENCHANT_BONUS = 5 };

// Items of the scene, by the low part of their GUID.
enum : uint32_t {
    POTIONS = 300, CLOTH, CLOTH_SMALL, CHEST, RED_GEMS, BLUE_GEM, BOOK, BOX, STONE, SPARE_SWORD, LETTER, GIFT, QUEST_ITEM, TIMED, CHARTER,
    BANK_CLOTH, BANK_BAG, BANK_BAG_GEM, BANK_BAG_CLOTH, KEY, TOKEN, CLOTH_SPLIT, NEW_POTIONS, BOUGHT, UNKNOWN, NEW_BAG, BACK_ITEM,
};

static const uint32_t SPELL_POTION = 439;      // a healing potion
static const uint32_t SPELL_SHARPEN = 2828;    // sharpens a blade: it asks for an item
static const uint32_t PAGE_ONE = 900001;
static const uint32_t PAGE_TWO = 900002;
static const uint32_t QUEST = 900010;
static const uint32_t ENTRY_KEPT_BACK = 900100; // an item whose record the server does not send at once

static uint32_t s_potion, s_cloth, s_chest, s_redGem, s_blueGem, s_book, s_box, s_stone, s_sword, s_letter, s_gift, s_questItem, s_timed, s_charter, s_key, s_token, s_bag;
static uint32_t s_redEnchant, s_blueEnchant, s_enchant;
static Thing s_trader, s_friend;

// ---- What the server holds

static Thing& ItemOf(uint32_t low) {
    for (Thing& item : g_server.carried) {
        if (item.guid == GuidItem(low)) {
            return item;
        }
    }

    static Thing nothing;
    Check(false, "the server has no item %u", low);
    nothing = Thing();
    return nothing;
}

static uint16_t SlotField(const Thing& holder, uint16_t slot) {
    return static_cast<uint16_t>((holder.typeId == ID_PLAYER ? F_PLAYER_INV_SLOT_HEAD : F_CONTAINER_SLOT_1) + 2 * slot);
}

// Who holds: the character for a number of 0, else the bag with this number.
static Thing& Holder(uint32_t bag) {
    return bag ? ItemOf(bag) : g_server.player;
}

static uint32_t At(uint32_t bag, uint16_t slot) {
    const Thing& holder = Holder(bag);
    return holder.Get(SlotField(holder, slot));
}

// Fields of objects the client knows, in one message: a server names an object once in it, with all that changed.
struct Changes : Update {
    std::vector<std::pair<uint64_t, std::map<uint16_t, uint32_t>>> objects;

    std::map<uint16_t, uint32_t>& Of(uint64_t guid) {
        for (auto& [known, values] : this->objects) {
            if (known == guid) {
                return values;
            }
        }

        return this->objects.emplace_back(guid, std::map<uint16_t, uint32_t>()).second;
    }

    void Send() {
        for (const auto& [guid, values] : this->objects) {
            this->Values(guid, values);
        }

        Update::Send();
    }
};

static void Tell(Changes& update, const Thing& thing, uint16_t field, uint16_t count = 1) {
    std::map<uint16_t, uint32_t>& values = update.Of(thing.guid);

    for (uint16_t i = 0; i < count; i++) {
        values[static_cast<uint16_t>(field + i)] = thing.Get(static_cast<uint16_t>(field + i));
    }
}

// Puts an item (0: nothing) in a place, for the server and, with an update, for the client.
static void Put(uint32_t low, uint32_t bag, uint16_t slot, Changes* update) {
    Thing& holder = Holder(bag);
    uint16_t field = SlotField(holder, slot);
    holder.SetGuid(field, low ? GuidItem(low) : 0);

    if (low) {
        Thing& item = ItemOf(low);
        item.SetGuid(F_ITEM_CONTAINED, holder.guid);

        if (update) {
            Tell(*update, item, F_ITEM_CONTAINED, 2);
        }
    }

    if (update) {
        Tell(*update, holder, field, 2);
    }

    if (!bag && slot < SLOT_BAG_1) {
        uint16_t visible = static_cast<uint16_t>(F_PLAYER_VISIBLE_ITEM_1 + 2 * slot);
        g_server.player.Set(visible, low ? ItemOf(low).Get(F_ENTRY) : 0);

        if (update) {
            Tell(*update, g_server.player, visible);
        }
    }
}

// What is in two places changes places, as a server answers a move.
static void Swap(uint32_t bagA, uint16_t slotA, uint32_t bagB, uint16_t slotB) {
    uint32_t a = At(bagA, slotA);
    uint32_t b = At(bagB, slotB);
    Changes update;
    Put(b, bagA, slotA, &update);
    Put(a, bagB, slotB, &update);
    update.Send();
}

static Thing& Make(uint32_t low, uint32_t entry, uint32_t count = 1) {
    Thing item = MakeItem(entry, low, g_server.player.guid, g_server.player.guid);
    uint32_t durability = g_server.items[entry].maxDurability;
    item.Set(F_ITEM_STACK_COUNT, count).Set(F_ITEM_DURABILITY, durability).Set(F_ITEM_MAXDURABILITY, durability);
    g_server.carried.push_back(item);
    return g_server.carried.back();
}

// A new item in a place while the character is in the world: its record, the item, then the place.
static void Give(uint32_t low, uint32_t entry, uint32_t count, uint32_t bag, uint16_t slot) {
    ServerTellItem(entry);
    Make(low, entry, count);
    Put(low, bag, slot, nullptr);
    Changes update;
    update.Create(ItemOf(low), true);
    Tell(update, Holder(bag), SlotField(Holder(bag), slot), 2);
    update.Send();
}

// What the server destroyed since the start.
static std::set<uint64_t> s_destroyed;

static void Forget(uint32_t low) {
    s_destroyed.insert(GuidItem(low));
    std::erase_if(g_server.carried, [low](const Thing& item) { return item.guid == GuidItem(low); });
}

enum class Order { ItemFirst, PlaceFirst };

// An item is destroyed: the item goes first and the place is emptied after, or the other way round.
static void Destroy(uint32_t low, uint32_t bag, uint16_t slot, Order order = Order::ItemFirst) {
    Put(0, bag, slot, nullptr);

    if (order == Order::ItemFirst) {
        SendDestroy(GuidItem(low), false);
    }

    Changes update;
    Tell(update, Holder(bag), SlotField(Holder(bag), slot), 2);
    update.Send();

    if (order == Order::PlaceFirst) {
        SendDestroy(GuidItem(low), false);
    }

    Forget(low);
}

static void SetCount(uint32_t low, uint32_t count) {
    Changes update;
    Tell(update, ItemOf(low).Set(F_ITEM_STACK_COUNT, count), F_ITEM_STACK_COUNT);
    update.Send();
}

static void SetEnchantment(Thing& item, uint32_t place, uint32_t enchant, uint32_t durationMs = 0, uint32_t charges = 0) {
    uint16_t field = static_cast<uint16_t>(F_ITEM_ENCHANTMENT + 3 * place);
    item.Set(field, enchant).Set(static_cast<uint16_t>(field + 1), durationMs).Set(static_cast<uint16_t>(field + 2), charges);
}

static void TellEnchantment(Changes& update, const Thing& item, uint32_t place) {
    Tell(update, item, static_cast<uint16_t>(F_ITEM_ENCHANTMENT + 3 * place), 3);
}

// ---- The records

static uint32_t Entry(uint32_t nth, const char* name, uint32_t itemClass, uint32_t subClass) {
    uint32_t entry = ItemEntryFor(0, nth, name);
    ItemTemplate& item = g_server.items[entry];
    item.itemClass = itemClass;
    item.subClass = subClass;
    item.quality = 1;
    item.requiredLevel = 0;
    item.maxDurability = 0;
    Check(entry != 0, "Item.dbc has an item for: %s", name);
    return entry;
}

// The first gem of a colour whose item the files of the game know.
static uint32_t Gem(int32_t color, const char* name, uint32_t& enchantId) {
    for (int32_t i = 0; i < g_gemPropertiesDB.GetNumRecords(); i++) {
        GemPropertiesRec* gem = g_gemPropertiesDB.GetRecordByIndex(i);
        SpellItemEnchantmentRec* enchant = gem->m_type == color ? g_spellItemEnchantmentDB.GetRecord(gem->m_enchantID) : nullptr;
        ItemRec* record = enchant && enchant->m_srcItemID ? g_itemDB.GetRecord(enchant->m_srcItemID) : nullptr;

        if (!record) {
            continue;
        }

        ItemTemplate& item = g_server.items[record->m_id];
        item.name = name;
        item.itemClass = ITEM_CLASS_GEM;
        item.displayId = record->m_displayInfoID;
        item.quality = 3;
        item.requiredLevel = 0;
        item.stackable = 20;
        item.sellPrice = 900;
        item.maxDurability = 0;
        item.gemProperties = gem->m_id;
        enchantId = enchant->m_ID;
        return record->m_id;
    }

    Check(false, "the files of the game have a gem of the colour %d", color);
    return 0;
}

static void MakeRecords() {
    s_potion = Entry(100, "Scripted Potion", ITEM_CLASS_CONSUMABLE, ITEM_SUBCLASS_CONSUMABLE_POTION);
    ItemTemplate& potion = g_server.items[s_potion];
    potion.stackable = 20;
    potion.sellPrice = 25;
    potion.buyPrice = 100;
    potion.spell = SPELL_POTION;
    potion.spellCharges = -1;
    potion.spellCooldown = 60000;
    potion.description = "Tastes of ink.";

    s_cloth = Entry(101, "Scripted Cloth", ITEM_CLASS_TRADE_GOODS, 5);
    g_server.items[s_cloth].stackable = 20;
    g_server.items[s_cloth].sellPrice = 50;

    s_redGem = Gem(2, "Scripted Red Gem", s_redEnchant);
    s_blueGem = Gem(8, "Scripted Blue Gem", s_blueEnchant);

    s_chest = ItemEntryFor(5, 60, "Scripted Spare Chestpiece");
    ItemTemplate& chest = g_server.items[s_chest];
    chest.requiredLevel = 0;
    chest.sellPrice = 12345;
    chest.armor = 640;
    chest.statType = 4;
    chest.statValue = 55;
    chest.bonding = ITEM_BINDING_ON_EQUIP;
    chest.socketColor[0] = 2;
    chest.socketColor[1] = 8;
    chest.socketColor[2] = 4;
    chest.socketBonus = s_redEnchant;

    s_sword = ItemEntryFor(13, 60, "Scripted Spare Sword");
    ItemTemplate& sword = g_server.items[s_sword];
    sword.requiredLevel = 0;
    sword.sellPrice = 4321;
    sword.damageMin = 100.0f;
    sword.damageMax = 200.0f;

    s_book = Entry(103, "Scripted Book", ITEM_CLASS_MISCELLANEOUS, 0);
    g_server.items[s_book].pageText = PAGE_ONE;

    s_letter = Entry(104, "Scripted Letter", ITEM_CLASS_MISCELLANEOUS, 0);
    g_server.items[s_letter].flags = ITEM_FLAG_HAS_TEXT;

    s_box = Entry(105, "Scripted Box", ITEM_CLASS_MISCELLANEOUS, 0);
    g_server.items[s_box].flags = ITEM_FLAG_HAS_LOOT;
    g_server.items[s_box].lockId = 5;

    s_stone = Entry(106, "Scripted Sharpening Stone", ITEM_CLASS_CONSUMABLE, ITEM_SUBCLASS_CONSUMABLE_ITEM_ENHANCEMENT);
    g_server.items[s_stone].stackable = 20;
    g_server.items[s_stone].spell = SPELL_SHARPEN;
    g_server.items[s_stone].spellCharges = -1;

    s_gift = Entry(107, "Scripted Gift", ITEM_CLASS_MISCELLANEOUS, 0);
    g_server.items[s_gift].flags = ITEM_FLAG_IS_WRAPPER;

    s_questItem = Entry(108, "Scripted Clue", ITEM_CLASS_QUEST, 0);
    g_server.items[s_questItem].bonding = ITEM_BINDING_QUEST;
    g_server.items[s_questItem].startQuest = QUEST;

    s_timed = Entry(109, "Scripted Ice", ITEM_CLASS_MISCELLANEOUS, 0);
    g_server.items[s_timed].duration = 7200;
    g_server.items[s_timed].flags = ITEM_FLAG_CONJURED;

    s_charter = Entry(110, "Scripted Charter", ITEM_CLASS_MISCELLANEOUS, 0);
    g_server.items[s_charter].flags = ITEM_FLAG_PETITION;

    s_key = Entry(111, "Scripted Key", ITEM_CLASS_KEY, 0);
    g_server.items[s_key].bagFamily = ITEM_BAG_FAMILY_MASK_KEYS;

    s_token = Entry(112, "Scripted Token", ITEM_CLASS_MONEY, 0);
    g_server.items[s_token].bagFamily = ITEM_BAG_FAMILY_MASK_CURRENCY_TOKENS;
    g_server.items[s_token].stackable = 1000;

    s_bag = ItemEntryFor(18, 5, "Scripted Bag");
    g_server.items[s_bag].maxDurability = 0;
    g_server.items[s_bag].sellPrice = 700;
    s_enchant = 1900; // a lasting enchantment of a weapon

    // What the character wears can be put on again.
    for (uint16_t slot = 0; slot < SLOT_BAG_1; slot++) {
        ItemTemplate& worn = g_server.items[ItemOf(At(0, slot)).Get(F_ENTRY)];
        worn.requiredLevel = 0;
        worn.sellPrice = 1000 + slot;
    }

    // The client writes a letter only on paper whose record it has: it asks for them when it enters the world.
    for (int32_t i = 0; i < g_stationeryDB.GetNumRecords(); i++) {
        g_server.items[g_stationeryDB.GetRecordByIndex(i)->m_itemID].name = "Scripted Paper";
    }

    Check(g_spellItemEnchantmentDB.GetRecord(s_enchant) != nullptr, "the files of the game have the enchantment %u", s_enchant);
    Check(g_lockDB.GetRecord(5) != nullptr, "the files of the game have the lock of the box");
}

static void Arrive(uint32_t low, uint32_t entry, uint32_t count, uint32_t bag, uint16_t slot) {
    Make(low, entry, count);
    Put(low, bag, slot, nullptr);
}

static void MakeInventory() {
    uint32_t bag1 = At(0, SLOT_BAG_1);
    Arrive(POTIONS, s_potion, 5, 0, SLOT_PACK + 6);
    Arrive(CLOTH, s_cloth, 12, 0, SLOT_PACK + 7);
    Arrive(CLOTH_SMALL, s_cloth, 5, 0, SLOT_PACK + 8);
    Arrive(CHEST, s_chest, 1, 0, SLOT_PACK + 9);
    Arrive(RED_GEMS, s_redGem, 2, 0, SLOT_PACK + 10);
    Arrive(BLUE_GEM, s_blueGem, 1, 0, SLOT_PACK + 11);
    Arrive(BOOK, s_book, 1, 0, SLOT_PACK + 12);
    Arrive(BOX, s_box, 1, 0, SLOT_PACK + 13);
    Arrive(STONE, s_stone, 2, 0, SLOT_PACK + 14);
    Arrive(SPARE_SWORD, s_sword, 1, 0, SLOT_PACK + 15);
    Arrive(QUEST_ITEM, s_questItem, 1, bag1, 3);
    Arrive(GIFT, s_gift, 1, bag1, 4);
    Arrive(LETTER, s_letter, 1, bag1, 5);
    Arrive(TIMED, s_timed, 1, bag1, 6);
    Arrive(CHARTER, s_charter, 1, bag1, 7);
    Arrive(BANK_CLOTH, s_cloth, 7, 0, SLOT_BANK);
    Arrive(BANK_BAG, s_bag, 1, 0, SLOT_BANK_BAG);
    Arrive(BANK_BAG_GEM, s_redGem, 1, BANK_BAG, 0);
    Arrive(BANK_BAG_CLOTH, s_cloth, 20, BANK_BAG, 5);
    Arrive(KEY, s_key, 1, 0, SLOT_KEY);
    Arrive(TOKEN, s_token, 40, 0, SLOT_TOKEN);

    ItemOf(POTIONS).Set(F_ITEM_SPELL_CHARGES, static_cast<uint32_t>(-1));
    ItemOf(STONE).Set(F_ITEM_SPELL_CHARGES, static_cast<uint32_t>(-1));
    ItemOf(LETTER).Set(F_ITEM_FLAGS, ITEM_DFLAG_HAS_ITEM_TEXT).SetGuid(F_ITEM_CREATOR, GuidPlayer(6300));
    ItemOf(GIFT).Set(F_ITEM_FLAGS, ITEM_DFLAG_WRAPPED).SetGuid(F_ITEM_GIFTCREATOR, GuidPlayer(6300));
    ItemOf(TIMED).Set(F_ITEM_DURATION, 7200);
    ItemOf(BOX).Set(F_ITEM_FLAGS, ITEM_DFLAG_UNLOCKED);
    // The helm is worn out, the boots are broken, the sword has two enchantments, the ring was made by somebody.
    ItemOf(At(0, SLOT_HEAD)).Set(F_ITEM_DURABILITY, 15);
    ItemOf(At(0, 7)).Set(F_ITEM_DURABILITY, 0);
    ItemOf(At(0, 10)).SetGuid(F_ITEM_CREATOR, GuidPlayer(6300)).Set(F_ITEM_FLAGS, ITEM_DFLAG_BOUND);
    SetEnchantment(ItemOf(At(0, SLOT_MAIN_HAND)), ENCHANT_LASTING, s_enchant);
    // One place more in the bank was bought: the third byte.
    g_server.player.SetBytes(F_PLAYER_BYTES_2, 3, 0, 2, 2);
}

// ---- The steps

static uint32_t s_boxChecks;

// A check that writes only when it fails.
template <typename... Args>
static void Fault(bool ok, const char* format, Args... args) {
    s_boxChecks++;

    if (!ok) {
        Check(false, format, args...);
    }
}

// What the client keeps of an item is a box of its entity, and what a bag holds is another: every item and every bag
// has its own, in range or not, nothing else has one, and the world counts no other. An item that was destroyed is
// given back to nobody.
static void CheckBoxes() {
    ObjectMgr* manager = ClntObjMgrGetCurrent();

    if (!manager) {
        return;
    }

    uint32_t items = 0;
    uint32_t bags = 0;

    for (auto* table : { &manager->m_objects, &manager->m_lazyCleanupObjects }) {
        for (CGObject_C* object = table->Head(); object; object = table->Next(object)) {
            bool isItem = (object->m_obj->m_type & TYPE_ITEM) != 0;
            bool isBag = (object->m_obj->m_type & TYPE_CONTAINER) != 0;
            uint64_t guid = object->m_obj->m_guid.m_guid;
            items += isItem ? 1 : 0;
            bags += isBag ? 1 : 0;
            const Item item = Item::From(object);
            Fault(static_cast<bool>(item) == isItem, "%016llX has the state of an item exactly when it is one", guid);
            Fault(Ecs::BoxOf(object->m_entity, Ecs::BOX_ITEM) == (item ? &item.State() : nullptr), "%016llX: the box of the item is the one the object points at", guid);
            Fault(Ecs::BoxOf(object->m_entity, Ecs::BOX_BAG) == (item ? item.Bag() : nullptr), "%016llX: the box of the bag is the one the item points at", guid);
            Fault(!item || item.IsBag() == isBag, "%016llX holds items exactly when it is a bag", guid);
        }
    }

    Fault(Ecs::BoxCount(Ecs::BOX_ITEM) == items, "%u boxes of items in the world for %u items", Ecs::BoxCount(Ecs::BOX_ITEM), items);
    Fault(Ecs::BoxCount(Ecs::BOX_BAG) == bags, "%u boxes of bags in the world for %u bags", Ecs::BoxCount(Ecs::BOX_BAG), bags);

    for (uint64_t guid : s_destroyed) {
        Fault(!Item::Find(WOWGUID{ guid }) && !Item::FindBag(WOWGUID{ guid }), "the item %016llX was destroyed: nobody gets it", guid);
    }
}

// Once the character has left the world nothing of any item is left.
static void CheckNothingLeft() {
    Fault(Ecs::BoxCount(Ecs::BOX_ITEM) == 0, "%u boxes of items are left once the character is out of the world", Ecs::BoxCount(Ecs::BOX_ITEM));
    Fault(Ecs::BoxCount(Ecs::BOX_BAG) == 0, "%u boxes of bags are left once the character is out of the world", Ecs::BoxCount(Ecs::BOX_BAG));
    Fault(s_boxChecks > 0 && !s_destroyed.empty(), "the boxes of the items were looked at");
    Log("measure: %u checks of the boxes of items, %u items destroyed", s_boxChecks, static_cast<uint32_t>(s_destroyed.size()));
}

static void Drain() {
    CheckBoxes();
    TraceLines("ScriptedWorldItems_Lines");
    TraceOutOfRange(ID_ITEM);
    TraceOutOfRange(ID_CONTAINER);
}

// What the client was asked, or what the server says, then what the addon wrote.
static void Step(Script& script, const char* text, std::function<void()> action, uint32_t watch = 300) {
    script.After(50, text, std::move(action));
    script.After(watch, "what the addon wrote", Drain);
}

static void Do(Script& script, const char* text, const char* lua, uint32_t watch = 300) {
    Step(script, text, [lua] { RunLua(lua); }, watch);
}

static void AskAll(Script& script) {
    Do(script, "the addon is asked about everything", "ScriptedWorldItems_Worn('player', 0, 23) ScriptedWorldItems_Bags(0, 11) ScriptedWorldItems_Bags(-2, -1)");
    Do(script, "the addon is asked about names",
        "ScriptedWorldItems_ByName('Scripted Potion', 'Scripted Cloth', 'Scripted Spare Chestpiece', 'Scripted Helm', 'Scripted Token', 'Scripted Key', 'Scripted Sharpening Stone', 'Scripted Bag', 'Scripted Nothing')");
}

static void CheckGone(uint32_t low) {
    Check(!HasObject(GuidItem(low)), "the client gives the item %u to nobody any more", low);
}

static void SendFailure(uint8_t result, uint32_t itemA, uint32_t itemB) {
    Out out;
    out.U8(result).U64(itemA ? GuidItem(itemA) : 0).U64(itemB ? GuidItem(itemB) : 0).U8(0);

    if (result == BAG_CANT_EQUIP_LEVEL_I) {
        out.U32(20);
    }

    out.Send(SMSG_INVENTORY_CHANGE_FAILURE);
}

static void SendPush(uint32_t entry, uint8_t bag, uint32_t slot, uint32_t count, uint32_t total, bool received, bool created) {
    Out out;
    out.U64(g_server.player.guid).U32(received).U32(created).U32(1).U8(bag).U32(slot).U32(entry).U32(0).U32(0).U32(count).U32(total);
    out.Send(SMSG_ITEM_PUSH_RESULT);
}

static void StepsMoves(Script& script) {
    Do(script, "an item is picked up and put down", "PickupContainerItem(0, 6) ScriptedWorldItems_Slot(0, 6) ClearCursor() ScriptedWorldItems_Slot(0, 6)");
    Do(script, "the potions go to an empty place", "PickupContainerItem(0, 6) PickupContainerItem(0, 16)");
    Step(script, "the server moves them", [] { Swap(0, SLOT_PACK + 6, 0, SLOT_PACK + 16); });
    Do(script, "two items change places, from the backpack to a bag", "PickupContainerItem(0, 1) PickupContainerItem(1, 1)");
    Step(script, "the server moves them", [] { Swap(0, SLOT_PACK + 1, At(0, SLOT_BAG_1), 0); });
    Do(script, "a stack goes on another", "PickupContainerItem(0, 8) PickupContainerItem(0, 7)");
    Step(script, "the server joins them", [] {
        SetCount(CLOTH, 17);
        Destroy(CLOTH_SMALL, 0, SLOT_PACK + 8);
    });
    Do(script, "a stack is split", "SplitContainerItem(0, 7, 5) ScriptedWorldItems_Slot(0, 7) PickupContainerItem(0, 8)");
    Step(script, "the server splits it", [] {
        SetCount(CLOTH, 12);
        Give(CLOTH_SPLIT, s_cloth, 5, 0, SLOT_PACK + 8);
    });
    Do(script, "two items the server will not move", "PickupContainerItem(0, 2) PickupContainerItem(2, 1)");
    Step(script, "the server refuses", [] { SendFailure(23, At(0, SLOT_PACK + 2), At(At(0, SLOT_BAG_1 + 1), 0)); });
    Step(script, "new potions are received", [] {
        Give(NEW_POTIONS, s_potion, 3, 0, SLOT_PACK + 6);
        SendPush(s_potion, 255, SLOT_PACK + 6, 3, 8, true, false);
    });
    Do(script, "the addon is asked about the bags", "ScriptedWorldItems_Bags(0, 2) ScriptedWorldItems_ByName('Scripted Potion', 'Scripted Cloth')");
}

static void StepsWear(Script& script) {
    Do(script, "a chestpiece that binds is worn", "UseContainerItem(0, 9)");
    Do(script, "the binding is accepted", "EquipPendingItem(0) StaticPopup_Hide('EQUIP_BIND') StaticPopup_Hide('AUTOEQUIP_BIND')");
    Step(script, "the server puts it on", [] {
        Changes update;
        Tell(update, ItemOf(CHEST).Set(F_ITEM_FLAGS, ITEM_DFLAG_BOUND), F_ITEM_FLAGS);
        update.Send();
        Swap(0, SLOT_CHEST, 0, SLOT_PACK + 9);
    });
    Do(script, "the addon is asked about what is worn", "ScriptedWorldItems_Worn('player', 5, 5) ScriptedWorldItems_Slot(0, 9) ScriptedWorldItems_ByName('Scripted Spare Chestpiece', 'Scripted Chestpiece')");
    Do(script, "the chestpiece is taken off", "PickupInventoryItem(5) ScriptedWorldItems_Worn('player', 5, 5) PickupContainerItem(0, 9)");
    Step(script, "the server takes it off", [] { Swap(0, SLOT_CHEST, 0, SLOT_PACK + 9); });
    Do(script, "the helm is taken off", "PickupInventoryItem(1) PutItemInBag(20)");
    Step(script, "the server puts it in the bag", [] { Swap(0, SLOT_HEAD, At(0, SLOT_BAG_1), 10); });
    Do(script, "the addon is asked about the place without an item", "ScriptedWorldItems_Worn('player', 1, 1) ScriptedWorldItems_Slot(1, 11)");
    Do(script, "the helm is worn by its name", "EquipItemByName('Scripted Helm')");
    Step(script, "the server puts it on", [] { Swap(0, SLOT_HEAD, At(0, SLOT_BAG_1), 10); });
    Do(script, "the spare sword is worn by its name", "EquipItemByName('Scripted Spare Sword', 16)");
    Step(script, "the server puts it on", [] { Swap(0, SLOT_MAIN_HAND, 0, SLOT_PACK + 15); });
    Do(script, "an item on the cursor is put on", "PickupContainerItem(0, 15) ScriptedWorldItems_Worn('player', 16, 16) EquipCursorItem(16)");
    Step(script, "the server puts it on", [] { Swap(0, SLOT_MAIN_HAND, 0, SLOT_PACK + 15); });
}

static void StepsEnchant(Script& script) {
    Step(script, "the sword gets an enchantment that passes", [] {
        uint32_t low = At(0, SLOT_MAIN_HAND);
        Thing& sword = ItemOf(low);
        SetEnchantment(sword, ENCHANT_PASSING, 40, 1800000, 3);
        Changes update;
        TellEnchantment(update, sword, ENCHANT_PASSING);
        update.Send();
        Out time;
        time.U64(sword.guid).U32(ENCHANT_PASSING).U32(1800).U64(g_server.player.guid);
        time.Send(SMSG_ITEM_ENCHANT_TIME_UPDATE);
        Out log;
        log.Packed(g_server.player.guid).Packed(g_server.player.guid).U32(sword.Get(F_ENTRY)).U32(40);
        log.Send(SMSG_ENCHANTMENT_LOG);
    });
    Do(script, "the addon is asked about the sword", "ScriptedWorldItems_Worn('player', 16, 16) ScriptedWorldItems_Slot(0, 1)");
    Step(script, "the enchantments of the sword change", [] {
        Thing& sword = ItemOf(At(0, SLOT_MAIN_HAND));
        SetEnchantment(sword, ENCHANT_LASTING, 0);
        SetEnchantment(sword, ENCHANT_PASSING, 0);
        Changes update;
        TellEnchantment(update, sword, ENCHANT_LASTING);
        TellEnchantment(update, sword, ENCHANT_PASSING);
        update.Send();
    });
    Do(script, "the addon is asked about the sword", "ScriptedWorldItems_Worn('player', 16, 16) ScriptedWorldItems_Slot(0, 1)");
    Do(script, "the chestpiece is opened to put gems in it", "SocketContainerItem(0, 9) ScriptedWorldItems_Sockets()");
    Do(script, "two gems are put in it", "PickupContainerItem(0, 10) ClickSocketButton(1) PickupContainerItem(0, 11) ClickSocketButton(2) ScriptedWorldItems_Sockets() ScriptedWorldItems_Slot(0, 10)");
    Do(script, "the gems are accepted", "AcceptSockets()");
    Step(script, "the server puts them in", [] {
        Thing& chest = ItemOf(CHEST);
        SetEnchantment(chest, ENCHANT_GEM_1, s_redEnchant);
        SetEnchantment(chest, ENCHANT_GEM_2, s_blueEnchant);
        Out out;
        out.U64(chest.guid).U32(s_redEnchant).U32(s_blueEnchant).U32(0).U32(0);
        out.Send(SMSG_SOCKET_GEMS);
        Changes update;
        TellEnchantment(update, chest, ENCHANT_GEM_1);
        TellEnchantment(update, chest, ENCHANT_GEM_2);
        update.Send();
        SetCount(RED_GEMS, 1);
        Destroy(BLUE_GEM, 0, SLOT_PACK + 11);
    });
    Do(script, "the addon is asked about the chestpiece", "ScriptedWorldItems_Sockets() ScriptedWorldItems_Slot(0, 9) ScriptedWorldItems_Slot(0, 10) ScriptedWorldItems_Slot(0, 11)");
    Do(script, "the window of the gems is closed with a gem in it", "PickupContainerItem(0, 10) ClickSocketButton(3) ScriptedWorldItems_Slot(0, 10) CloseSocketInfo() ScriptedWorldItems_Slot(0, 10)");
}

static void StepsWearOut(Script& script) {
    Step(script, "the belt wears out, then breaks", [] {
        Changes update;
        Tell(update, ItemOf(At(0, 5)).Set(F_ITEM_DURABILITY, 12), F_ITEM_DURABILITY);
        Tell(update, ItemOf(At(0, 5)).Set(F_ITEM_DURABILITY, 0), F_ITEM_DURABILITY);
        update.Send();
    });
    Do(script, "the addon is asked about it", "ScriptedWorldItems_Worn('player', 6, 8) ScriptedWorldItems_Actions(1, 1)");
}

static void SendGo(uint64_t item, uint32_t spell) {
    uint64_t self = g_server.player.guid;
    Out start;
    start.Packed(item).Packed(self).U8(0).U32(spell).U32(PendingSpellCastData::CAST_NONE).U32(0);
    start.U32(static_cast<uint32_t>(SPELL_TARGET_TYPE::TARGET_FLAG_NONE));
    start.Send(SMSG_SPELL_START);
    Out go;
    go.Packed(item).Packed(self).U8(0).U32(spell).U32(PendingSpellCastData::CAST_NONE).U32(ClockNow());
    go.U8(1).U64(self).U8(0);
    go.U32(static_cast<uint32_t>(SPELL_TARGET_TYPE::TARGET_FLAG_NONE));
    go.Send(SMSG_SPELL_GO);
}

static void StepsUse(Script& script) {
    Do(script, "the potions go on the action bar", "PickupContainerItem(0, 16) PlaceAction(1) ClearCursor() PickupInventoryItem(13) PlaceAction(2) ClearCursor() ScriptedWorldItems_Actions(1, 2)");
    Do(script, "a potion is drunk", "UseContainerItem(0, 16)");
    Step(script, "the server has it drunk", [] {
        SendGo(GuidItem(POTIONS), SPELL_POTION);
        SetCount(POTIONS, 4);
        Out out;
        out.U64(GuidItem(POTIONS)).U32(SPELL_POTION);
        out.Send(SMSG_ITEM_COOLDOWN);
    });
    Do(script, "the addon is asked about the potions", "ScriptedWorldItems_Slot(0, 16) ScriptedWorldItems_Slot(0, 6) ScriptedWorldItems_ByName('Scripted Potion') ScriptedWorldItems_Actions(1, 2)");
    Do(script, "a potion is drunk from the action bar too early", "UseAction(1)");
    Do(script, "the stone waits for a blade", "UseContainerItem(0, 14) ScriptedWorldItems_ByName('Scripted Sharpening Stone')");
    Do(script, "the stone is used on a weapon it does not suit", "PickupInventoryItem(16)");
    Step(script, "the server says the use failed", [] {
        Out out;
        out.U8(0).U32(SPELL_SHARPEN).U8(static_cast<uint8_t>(SpellCastResult::SPELL_FAILED_ITEM_GONE));
        out.Send(SMSG_CAST_FAILED);
    });
    Do(script, "the stone waits for a blade again", "UseContainerItem(0, 14)");
    Step(script, "the stone goes while it waits", [] {
        Destroy(STONE, 0, SLOT_PACK + 14);
    });
    script.After(0, "it is gone", [] { CheckGone(STONE); });
    Do(script, "the sword is touched", "PickupInventoryItem(16) ClearCursor()");
}

static void SendPage(uint32_t page, const char* text, uint32_t next) {
    Out out;
    out.U32(page).Str(text).U32(next);
    out.Send(SMSG_QUERY_PAGE_TEXT_RESPONSE);
}

static void StepsRead(Script& script) {
    Do(script, "the book is opened", "UseContainerItem(0, 12)");
    Step(script, "the server lets it be read", [] {
        Out out;
        out.U64(GuidItem(BOOK));
        out.Send(SMSG_READ_ITEM_RESULT_OK);
    });
    Step(script, "the pages come", [] {
        SendPage(PAGE_ONE, "The first page.", PAGE_TWO);
        SendPage(PAGE_TWO, "The second page.", 0);
    });
    Do(script, "the addon is asked about the text", "ScriptedWorldItems_Text() ItemTextNextPage() ScriptedWorldItems_Text() ScriptedWorldItems_Slot(0, 12)");
    Step(script, "the book is destroyed while it is open", [] { Destroy(BOOK, 0, SLOT_PACK + 12, Order::PlaceFirst); });
    Do(script, "the addon is asked about the text", "ScriptedWorldItems_Text()");
    Do(script, "the letter is opened", "UseContainerItem(1, 6)");
    Step(script, "the text of the letter comes", [] {
        Out out;
        out.U8(0).U64(GuidItem(LETTER)).Str("Dear reader.");
        out.Send(SMSG_QUERY_ITEM_TEXT_RESPONSE);
    });
    Do(script, "the addon is asked about the text", "ScriptedWorldItems_Text() CloseItemText()");
}

static void StepsLoot(Script& script) {
    Do(script, "the box is opened", "UseContainerItem(0, 13)");
    Step(script, "the server shows what is in it", [] {
        Out out;
        out.U64(GuidItem(BOX)).U8(1).U32(250).U8(2);
        out.U8(0).U32(s_cloth).U32(3).U32(g_server.items[s_cloth].displayId).U32(0).U32(0).U8(0);
        out.U8(1).U32(s_redGem).U32(1).U32(g_server.items[s_redGem].displayId).U32(0).U32(0).U8(0);
        out.Send(SMSG_LOOT_RESPONSE);
    });
    Do(script, "the addon is asked about the box, which is locked", "ScriptedWorldItems_Slot(0, 13) PickupContainerItem(0, 13) ScriptedWorldItems_Slot(0, 13)");
    Do(script, "the cloth is taken", "LootSlot(2)");
    Step(script, "the box is destroyed while it is open", [] { Destroy(BOX, 0, SLOT_PACK + 13); });
}

static void SendVendorList() {
    Out out;
    out.U64(s_trader.guid).U8(2);
    out.U32(1).U32(s_potion).U32(g_server.items[s_potion].displayId).U32(0xFFFFFFFF).U32(100).U32(0).U32(5).U32(0);
    out.U32(2).U32(s_chest).U32(g_server.items[s_chest].displayId).U32(3).U32(50000).U32(100).U32(1).U32(0);
    out.Send(SMSG_VENDOR_INVENTORY);
}

static void Sell(uint32_t bag, uint16_t slot, uint32_t price) {
    uint32_t low = At(bag, slot);
    Changes update;
    Put(0, bag, slot, &update);
    Put(low, 0, SLOT_SOLD, &update);
    Tell(update, g_server.player.Set(F_PLAYER_BUYBACK_PRICE, price).Set(F_PLAYER_BUYBACK_TIMESTAMP, 100000), F_PLAYER_BUYBACK_PRICE);
    Tell(update, g_server.player, F_PLAYER_BUYBACK_TIMESTAMP);
    Tell(update, g_server.player.Set(F_PLAYER_COINAGE, g_server.player.Get(F_PLAYER_COINAGE) + price), F_PLAYER_COINAGE);
    update.Send();
}

static void StepsMerchant(Script& script) {
    Step(script, "the merchant shows what there is to buy", SendVendorList);
    Do(script, "the addon is asked about the merchant", "ScriptedWorldItems_Merchant() ScriptedWorldItems_Slot(0, 7)");
    Do(script, "the split cloth is sold", "UseContainerItem(0, 8)");
    Step(script, "the server buys it", [] { Sell(0, SLOT_PACK + 8, 250); });
    Do(script, "the addon is asked about the merchant", "ScriptedWorldItems_Merchant() ScriptedWorldItems_Slot(0, 8)");
    Do(script, "the cloth is bought back", "BuybackItem(1)");
    Step(script, "the server gives it back", [] {
        Changes update;
        Put(0, 0, SLOT_SOLD, &update);
        Put(CLOTH_SPLIT, 0, SLOT_PACK + 8, &update);
        Tell(update, g_server.player.Set(F_PLAYER_BUYBACK_PRICE, 0), F_PLAYER_BUYBACK_PRICE);
        update.Send();
    });
    Do(script, "an item the merchant will not buy is dropped on it", "PickupContainerItem(0, 2) PickupMerchantItem(0)");
    Step(script, "the merchant refuses", [] {
        Out out;
        out.U64(s_trader.guid).U64(GuidItem(At(0, SLOT_PACK + 2))).U8(2);
        out.Send(SMSG_SELL_ITEM);
        SendFailure(1, At(0, SLOT_PACK + 2), 0);
    });
    Do(script, "a chestpiece is bought", "BuyMerchantItem(2, 1)");
    Step(script, "the server gives it", [] {
        Out out;
        out.U64(s_trader.guid).U32(2).U32(2).U32(1);
        out.Send(SMSG_BUY_SUCCEEDED);
        g_server.items[s_chest].flags |= ITEM_FLAG_ITEM_PURCHASE_RECORD;
        Give(BOUGHT, s_chest, 1, 0, SLOT_PACK + 11);
        SendPush(s_chest, 255, SLOT_PACK + 11, 1, 2, false, false);
    });
    Do(script, "the addon asks what it cost", "ScriptedWorldItems_Slot(0, 11)");
    Step(script, "the server says what it cost", [] {
        Out out;
        out.U64(GuidItem(BOUGHT)).U32(50000).U32(120).U32(7).U32(s_token).U32(15);

        for (uint32_t i = 0; i < 4; i++) {
            out.U32(0).U32(0);
        }

        out.U32(0).U32(100);
        out.Send(SMSG_ITEM_REFUND_INFO_RESPONSE);
    });
    Do(script, "the chestpiece is given back", "ScriptedWorldItems_Slot(0, 11) ContainerRefundItemPurchase(0, 11)");
    Step(script, "the server takes it back", [] {
        Out out;
        out.U64(GuidItem(BOUGHT)).U32(0).U32(50000).U32(120).U32(7);

        for (uint32_t i = 0; i < 5; i++) {
            out.U32(i ? 0 : s_token).U32(i ? 0 : 15);
        }

        out.Send(SMSG_ITEM_PURCHASE_REFUND_RESULT);
        Destroy(BOUGHT, 0, SLOT_PACK + 11);
    });
    Do(script, "the belt is repaired, then all of it", "ShowRepairCursor() PickupInventoryItem(6) HideRepairCursor() RepairAllItems()");
    Step(script, "the server repairs", [] {
        Changes update;

        for (uint16_t slot : { 0, 5, 7 }) {
            Tell(update, ItemOf(At(0, slot)).Set(F_ITEM_DURABILITY, 100), F_ITEM_DURABILITY);
        }

        update.Send();
    });
    Do(script, "the addon is asked about the merchant, which is then closed", "ScriptedWorldItems_Merchant() ScriptedWorldItems_Worn('player', 6, 8) CloseMerchant()");
}

static void StepsDestroy(Script& script) {
    Do(script, "an item is thrown away", "PickupContainerItem(0, 3) DeleteCursorItem()");
    Step(script, "the server destroys it", [] {
        uint32_t low = At(0, SLOT_PACK + 3);
        Destroy(low, 0, SLOT_PACK + 3);
    });
    Do(script, "an item is on the cursor", "PickupContainerItem(0, 4) ScriptedWorldItems_Bags(4, 4)");
    Step(script, "the server destroys it there", [] { Destroy(At(0, SLOT_PACK + 4), 0, SLOT_PACK + 4, Order::PlaceFirst); });
    Do(script, "the addon is asked about the empty places", "ScriptedWorldItems_Bags(0, 0)");
}

static void StepsBank(Script& script) {
    Step(script, "the bank is opened", [] {
        Out out;
        out.U64(s_trader.guid);
        out.Send(SMSG_SHOW_BANK);
    });
    Do(script, "the addon is asked about the bank", "ScriptedWorldItems_Bags(-1, -1) ScriptedWorldItems_Bags(5, 6) ScriptedWorldItems_Worn('player', 40, 41) ScriptedWorldItems_Worn('player', 68, 69)");
    Do(script, "the cloth goes to the bank", "UseContainerItem(0, 7)");
    Step(script, "the server moves it", [] { Swap(0, SLOT_PACK + 7, 0, SLOT_BANK + 1); });
    Do(script, "the gem of the bank comes out", "UseContainerItem(5, 1)");
    Step(script, "the server moves it", [] { Swap(BANK_BAG, 0, 0, SLOT_PACK + 3); });
    Do(script, "an item of the bank changes places with one of the backpack", "PickupContainerItem(-1, 1) PickupContainerItem(0, 8)");
    Step(script, "the server moves them", [] { Swap(0, SLOT_BANK, 0, SLOT_PACK + 8); });
    Do(script, "a place for a bag is bought", "PurchaseSlot()");
    Do(script, "the addon is asked about the bank, which is then closed", "ScriptedWorldItems_Bags(-1, -1) ScriptedWorldItems_Bags(5, 5) CloseBankFrame() ScriptedWorldItems_Bags(-1, -1)");
}

static void StepsBags(Script& script) {
    Do(script, "the windows of the bags are open", "OpenAllBags(true)");
    Do(script, "a full bag is taken off", "PickupBagFromSlot(ContainerIDToInventoryID(2)) PickupContainerItem(0, 4)");
    Step(script, "the server refuses", [] { SendFailure(31, At(0, SLOT_BAG_1 + 1), 0); });
    Step(script, "the fourth bag is emptied", [] {
        uint32_t bag = At(0, SLOT_BAG_4);

        for (uint16_t slot = 0; slot < 3; slot++) {
            Swap(bag, slot, At(0, SLOT_BAG_1), static_cast<uint16_t>(12 + slot));
        }
    });
    Do(script, "it is taken off", "PickupBagFromSlot(ContainerIDToInventoryID(4)) PickupContainerItem(0, 4)");
    Step(script, "the server takes it off", [] { Swap(0, SLOT_BAG_4, 0, SLOT_PACK + 4); });
    Do(script, "the addon is asked about the bags", "ScriptedWorldItems_Bags(0, 0) ScriptedWorldItems_Bags(4, 4)");
    Do(script, "it is put on again", "UseContainerItem(0, 4)");
    Step(script, "the server puts it on", [] { Swap(0, SLOT_BAG_4, 0, SLOT_PACK + 4); });
    Do(script, "the addon is asked about the bags", "ScriptedWorldItems_Bags(4, 4)");
    Do(script, "the empty bag is thrown away", "PickupBagFromSlot(ContainerIDToInventoryID(4)) DeleteCursorItem()");
    Step(script, "the server destroys it", [] {
        Destroy(At(0, SLOT_BAG_4), 0, SLOT_BAG_4);
    });
    Do(script, "the addon is asked about the bags", "ScriptedWorldItems_Bags(4, 4)");
    Step(script, "the third bag is destroyed with what it holds: the bag first", [] {
        uint32_t bag = At(0, SLOT_BAG_3);
        uint32_t held[3] = { At(bag, 0), At(bag, 1), At(bag, 2) };
        Destroy(bag, 0, SLOT_BAG_3);

        for (uint32_t low : held) {
            SendDestroy(GuidItem(low), false);
            Forget(low);
        }
    });
    Do(script, "the addon is asked about the bags", "ScriptedWorldItems_Bags(3, 3)");
    Step(script, "a new bag with an item in it", [] {
        ServerTellItem(s_bag);
        Make(NEW_BAG, s_bag);
        Make(BACK_ITEM, s_cloth, 9);
        Put(NEW_BAG, 0, SLOT_BAG_3, nullptr);
        Put(BACK_ITEM, NEW_BAG, 2, nullptr);
        Changes update;
        update.Create(ItemOf(NEW_BAG), true).Create(ItemOf(BACK_ITEM), true);
        Tell(update, g_server.player, SlotField(g_server.player, SLOT_BAG_3), 2);
        update.Send();
    });
    Do(script, "the addon is asked about the bags", "OpenAllBags(true) ScriptedWorldItems_Bags(3, 3)");
}

static void StepsTrade(Script& script) {
    Do(script, "a trade with the other player is asked for", "TargetUnit('Itemfriend') InitiateTrade('target')");
    Step(script, "the server opens it", [] {
        Out out;
        out.U32(2).U32(1);
        out.Send(SMSG_TRADE_STATUS);
    });
    Do(script, "the gem is put in it", "PickupContainerItem(0, 10) ClickTradeButton(1) PickupContainerItem(0, 9) ClickTradeButton(7) ScriptedWorldItems_Slot(0, 10)");
    Step(script, "the server shows both sides", [] {
        for (uint8_t side = 0; side < 2; side++) {
            Out out;
            uint32_t entry = side ? s_sword : s_redGem;
            out.U8(side).U32(1).U32(3).U32(3).U32(side ? 5000 : 0).U32(0);
            out.U8(0).U32(entry).U32(g_server.items[entry].displayId).U32(1).U32(0).U64(0).U32(side ? s_enchant : 0).U32(0).U32(0).U32(0);
            out.U64(side ? s_friend.guid : 0).U32(0).U32(0).U32(0).U32(0).U32(side ? 100 : 0).U32(side ? 60 : 0);
            out.Send(SMSG_TRADE_STATUS_EXTENDED);
        }
    });
    Do(script, "the addon is asked about the trade", "ScriptedWorldItems_Trade()");
    Do(script, "the gem is taken out again", "ClickTradeButton(1) ClearCursor()");
    Do(script, "the trade is given up", "CloseTrade()");
    Step(script, "the server ends it", [] {
        Out out;
        out.U32(3);
        out.Send(SMSG_TRADE_STATUS);
    });
    Do(script, "the addon is asked about the gem", "ScriptedWorldItems_Slot(0, 10) ScriptedWorldItems_Slot(0, 9)");
}

static void StepsMail(Script& script) {
    Step(script, "the mailbox is opened", [] {
        Out out;
        out.U64(s_trader.guid);
        out.Send(SMSG_SHOW_MAILBOX);
    });
    Step(script, "the server says there is no letter", [] {
        Out out;
        out.U32(0).U8(0);
        out.Send(SMSG_MAIL_LIST_RESULT);
    });
    Do(script, "cloth is put in a letter", "MailFrameTab2:Click() GetNumStationeries() SelectStationery(1) PickupContainerItem(0, 8) ClickSendMailItemButton(1) ScriptedWorldItems_Mail() ScriptedWorldItems_Slot(0, 8)");
    Do(script, "the letter is sent", "SendMail('Itemfriend', 'Cloth', 'For you.')");
    Do(script, "the mailbox is closed", "CloseMail() ScriptedWorldItems_Slot(0, 8)");
    Step(script, "the auction house is opened", [] {
        Out out;
        out.U64(s_trader.guid).U32(1).U8(1);
        out.Send(MSG_AUCTION_HELLO);
    });
    Do(script, "an item is put up", "PickupContainerItem(0, 9) ClickAuctionSellItemButton() ScriptedWorldItems_Auction() ScriptedWorldItems_Slot(0, 9)");
    Do(script, "it is bound: cloth takes its place", "ClearCursor() PickupContainerItem(0, 8) ClickAuctionSellItemButton() ClearCursor() ScriptedWorldItems_Auction() StartAuction(100, 200, 1, 2, 1)");
    Do(script, "the auction house is closed", "CloseAuctionHouse() ScriptedWorldItems_Slot(0, 8) ScriptedWorldItems_Slot(0, 9)");
}

static void StepsSets(Script& script) {
    Step(script, "the server says there is no set", [] {
        Out out;
        out.U32(0);
        out.Send(SMSG_LOAD_EQUIPMENT_SET);
    });
    Do(script, "what is worn is kept as a set", "SetCVar('equipmentManager', 1) EquipmentManagerClearIgnoredSlotsForSave() SaveEquipmentSet('Scripted Set', 1)");
    Step(script, "the server keeps it", [] {
        Out out;
        out.U32(0).Packed(0x77);
        out.Send(SMSG_EQUIPMENT_SET_ID);
    });
    Do(script, "the addon is asked about the sets", "ScriptedWorldItems_Sets() ScriptedWorldItems_Worn('player', 1, 1)");
    Do(script, "the sword is changed", "EquipItemByName('Scripted Spare Sword', 16)");
    Step(script, "the server puts it on", [] { Swap(0, SLOT_MAIN_HAND, 0, SLOT_PACK + 15); });
    Do(script, "the set is worn", "ScriptedWorldItems_Sets() UseEquipmentSet('Scripted Set')");
    Step(script, "the server puts it on", [] {
        Swap(0, SLOT_MAIN_HAND, 0, SLOT_PACK + 15);
        Out out;
        out.U8(0);
        out.Send(SMSG_USE_EQUIPMENT_SET_RESULT);
    });
}

static void StepsOther(Script& script) {
    Do(script, "the other player is looked at", "TargetUnit('Itemfriend') NotifyInspect('target')");
    Step(script, "the server shows what it wears", [] {
        Out out;
        out.Packed(s_friend.guid).U32(0).U8(0).U8(0);
        out.U32((1 << SLOT_HEAD) | (1 << SLOT_MAIN_HAND));
        out.U32(s_friend.Get(F_PLAYER_VISIBLE_ITEM_1)).U16(1 << ENCHANT_GEM_1).U16(static_cast<uint16_t>(s_redEnchant)).U16(0).Packed(0).U32(0);
        out.U32(s_sword).U16(1 << ENCHANT_LASTING).U16(static_cast<uint16_t>(s_enchant)).U16(0).Packed(s_friend.guid).U32(0);
        out.Send(SMSG_INSPECT_TALENT);
    });
    Do(script, "the addon is asked about what the other player wears", "ScriptedWorldItems_Worn('target', 1, 19)");
    Step(script, "the other player changes what it wears", [] {
        Changes update;
        Tell(update, s_friend.Set(F_PLAYER_VISIBLE_ITEM_1, 0), F_PLAYER_VISIBLE_ITEM_1);
        Tell(update, s_friend.Set(F_PLAYER_VISIBLE_ITEM_1 + 2 * SLOT_CHEST, s_chest), F_PLAYER_VISIBLE_ITEM_1 + 2 * SLOT_CHEST);
        update.Send();
    });
    Do(script, "the addon is asked about what the other player wears", "ScriptedWorldItems_Worn('target', 1, 19) ClearInspectPlayer()");
}

static void StepsSpecial(Script& script) {
    Step(script, "the ice melts sooner", [] {
        Out out;
        out.U64(GuidItem(TIMED)).U32(1800);
        out.Send(SMSG_ITEM_TIME_UPDATE);
    });
    Do(script, "the addon is asked about the ice", "ScriptedWorldItems_Slot(1, 7)");
    // The record of an item changes under it, to one the client does not have and does not get at once.
    Step(script, "the ice and the charter become something the client does not know", [] {
        g_server.itemsKeptBack.insert(ENTRY_KEPT_BACK);
        Changes update;
        Tell(update, ItemOf(TIMED).Set(F_ENTRY, ENTRY_KEPT_BACK), F_ENTRY);
        Tell(update, ItemOf(CHARTER).Set(F_ENTRY, ENTRY_KEPT_BACK), F_ENTRY);
        update.Send();
    });
    Do(script, "the addon is asked about them", "ScriptedWorldItems_Slot(1, 7) ScriptedWorldItems_Slot(1, 8)");
    Step(script, "the ice is destroyed while its record is awaited", [] { Destroy(TIMED, At(0, SLOT_BAG_1), 6); });
    Step(script, "the record comes", [] {
        ItemTemplate& item = g_server.items[ENTRY_KEPT_BACK];
        item = g_server.items[s_charter];
        item.name = "Scripted Surprise";
        g_server.itemsKeptBack.clear();
        ServerTellItem(ENTRY_KEPT_BACK);
    });
    Do(script, "the addon is asked about them", "ScriptedWorldItems_Slot(1, 7) ScriptedWorldItems_Slot(1, 8)");
    // A server does not do this with what a character carries; the client keeps such an item aside, as any object.
    Do(script, "an item that will go is picked up", "PickupContainerItem(3, 3)");
    Step(script, "a bag, what it holds and an item go out of range", [] {
        Update().OutOfRange({ GuidItem(NEW_BAG), GuidItem(BACK_ITEM), GuidItem(CLOTH_SPLIT) }).Send();
    });
    Do(script, "the addon is asked about them", "ScriptedWorldItems_Bags(3, 3) ScriptedWorldItems_Slot(0, 8)");
    Step(script, "they return", [] {
        ItemOf(BACK_ITEM).Set(F_ITEM_STACK_COUNT, 11);
        Update().Create(ItemOf(NEW_BAG)).Create(ItemOf(BACK_ITEM)).Create(ItemOf(CLOTH_SPLIT)).Send();
    });
    Do(script, "the addon is asked about them", "ScriptedWorldItems_Bags(3, 3) ScriptedWorldItems_Slot(0, 8) ScriptedWorldItems_ByName('Scripted Cloth')");
    Step(script, "the item goes out of range and is destroyed there", [] {
        Update().OutOfRange({ GuidItem(BACK_ITEM) }).Send();
        Destroy(BACK_ITEM, NEW_BAG, 2);
    });
    script.After(0, "it is gone", [] { CheckGone(BACK_ITEM); });
}

static void CheckEntities(const char* when) {
    Check(Entities() == ObjectsInManager() + ObjectsOutOfRange(), "%s: an entity for each object", when);
}

static void SendPeople() {
    ServerTellItem(s_friend.Get(F_PLAYER_VISIBLE_ITEM_1));
    ServerTellItem(s_sword);
    ServerTellItem(s_chest);
    Update().Create(s_trader).Create(s_friend).Send();
}

static void MakePeople() {
    float ahead = PLACE[3];
    s_trader = MakeUnit(930001, 1, "Scripted Trader", PLACE[0] + 3.0f * cosf(ahead), PLACE[1] + 3.0f * sinf(ahead), PLACE[2], ahead + 3.14159f);
    s_trader.Set(F_UNIT_NPC_FLAGS, UNIT_NPC_FLAG_VENDOR | UNIT_NPC_FLAG_REPAIR | UNIT_NPC_FLAG_BANKER | UNIT_NPC_FLAG_AUCTIONEER | UNIT_NPC_FLAG_MAILBOX);
    s_friend = MakePlayer(6300, "Itemfriend", PLACE[0] - 2.0f * sinf(ahead), PLACE[1] + 2.0f * cosf(ahead), PLACE[2], ahead);
    s_friend.Set(F_PLAYER_VISIBLE_ITEM_1, g_server.player.Get(F_PLAYER_VISIBLE_ITEM_1));
    s_friend.Set(F_PLAYER_VISIBLE_ITEM_1 + 2 * SLOT_MAIN_HAND, s_sword).Set(F_PLAYER_VISIBLE_ITEM_1 + 2 * SLOT_MAIN_HAND + 1, s_enchant);
}

static bool AddonLoaded() {
    std::string loaded;
    return LuaGlobal("ScriptedWorldItems_Loaded", loaded) && loaded == "loaded";
}

// How long the client takes to load a world or the interface is not the same in two runs: what the addon saw until now
// is not compared.
static void Listen(const char* when) {
    RunLua("SetCVar('autoLootDefault', 0) CloseAllWindows()");
    RunLua("ScriptedWorldItems_Lines = {}");
    CheckEntities(when);
}

static void SceneItems(Script& script) {
    BuildPlayer(0, 1519, PLACE[0], PLACE[1], PLACE[2], PLACE[3]);
    MakeRecords();
    MakeInventory();
    MakePeople();
    StepsEnterWorld(script);
    script.After(1000, "a trader and another player are there", [] {
        Check(AddonLoaded(), "the addon ScriptedWorldItems is loaded (run.sh --addon <tools/scripted-world/addon/ScriptedWorldItems>)");
        SendPeople();
    });
    script.After(3000, "the scene listens", [] { Listen("in the world"); });
    AskAll(script);
    StepsMoves(script);
    StepsWear(script);
    StepsEnchant(script);
    StepsWearOut(script);
    StepsUse(script);
    StepsRead(script);
    StepsLoot(script);
    StepsMerchant(script);
    StepsDestroy(script);
    StepsBank(script);
    StepsBags(script);
    StepsTrade(script);
    StepsMail(script);
    StepsSets(script);
    StepsOther(script);
    StepsSpecial(script);
    AskAll(script);

    // ---- The interface is loaded again, with an item on the cursor.
    script.After(50, "the interface is loaded again", [] {
        RunLua("PickupContainerItem(0, 8)");
        RunLua("ScriptedWorldItems_Loaded = nil");
        RunLua("ReloadUI()");
    });
    script.When("the interface is loaded again", AddonLoaded, 60000);
    script.After(3000, "the scene listens", [] { Listen("after the interface was loaded again"); });
    AskAll(script);

    // ---- The character leaves and comes back.
    script.After(50, "an item is on the cursor when the character leaves", [] {
        RunLua("PickupContainerItem(0, 8)");
        // How long the world takes to load a second time is not the same in two runs, and the client writes its clock
        // in these two.
        LinkTraceWithoutBytes(CMSG_TIME_SYNC_RESPONSE);
        LinkTraceWithoutBytes(MSG_MOVE_FALL_LAND);
    });
    StepsLogout(script);
    script.After(500, "the character comes back", [] {
        CheckNothingLeft();
        RunLua("SelectCharacter(1) EnterWorld()");
    });
    script.When("the character is in the world", [] { return InWorld() && HasObject(g_server.player.guid); }, 300000, SendPeople);
    script.After(4000, "the scene listens", [] { Listen("in the world again"); });
    AskAll(script);
    StepsLogout(script);
    StepsQuit(script);
}

static SceneEntry s_items("items", "items and bags: made, moved, worn, enchanted, used, sold, traded, destroyed, with what an addon reads of them", SceneItems);
