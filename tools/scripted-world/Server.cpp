#include "tools/scripted-world/ScriptedWorld.h"

#include <algorithm>
#include <cmath>
#include <set>
#include "engine/base/CDataStore.h"
#include "engine/math/c4quaternion.h"
#include "engine/storm/storm.h"
#include "game/data/cache/CreatureStats.h"
#include "game/data/cache/GameObjectStats.h"
#include "game/data/cache/ItemStats.h"
#include "game/data/dbc/DBClient.h"
#include "game/network/Types.h"
#include "game/network/client-services/Types.h"
#include "game/network/connection/RealmConnection.h"
#include "game/world/time/WowTime.h"
#include "tools/scripted-world/Fields.h"
#include "tools/scripted-world/OpcodeNames.h"

// What the server holds and what it answers. Every name is made up; the looks (models of creatures, of objects, of
// items) are taken from the DBC files of the game data, so that the client has something to load and draw.

Server g_server;

const char* OpcodeName(uint32_t opcode) {
    for (const OpcodeNameEntry& entry : s_opcodeNames) {
        if (entry.value == opcode) {
            return entry.name;
        }
    }

    return "?";
}

uint64_t GuidPlayer(uint32_t low) {
    return low;
}

uint64_t GuidItem(uint32_t low) {
    return 0x4000000000000000ull | low;
}

uint64_t GuidUnit(uint32_t entry, uint32_t low) {
    // The high part as servers write it: the client only looks at the bits of WOWGUID_TYPE_MASK.
    return 0xF130000000000000ull | (static_cast<uint64_t>(entry) << WOWGUID_ENTRY_SHIFT) | low;
}

uint64_t GuidGameObject(uint32_t entry, uint32_t low) {
    return 0xF110000000000000ull | (static_cast<uint64_t>(entry) << WOWGUID_ENTRY_SHIFT) | low;
}

uint64_t GuidTransport(uint32_t low) {
    return WOWGUID_TYPE_MO_TRANSPORT | low;
}

// ---- The looks, from the DBC files

uint32_t ItemEntryFor(uint32_t inventoryType, uint32_t nth, const char* name) {
    uint32_t seen = 0;

    for (int32_t i = 0; i < g_itemDB.GetNumRecords(); i++) {
        ItemRec* rec = g_itemDB.GetRecordByIndex(i);

        if (static_cast<uint32_t>(rec->m_inventoryType) != inventoryType || rec->m_displayInfoID <= 0 || seen++ != nth) {
            continue;
        }

        ItemTemplate& item = g_server.items[rec->m_id];
        item.name = name;
        item.itemClass = static_cast<uint32_t>(rec->m_classID);
        item.subClass = rec->m_subclassID;
        item.displayId = rec->m_displayInfoID;
        item.inventoryType = inventoryType;
        item.sheathe = rec->m_sheatheType;
        item.material = rec->m_material;
        item.containerSlots = inventoryType == 18 ? 16 : 0;
        return rec->m_id;
    }

    return 0;
}

uint32_t CreatureDisplay(uint32_t nth) {
    int32_t count = g_creatureDisplayInfoDB.GetNumRecords();
    uint32_t seen = 0;

    for (int32_t i = 0; i < count; i++) {
        CreatureDisplayInfoRec* rec = g_creatureDisplayInfoDB.GetRecordByIndex(i);

        // The displays of player races take their looks from the fields of a player, which a creature has not.
        if (rec->m_modelID > 0 && !rec->m_extendedDisplayInfoID && seen++ == nth) {
            return rec->m_ID;
        }
    }

    return 0;
}

static bool ContainsNoCase(const char* text, const char* part) {
    size_t length = strlen(part);

    for (; *text; text++) {
        if (!_strnicmp(text, part, length)) {
            return true;
        }
    }

    return false;
}

uint32_t GameObjectDisplay(const char* text, uint32_t nth) {
    uint32_t seen = 0;

    for (int32_t i = 0; i < g_gameObjectDisplayInfoDB.GetNumRecords(); i++) {
        GameObjectDisplayInfoRec* rec = g_gameObjectDisplayInfoDB.GetRecordByIndex(i);

        if (rec->m_modelName && ContainsNoCase(rec->m_modelName, text) && seen++ == nth) {
            return rec->m_ID;
        }
    }

    return 0;
}

// ---- The objects

static void UnitDefaults(Thing& unit, uint32_t displayId, uint32_t health, uint32_t level, uint32_t faction) {
    unit.SetFloat(F_SCALE, 1.0f);
    unit.Set(F_UNIT_HEALTH, health).Set(F_UNIT_MAXHEALTH, health);
    unit.Set(F_UNIT_LEVEL, level).Set(F_UNIT_FACTIONTEMPLATE, faction);
    unit.Set(F_UNIT_BASEATTACKTIME, 2000).Set(F_UNIT_BASEATTACKTIME + 1, 2000);
    unit.SetFloat(F_UNIT_BOUNDINGRADIUS, 0.389f).SetFloat(F_UNIT_COMBATREACH, 1.5f);
    unit.Set(F_UNIT_DISPLAYID, displayId).Set(F_UNIT_NATIVEDISPLAYID, displayId);
    unit.SetFloat(F_UNIT_MOD_CAST_SPEED, 1.0f).SetFloat(F_UNIT_HOVERHEIGHT, 1.0f);
}

Thing MakeUnit(uint32_t entry, uint32_t low, const char* name, float x, float y, float z, float facing) {
    Thing unit;
    unit.guid = GuidUnit(entry, low);
    unit.typeId = ID_UNIT;
    unit.name = name;
    unit.place.x = x;
    unit.place.y = y;
    unit.place.z = z;
    unit.place.facing = facing;
    unit.SetGuid(F_GUID, unit.guid).Set(F_TYPE, HEIR_TYPE_UNIT).Set(F_ENTRY, entry);

    CreatureTemplate& creature = g_server.creatures[entry];

    if (creature.name.empty()) {
        creature.name = name;
        creature.displayId = CreatureDisplay(entry % 400);
    }

    UnitDefaults(unit, creature.displayId, 12000, 80, 35);
    unit.SetBytes(F_UNIT_BYTES_0, 0, 1, 0, 0);
    return unit;
}

static void PlayerLooks(Thing& player, uint8_t race, uint8_t classId, uint8_t sex, uint32_t looks) {
    ChrRacesRec* raceRec = g_chrRacesDB.GetRecord(race);
    uint32_t displayId = raceRec ? (sex ? raceRec->m_FemaleDisplayId : raceRec->m_MaleDisplayId) : 49;
    UnitDefaults(player, displayId, 20000, 80, raceRec ? raceRec->m_factionID : 1);
    // Race, class, sex, kind of power (1: rage).
    player.SetBytes(F_UNIT_BYTES_0, race, classId, sex, 1);
    player.Set(F_UNIT_MAXPOWER2, 1000);
    // UNIT_FLAG_PLAYER_CONTROLLED.
    player.Set(F_UNIT_FLAGS, 0x8);
    // Skin, face, hair style, hair colour; then facial hair.
    player.SetBytes(F_PLAYER_BYTES, looks % 5, (looks / 5) % 5, (looks / 25) % 5, (looks / 125) % 5);
    player.SetBytes(F_PLAYER_BYTES_2, looks % 4, 0, 0, 2);
    player.SetBytes(F_PLAYER_BYTES_3, sex, 0, 0, 0);
}

/// "-helm 0": the character of the scenes has nothing on its head. "-hair <style>": its hair style, 0 when not given. "-hour <0 to 23>": the hour the world is entered at, noon when not given.
static ArgumentEntry s_helm("helm");
static ArgumentEntry s_hair("hair");
static ArgumentEntry s_hour("hour");

Thing MakePlayer(uint32_t low, const char* name, float x, float y, float z, float facing) {
    static const uint8_t races[] = { 1, 2, 3, 4, 5, 6, 7, 8, 10, 11 };
    Thing player;
    player.guid = GuidPlayer(low);
    player.typeId = ID_PLAYER;
    player.name = name;
    player.place.x = x;
    player.place.y = y;
    player.place.z = z;
    player.place.facing = facing;
    player.SetGuid(F_GUID, player.guid).Set(F_TYPE, HEIR_TYPE_PLAYER);

    uint8_t race = races[low % 10];
    uint8_t sex = (low / 10) % 2;
    PlayerLooks(player, race, 1, sex, low);

    PlayerName& entry = g_server.names[player.guid];
    entry.name = name;
    entry.race = race;
    entry.sex = sex;
    entry.classId = 1;
    return player;
}

Thing MakeGameObject(uint32_t entry, uint32_t low, const char* name, uint32_t type, uint32_t displayId, float x, float y, float z, float facing) {
    Thing object;
    // A game object that carries people (type 11) has a high part of its own.
    object.guid = type == 11 ? (0xF120000000000000ull | (static_cast<uint64_t>(entry) << WOWGUID_ENTRY_SHIFT) | low) : GuidGameObject(entry, low);
    object.typeId = ID_GAMEOBJECT;
    object.name = name;
    object.place.x = x;
    object.place.y = y;
    object.place.z = z;
    object.place.facing = facing;
    object.SetGuid(F_GUID, object.guid).Set(F_TYPE, HEIR_TYPE_GAMEOBJECT).Set(F_ENTRY, entry).SetFloat(F_SCALE, 1.0f);
    object.Set(F_GAMEOBJECT_DISPLAYID, displayId);
    // A rotation about the vertical axis, as a quaternion (x, y, z, w).
    object.SetFloat(F_GAMEOBJECT_PARENTROTATION + 2, sinf(facing / 2.0f)).SetFloat(F_GAMEOBJECT_PARENTROTATION + 3, cosf(facing / 2.0f));
    // The same rotation packed, as the creation of the object carries it: the client takes the way it faces from it.
    C4QuaternionCompressed packed = {};
    C4Quaternion rotation(packed);
    rotation.x = 0.0f;
    rotation.y = 0.0f;
    rotation.z = sinf(facing / 2.0f);
    rotation.w = cosf(facing / 2.0f);
    packed = rotation;
    object.rotation = static_cast<uint64_t>(packed.m_packed);
    // State (1: ready, closed), type, art kit, progress of the animation.
    object.SetBytes(F_GAMEOBJECT_BYTES_1, 1, static_cast<uint8_t>(type), 0, 255);

    GameObjectTemplate& gameObject = g_server.gameObjects[entry];
    gameObject.name = name;
    gameObject.type = type;
    gameObject.displayId = displayId;
    return object;
}

Thing MakeItem(uint32_t entry, uint32_t low, uint64_t owner, uint64_t container) {
    const ItemTemplate& item = g_server.items[entry];
    Thing thing;
    thing.guid = GuidItem(low);
    thing.typeId = item.containerSlots ? ID_CONTAINER : ID_ITEM;
    thing.name = item.name;
    thing.SetGuid(F_GUID, thing.guid).Set(F_TYPE, item.containerSlots ? HEIR_TYPE_CONTAINER : HEIR_TYPE_ITEM).Set(F_ENTRY, entry).SetFloat(F_SCALE, 1.0f);
    thing.SetGuid(F_ITEM_OWNER, owner).SetGuid(F_ITEM_CONTAINED, container);
    thing.Set(F_ITEM_STACK_COUNT, 1).Set(F_ITEM_DURABILITY, 100).Set(F_ITEM_MAXDURABILITY, 100);

    if (item.containerSlots) {
        thing.Set(F_CONTAINER_NUM_SLOTS, item.containerSlots);
    }

    return thing;
}

void BuildPlayer(uint32_t mapId, uint32_t zoneId, float x, float y, float z, float facing) {
    g_server.mapId = mapId;
    g_server.zoneId = zoneId;
    g_server.carried.clear();

    Thing& player = g_server.player;
    player = Thing();
    player.guid = GuidPlayer(1);
    player.typeId = ID_PLAYER;
    player.name = "Scripted";
    player.self = true;
    player.place.x = x;
    player.place.y = y;
    player.place.z = z;
    player.place.facing = facing;
    player.SetGuid(F_GUID, player.guid).Set(F_TYPE, HEIR_TYPE_PLAYER);
    PlayerLooks(player, 1, 1, 0, 7);

    // The look 7 is the hair style 0, which is a bare scalp on a human: another one when asked.
    if (const uint32_t hair = static_cast<uint32_t>(atoi(Option("hair", "0")))) {
        player.SetBytes(F_PLAYER_BYTES, 7 % 5, (7 / 5) % 5, static_cast<uint8_t>(hair), 0);
    }
    player.Set(F_PLAYER_NEXT_LEVEL_XP, 1000).Set(F_PLAYER_MAX_LEVEL, 80).Set(F_PLAYER_COINAGE, 1234567);
    player.Set(F_PLAYER_WATCHED_FACTION_INDEX, 0xFFFFFFFF);

    for (uint16_t i = 0; i < 7; i++) {
        player.SetFloat(F_PLAYER_MOD_DAMAGE_DONE_PCT + i, 1.0f);
    }

    g_server.names[player.guid] = { "Scripted", 1, 0, 1 };

    // One made-up item for each equipment slot, by the inventory type the slot takes.
    static const struct {
        uint32_t inventoryType;
        const char* name;
    } equipment[19] = {
        { 1, "Scripted Helm" }, { 2, "Scripted Necklace" }, { 3, "Scripted Shoulders" }, { 4, "Scripted Shirt" },
        { 5, "Scripted Chestpiece" }, { 6, "Scripted Belt" }, { 7, "Scripted Legs" }, { 8, "Scripted Boots" },
        { 9, "Scripted Bracers" }, { 10, "Scripted Gloves" }, { 11, "Scripted Ring" }, { 11, "Scripted Second Ring" },
        { 12, "Scripted Trinket" }, { 12, "Scripted Second Trinket" }, { 16, "Scripted Cloak" }, { 13, "Scripted Sword" },
        { 14, "Scripted Shield" }, { 15, "Scripted Bow" }, { 19, "Scripted Tabard" },
    };

    uint32_t low = 100;
    const bool wearsHelm = strcmp(Option("helm", "1"), "0") != 0;

    for (uint16_t slot = 0; slot < 19; slot++) {
        // The fortieth of its kind: the first ones of Item.dbc are test items without a look.
        uint32_t nth = 40 + (slot == 11 || slot == 13 ? 1 : 0);
        uint32_t entry = ItemEntryFor(equipment[slot].inventoryType, nth, equipment[slot].name);

        if (!entry) {
            continue;
        }

        // Bare-headed when asked, so that the hair of the character is seen. The other pieces keep their numbers.
        if (slot == 0 && !wearsHelm) {
            low++;
            continue;
        }

        Thing item = MakeItem(entry, low++, player.guid, player.guid);
        player.SetGuid(F_PLAYER_INV_SLOT_HEAD + 2 * slot, item.guid);
        player.Set(F_PLAYER_VISIBLE_ITEM_1 + 2 * slot, entry);
        g_server.carried.push_back(item);
    }

    // Four bags, each with three items; and five items in the backpack.
    uint32_t bagEntry = ItemEntryFor(18, 5, "Scripted Bag");
    uint32_t stuffEntry = ItemEntryFor(0, 60, "Scripted Trinket Box");

    for (uint16_t bag = 0; bag < 4 && bagEntry; bag++) {
        Thing container = MakeItem(bagEntry, low++, player.guid, player.guid);
        player.SetGuid(F_PLAYER_INV_SLOT_HEAD + 2 * (19 + bag), container.guid);

        for (uint16_t slot = 0; slot < 3 && stuffEntry; slot++) {
            Thing item = MakeItem(stuffEntry, low++, player.guid, container.guid);
            container.SetGuid(F_CONTAINER_SLOT_1 + 2 * slot, item.guid);
            g_server.carried.push_back(item);
        }

        g_server.carried.push_back(container);
    }

    for (uint16_t slot = 0; slot < 5 && stuffEntry; slot++) {
        Thing item = MakeItem(stuffEntry, low++, player.guid, player.guid);
        player.SetGuid(F_PLAYER_PACK_SLOT_1 + 2 * slot, item.guid);
        g_server.carried.push_back(item);
    }
}

// ---- The messages of a session

void ServerConnected() {
    // NetClient::HandleAuthChallenge: the difficulty of the proof of work, the seed, eight more words.
    Out out;
    out.U32(1).U32(0x12345678);

    for (uint32_t i = 0; i < 8; i++) {
        out.U32(0x01010101 * (i + 1));
    }

    out.Send(SMSG_AUTH_CHALLENGE);
}

static void SendAccountDataTimes() {
    // Packet_SMSG_ACCOUNT_DATA_TIMES: the time, a byte, a mask of the kinds that follow (none).
    Out out;
    out.U32(1000000).U8(1).U32(0);
    out.Send(SMSG_ACCOUNT_DATA_TIMES);
}

static void SendCharacterList() {
    // RealmConnection::HandleCharEnum.
    const Thing& player = g_server.player;
    uint32_t bytes0 = player.Get(F_UNIT_BYTES_0);
    uint32_t looks = player.Get(F_PLAYER_BYTES);

    Out out;
    out.U8(1);
    out.U64(player.guid).Str(player.name.c_str());
    out.U8(bytes0 & 0xFF).U8((bytes0 >> 8) & 0xFF).U8((bytes0 >> 16) & 0xFF);
    out.U8(looks & 0xFF).U8((looks >> 8) & 0xFF).U8((looks >> 16) & 0xFF).U8((looks >> 24) & 0xFF);
    out.U8(player.Get(F_PLAYER_BYTES_2) & 0xFF);
    out.U8(static_cast<uint8_t>(player.Get(F_UNIT_LEVEL)));
    out.U32(g_server.zoneId).U32(g_server.mapId);
    out.F32(player.place.x).F32(player.place.y).F32(player.place.z);
    out.U32(0).U32(0).U32(0).U8(0);
    out.U32(0).U32(0).U32(0);

    for (uint16_t slot = 0; slot < CHARACTER_INFO::INVENTORY_DISPLAY_SLOT_COUNT; slot++) {
        uint32_t entry = slot < 19 ? player.Get(F_PLAYER_VISIBLE_ITEM_1 + 2 * slot) : 0;
        auto item = g_server.items.find(entry);

        if (entry && item != g_server.items.end()) {
            out.U32(item->second.displayId).U8(static_cast<uint8_t>(item->second.inventoryType)).U32(0);
        } else {
            out.U32(0).U8(0).U32(0);
        }
    }

    out.Send(SMSG_CHAR_ENUM);
}

void ServerSendPlayer() {
    // The records of the items come before the items. A client that makes an item whose record it has not yet got
    // works, as a client with an empty cache shows on any server, but its assertion on this fills the log.
    if (g_server.tellItemsFirst) {
        std::set<uint32_t> told;

        for (const Thing& item : g_server.carried) {
            uint32_t entry = item.Get(F_ENTRY);

            if (told.insert(entry).second) {
                ServerTellItem(entry);
            }
        }
    }

    // What the character carries comes first, as a server sends it: the character names these GUIDs in its fields.
    Update update;

    for (const Thing& item : g_server.carried) {
        update.Create(item);
    }

    update.Create(g_server.player);
    update.Send();

    // Packet_SMSG_TIME_SYNC_REQ.
    Out sync;
    sync.U32(g_server.timeSyncCounter++);
    sync.Send(SMSG_TIME_SYNC_REQUEST);
}

void ServerSendLogin() {
    g_server.inRange.clear();
    ServerForgetAuras();
    const Place& place = g_server.player.place;

    // Packet_SMSG_LOGIN_VERIFY_WORLD.
    Out verify;
    verify.U32(g_server.mapId).F32(place.x).F32(place.y).F32(place.z).F32(place.facing);
    verify.Send(SMSG_LOGIN_VERIFY_WORLD);

    SendAccountDataTimes();

    // CGTutorial::OnTutorialFlags: every tutorial was seen.
    Out tutorial;

    for (uint32_t i = 0; i < 8; i++) {
        tutorial.U32(0xFFFFFFFF);
    }

    tutorial.Send(SMSG_TUTORIAL_FLAGS);

    // Packet_SMSG_LOGIN_SETTIMESPEED: noon, or the hour of "-hour", one game minute a real minute.
    uint32_t encoded;
    WowTime::WowEncodeTime(encoded, 0, std::min(atoi(Option("hour", "12")), 23), 3, 14, 5, 9, 0);
    Out time;
    time.U32(encoded).F32(0.01666667f).U32(0);
    time.Send(SMSG_LOGIN_SET_TIME_SPEED);

    ServerSendPlayer();
}

void ServerChangeMap(uint32_t mapId, float x, float y, float z, float facing) {
    g_server.inRange.clear();
    ServerForgetAuras();
    g_server.mapId = mapId;
    g_server.player.place.x = x;
    g_server.player.place.y = y;
    g_server.player.place.z = z;
    g_server.player.place.facing = facing;

    // Packet_SMSG_TRANSFER_PENDING, then Packet_SMSG_NEW_WORLD.
    Out pending;
    pending.U32(mapId);
    pending.Send(SMSG_TRANSFER_PENDING);

    Out world;
    world.U32(mapId).F32(x).F32(y).F32(z).F32(facing);
    world.Send(SMSG_NEW_WORLD);
}

// ---- Answers

static char* Dup(const std::string& text) {
    return SStrDupA(text.c_str(), __FILE__, __LINE__);
}

// The client's own records write themselves (Pack): what DBCache::AddItems reads is the entry, then the record.
static void PutRecord(Out& out, CDataStore& packed) {
    packed.Finalize();
    const void* data;
    uint32_t size;
    uint32_t alloc;
    packed.GetBufferParams(&data, &size, &alloc);
    out.Raw(data, size);
}

static void AnswerCreature(uint32_t entry) {
    Out out;
    auto found = g_server.creatures.find(entry);

    if (found == g_server.creatures.end()) {
        out.U32(entry | 0x80000000);
        out.Send(SMSG_QUERY_CREATURE_RESPONSE);
        return;
    }

    CreatureStats stats;
    memset(reinterpret_cast<uint8_t*>(&stats) + sizeof(void*), 0, sizeof(stats) - sizeof(void*));
    stats.m_name[0] = Dup(found->second.name);
    stats.m_subName = Dup(found->second.subName);
    stats.m_iconName = Dup("");
    stats.m_type = found->second.type;
    stats.m_displayId[0] = found->second.displayId;
    stats.m_hpModifier = 1.0f;
    stats.m_mpModifier = 1.0f;

    CDataStore packed;
    stats.Pack(&packed);
    out.U32(entry);
    PutRecord(out, packed);
    out.Send(SMSG_QUERY_CREATURE_RESPONSE);
}

void ServerTellGameObject(uint32_t entry) {
    Out out;
    auto found = g_server.gameObjects.find(entry);

    if (found == g_server.gameObjects.end()) {
        out.U32(entry | 0x80000000);
        out.Send(SMSG_QUERY_GAME_OBJECT_RESPONSE);
        return;
    }

    GameObjectStats stats;
    memset(&stats, 0, sizeof(stats));
    stats.m_typeID = found->second.type;
    stats.m_displayID = found->second.displayId;
    stats.m_name[0] = Dup(found->second.name);
    stats.m_iconName = Dup(found->second.icon);
    stats.m_castBarCaption = Dup(found->second.caption);
    stats.m_closeText = Dup("");
    memcpy(stats.m_propValue, found->second.prop, sizeof(stats.m_propValue));
    stats.m_scale = 1.0f;

    CDataStore packed;
    stats.Pack(&packed);
    out.U32(entry);
    PutRecord(out, packed);
    out.Send(SMSG_QUERY_GAME_OBJECT_RESPONSE);
}

void ServerTellItem(uint32_t entry) {
    Out out;
    auto found = g_server.items.find(entry);

    if (found == g_server.items.end()) {
        out.U32(entry | 0x80000000);
        out.Send(SMSG_ITEM_QUERY_SINGLE_RESPONSE);
        return;
    }

    const ItemTemplate& item = found->second;
    ItemStats stats;
    memset(reinterpret_cast<uint8_t*>(&stats) + sizeof(void*), 0, sizeof(stats) - sizeof(void*));
    stats.m_class = item.itemClass;
    stats.m_subClass = item.subClass;
    stats.m_soundOverrideSubclass = 0xFFFFFFFF;
    stats.m_name[0] = Dup(item.name);
    stats.m_description = Dup(item.description);
    stats.m_displayId = item.displayId;
    stats.m_quality = item.quality;
    stats.m_flags[0] = item.flags;
    stats.m_buyPrice = item.buyPrice;
    stats.m_sellPrice = item.sellPrice;
    stats.m_inventoryType = item.inventoryType;
    stats.m_allowableClass = 0xFFFFFFFF;
    stats.m_allowableRace = 0xFFFFFFFF;
    stats.m_itemLevel = 200;
    stats.m_requiredLevel = item.requiredLevel;
    stats.m_stackable = item.stackable;
    stats.m_statsCount = item.statValue ? 1 : 0;
    stats.m_statType[0] = item.statType;
    stats.m_statValue[0] = item.statValue;
    stats.m_damageMin[0] = item.damageMin;
    stats.m_damageMax[0] = item.damageMax;
    stats.m_resistances[0] = item.armor;
    stats.m_spellId[0] = item.spell;
    stats.m_spellTrigger[0] = item.spellTrigger;
    stats.m_spellCharges[0] = item.spellCharges;
    stats.m_spellCooldown[0] = item.spellCooldown;
    stats.m_bonding = item.bonding;
    stats.m_pageText = item.pageText;
    stats.m_startQuest = item.startQuest;
    stats.m_lockId = item.lockId;
    stats.m_bagFamily = item.bagFamily;
    stats.m_socketBonus = item.socketBonus;
    stats.m_gemProperties = item.gemProperties;
    stats.m_duration = item.duration;

    for (uint32_t i = 0; i < 3; i++) {
        stats.m_socketColor[i] = item.socketColor[i];
    }

    stats.m_containerSlots = item.containerSlots;
    stats.m_material = item.material;
    stats.m_sheatheType = item.sheathe;
    stats.m_maxDurability = item.maxDurability;
    stats.m_delay = 2000;
    stats.m_armorDamageModifier = 0.0f;

    CDataStore packed;
    stats.Pack(&packed);
    out.U32(entry);
    PutRecord(out, packed);
    out.Send(SMSG_ITEM_QUERY_SINGLE_RESPONSE);
}

static void AnswerName(uint64_t guid) {
    // ReceiveName: the GUID, a result (0: known), the name, the realm, race, sex, class, no declined names.
    auto found = g_server.names.find(guid);
    Out out;
    out.Packed(guid);

    if (found == g_server.names.end()) {
        out.U8(1);
    } else {
        out.U8(0).Str(found->second.name.c_str()).Str("");
        out.U8(found->second.race).U8(found->second.sex).U8(found->second.classId).U8(0);
    }

    out.Send(SMSG_QUERY_PLAYER_NAME_RESPONSE);
}

void ServerReceive(uint32_t opcode, const uint8_t* data, uint32_t size) {
    In in(data, size);

    switch (opcode) {
        case CMSG_AUTH_SESSION: {
            // RealmConnection::HandleAuthResponse: the result, then the billing and the expansion of the account.
            Out out;
            out.U8(AUTH_OK).U32(0).U8(0).U32(0).U8(2);
            out.Send(SMSG_AUTH_RESPONSE);
            break;
        }

        case CMSG_ENUM_CHARACTERS: {
            SendCharacterList();
            break;
        }

        case CMSG_READY_FOR_ACCOUNT_DATA_TIMES: {
            SendAccountDataTimes();
            break;
        }

        case CMSG_PLAYER_LOGIN: {
            if (g_server.onPlayerLogin) {
                g_server.onPlayerLogin();
            } else {
                ServerSendLogin();
            }

            break;
        }

        case CMSG_NAME_QUERY: {
            AnswerName(in.Get<uint64_t>());
            break;
        }

        case CMSG_QUERY_CREATURE: {
            AnswerCreature(in.Get<uint32_t>());
            break;
        }

        case CMSG_QUERY_GAME_OBJECT: {
            uint32_t entry = in.Get<uint32_t>();

            if (!g_server.gameObjectsKeptBack.count(entry)) {
                ServerTellGameObject(entry);
            }

            break;
        }

        case CMSG_ITEM_QUERY_SINGLE: {
            uint32_t entry = in.Get<uint32_t>();

            if (!g_server.itemsKeptBack.count(entry)) {
                ServerTellItem(entry);
            }

            break;
        }

        case CMSG_LOGOUT_REQUEST: {
            if (g_server.answerLogout) {
                // RealmConnection::HandleLogoutResponse: no error, at once. Then the logout is complete.
                Out response;
                response.U32(0).U8(1);
                response.Send(SMSG_LOGOUT_RESPONSE);
                Out().Send(SMSG_LOGOUT_COMPLETE);
            }

            break;
        }

        case CMSG_PLAYER_LOGOUT: {
            Out().Send(SMSG_LOGOUT_COMPLETE);
            break;
        }

        case MSG_MOVE_WORLDPORT_ACK: {
            if (g_server.onWorldPortAck) {
                g_server.onWorldPortAck();
            } else if (g_server.answerWorldPortAck) {
                ServerSendPlayer();
            }

            break;
        }

        case CMSG_PING: {
            // NetClient::HandlePong: the sequence number of the ping.
            Out out;
            out.U32(in.Get<uint32_t>());
            out.Send(SMSG_PONG);
            break;
        }

        default: {
            break;
        }
    }
}
