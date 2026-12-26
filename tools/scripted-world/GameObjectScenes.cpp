#include "tools/scripted-world/ScriptedWorld.h"

#include <cmath>
#include <cstdio>
#include "engine/base/Coordinate.h"
#include "engine/event/Event.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Shared.h"
#include "engine/ui/frames/CSimpleTop.h"
#include "engine/ui/script/FrameScript.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/ChrRacesRec.h"
#include "game/data/records/DestructibleModelDataRec.h"
#include "game/data/records/GameObjectArtKitRec.h"
#include "game/data/records/GameObjectDisplayInfoRec.h"
#include "game/data/records/LockRec.h"
#include "game/data/records/SpellRec.h"
#include "game/data/records/TaxiPathNodeRec.h"
#include "game/data/records/TransportAnimationRec.h"
#include "game/ecs/Ecs.h"
#include "game/entities/corpses/Corpse.h"
#include "game/entities/effects/Effect_C.h"
#include "game/entities/game-objects/GameObjectTypes.h"
#include "game/entities/manager/CClientObjCreate.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/movement/MovementGlobals.h"
#include "game/entities/movement/Movement_C.h"
#include "game/entities/objects/ObjectFade.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerLoot.h"
#include "game/entities/players/PlayerState.h"
#include <cstdint>
#include "engine/math/C3Vector.h"
#include "engine/math/geometry/CAaBox.h"
#include "game/data/cache/CreatureStats.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/UnitEffects.h"
#include "game/entities/units/UnitFacing.h"
#include "game/entities/units/UnitState.h"
#include "game/network/Types.h"
#include "game/spells/SpellEnums.h"
#include "game/spells/Spell_C.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/ui/input/InputControl.h"
#include "game/ui/input/Types.h"
#include "game/world/World.h"
#include "tools/scripted-world/Fields.h"

// Scene "gameobjects": the game objects, as a player meets them. One of each type the client knows and one it does not
// know, before and after the record of its entry comes; the mouse over them, clicks, their states, their flags, their
// animations; a door in the way, closed then open; from too far; out of range and back; a lift and a ship with the
// character, somebody else, a corpse, an area and a chair on them; a change of map on the ship; the end of the world
// among them.
//
// What moves counts its way from the clock it was made at. Everything is made once so that its files are read, then
// goes out of range and comes back at a time of the clock that is the same in every run.

static const float PLACE[4] = { -8833.38f, 628.63f, 94.01f, 0.6f };
static const float OTHER_PLACE[4] = { 1629.36f, -4373.39f, 31.26f, 3.5f };

enum : uint16_t {
    F_CORPSE = OBJECT_END,
    F_CORPSE_OWNER = F_CORPSE + CGCorpseData::CORPSE_FIELD_OWNER,
    F_CORPSE_DISPLAY_ID = F_CORPSE + CGCorpseData::CORPSE_FIELD_DISPLAY_ID,
    F_CORPSE_BYTES_1 = F_CORPSE + CGCorpseData::CORPSE_FIELD_BYTES_1,
    F_CORPSE_BYTES_2 = F_CORPSE + CGCorpseData::CORPSE_FIELD_BYTES_2,
    F_PLAYER_TRACK_RESOURCES = F_PLAYER + CGPlayerLocalData::PLAYER_TRACK_RESOURCES,
};

static const uint32_t FIRST_ENTRY = 920000;
static const uint32_t FIRST_LOW = 8000;
static const uint32_t SPELL_HERBS = 2366;
static const uint32_t SPELL_FISHING = 7620;
static const uint32_t UNKNOWN_TYPE = 20;

static Thing s_things[NUM_GAMEOBJECT_TYPE];
static Thing s_lift, s_ship, s_earlyChest, s_earlyGate;

// What stands on the lift. The first ones leave with it; what comes back after its transport left is no longer on it,
// so others take their place.
struct Riders {
    Thing chair, rider, corpse, area;
};

static Riders s_firstRiders, s_riders;
static uint32_t s_herbLock, s_keyLock, s_alignments, s_counter;
static bool s_shipOut;

// ---- What the client keeps of a game object

static int32_t DisplayState(CGObject_C* object) {
    return GameObjects::GetDisplayState(GameObject::From(object));
}

static void SetTimeOffset(CGObject_C* object, uint32_t offset) {
    GameObjects::SetTransportTimeOffset(GameObject::From(object), offset);
}

static void TraceKept(CGObject_C* object) {
    const GameObject thing = GameObject::From(object);
    const GameObjectState& kept = thing.State();
    const CAaBox box = GameObjects::GetWorldBounds(thing);
    const CPassenger& place = kept.m_place;
    LockRec* lock = GameObjects::GetLockRec(thing);
    const char* open = GameObjects::GetOpenText(thing);
    const char* close = GameObjects::GetCloseText(thing);
    uint32_t packed[2];
    memcpy(packed, &place.m_facing, sizeof(packed));
    Trace("    state %d, pending %d, solid %d, known %d, sparkles %d, use %d, cursor %d, range %d, tracked %d, reaches %.3f, rotation %08X %08X, flags %u", kept.m_displayState, kept.m_pendingAnim, kept.m_solid ? 1 : 0, kept.m_stats ? 1 : 0,
        kept.m_lootEffect ? 1 : 0, GameObjects::CanUse(thing) ? 1 : 0, GameObjects::GetCursor(thing), object->GetObjectModel() && object->GetObjectModel()->IsLoaded(0, 0) ? static_cast<int32_t>(GameObjects::CheckRange(thing)) : -1, GameObjects::IsTracked(thing) ? 1 : 0,
        GameObjects::GetInteractDistanceSquared(thing), packed[0], packed[1], place.m_passengerFlags);
    Trace("    bounds %.3f %.3f %.3f, %.3f %.3f %.3f; combat %d, mounted %d, immune %d, creator %d, page %d %d %d, lock %d, reaction %d, open %s, close %s", box.b.x, box.b.y, box.b.z, box.t.x, box.t.y, box.t.z, GameObjects::IsUsableInCombat(thing) ? 1 : 0,
        GameObjects::IsUsableMounted(thing) ? 1 : 0, GameObjects::IsUsableWhileImmune(thing) ? 1 : 0, GameObjects::IsCreatorOnlyUse(thing) ? 1 : 0, GameObjects::GetPageTextID(thing), GameObjects::GetPageTextMaterial(thing), GameObjects::GetPageTextLanguage(thing),
        lock ? lock->m_ID : 0, static_cast<int32_t>(GameObjects::GetReaction(thing, ClntObjMgrGetActivePlayerObj())), open ? open : "none", close ? close : "none");
}

// ---- What the server holds

static void Spot(float ahead, float left, float (&place)[3]) {
    place[0] = PLACE[0] + ahead * std::cos(PLACE[3]) - left * std::sin(PLACE[3]);
    place[1] = PLACE[1] + ahead * std::sin(PLACE[3]) + left * std::cos(PLACE[3]);
    place[2] = PLACE[2];
}

static void Property(uint32_t entry, int32_t property, uint32_t value) {
    GameObjectTemplate& known = g_server.gameObjects[entry];
    const int32_t index = CGameObjectDef::GetPropNum(static_cast<int32_t>(known.type), property);

    if (index >= 0 && index < 24) {
        known.prop[index] = value;
    }
}

static uint32_t Shown(const char* model, uint32_t nth) {
    const uint32_t display = GameObjectDisplay(model, nth);
    return display ? display : GameObjectDisplay(model, 0);
}

struct Kind {
    uint32_t type;
    const char* name;
    const char* model;
    uint32_t nth;
    float ahead;
    float left;
};

// Where the character looks: the door in its way, then what is met with the mouse. The others stand behind it.
static const Kind KINDS[] = {
    { TYPE_DOOR, "Scene Door", "door", 3, 5.0f, 0.0f },
    { TYPE_CHEST, "Scene Chest", "chest", 1, 4.0f, 3.5f },
    { TYPE_MAILBOX, "Scene Mail Box", "mailbox", 0, 4.0f, -3.5f },
    { TYPE_CHAIR, "Scene Chair", "chair", 0, 2.5f, 3.0f },
    { TYPE_BUTTON, "Scene Lever", "lever", 0, 2.5f, -3.0f },
    { TYPE_QUESTGIVER, "Scene Board", "wantedposter", 0, -4.0f, -8.0f },
    { TYPE_BINDER, "Scene Binder", "chest", 0, -4.0f, -4.0f },
    { TYPE_GENERIC, "Scene Generic", "barrel", 0, -4.0f, 0.0f },
    { TYPE_TRAP, "Scene Trap", "trap", 0, -4.0f, 4.0f },
    { TYPE_SPELL_FOCUS, "Scene Focus", "anvil", 0, -4.0f, 8.0f },
    { TYPE_TEXT, "Scene Book", "book", 0, -2.0f, -3.0f },
    { TYPE_GOOBER, "Scene Goober", "crate", 0, -2.0f, 3.0f },
    { TYPE_TRANSPORT, "Scene Gate", "elevator", 0, -20.0f, 14.0f },
    { TYPE_AREADAMAGE, "Scene Fire", "fire", 0, -8.0f, -8.0f },
    { TYPE_CAMERA, "Scene Camera", "crystal", 0, -8.0f, -4.0f },
    { TYPE_MAP_OBJECT, "Scene House", ".wmo", 2, -60.0f, 40.0f },
    { UNKNOWN_TYPE, "Scene Unknown", "chest", 0, -8.0f, 0.0f },
    { TYPE_DUEL_ARBITER, "Scene Flag", "duelingflag", 0, -8.0f, 4.0f },
    { TYPE_FISHINGNODE, "Scene Bobber", "bobber", 0, -8.0f, 8.0f },
    { TYPE_RITUAL, "Scene Ritual", "ritual", 0, -12.0f, -8.0f },
    { TYPE_SPELLCASTER, "Scene Portal", "portal", 0, -12.0f, -4.0f },
    { TYPE_MEETINGSTONE, "Scene Stone", "meetingstone", 0, -12.0f, 0.0f },
    { TYPE_FLAGSTAND, "Scene Flag Stand", "flag", 0, -12.0f, 4.0f },
    { TYPE_FISHINGHOLE, "Scene Fish", "fish", 0, -12.0f, 8.0f },
    { TYPE_FLAGDROP, "Scene Flag Drop", "flag", 1, -16.0f, -8.0f },
    { TYPE_MINIGAME, "Scene Game", "chest", 2, -16.0f, -4.0f },
    { TYPE_CAPTUREPOINT, "Scene Tower Flag", "banner", 0, -16.0f, 0.0f },
    { TYPE_AURAGENERATOR, "Scene Aura", "crystal", 1, -16.0f, 4.0f },
    { TYPE_DUNGEON_DIFFICULTY, "Scene Skull", "difficulty", 0, -16.0f, 8.0f },
    { TYPE_BARBER_CHAIR, "Scene Barber Chair", "barber", 0, -2.0f, -6.0f },
    { TYPE_DESTRUCTIBLE_BUILDING, "Scene Wall", ".wmo", 0, 70.0f, 60.0f },
    { TYPE_GUILD_BANK, "Scene Vault", "guildvault", 0, -2.0f, 6.0f },
    { TYPE_TRAPDOOR, "Scene Trap Door", ".wmo", 1, -80.0f, -60.0f },
};

static void FindLocks() {
    s_herbLock = s_keyLock = 0;

    for (int32_t index = 0; index < g_lockDB.GetNumRecords(); index++) {
        const LockRec* lock = g_lockDB.GetRecordByIndex(index);

        // Herbs: the second kind of lock.
        if (!s_herbLock && lock->m_type[0] == LOCK_KEY_SKILL && lock->m_Index[0] == 2 && !lock->m_type[1]) {
            s_herbLock = static_cast<uint32_t>(lock->m_ID);
        }

        if (!s_keyLock && lock->m_type[0] == LOCK_KEY_ITEM && lock->m_Index[0] && !lock->m_type[1]) {
            s_keyLock = static_cast<uint32_t>(lock->m_ID);
        }
    }

    Check(s_herbLock && s_keyLock, "the data has a lock for herbs and one for a key");
}

static void MakeThings() {
    FindLocks();

    for (const Kind& kind : KINDS) {
        float place[3];
        Spot(kind.ahead, kind.left, place);
        const uint32_t display = Shown(kind.model, kind.nth);
        s_things[kind.type] = MakeGameObject(FIRST_ENTRY + kind.type, FIRST_LOW + kind.type, kind.name, kind.type, display, place[0], place[1], place[2], PLACE[3] + 3.0f);
        const GameObjectDisplayInfoRec* shown = g_gameObjectDisplayInfoDB.GetRecord(static_cast<int32_t>(display));
        Trace("type %u, %s: display %u, %s", kind.type, kind.name, display, shown ? shown->m_modelName : "none");
        Check(shown != nullptr, "the files of the game have a model for it");

        // Every property that is a switch of what the client shows.
        const uint32_t entry = FIRST_ENTRY + kind.type;
        Property(entry, CGameObjectDef::PROP_HIGHLIGHT, 1);
        Property(entry, CGameObjectDef::PROP_FLOATINGTOOLTIP, kind.type % 2);
        Property(entry, CGameObjectDef::PROP_ALLOWMOUNTED, kind.type % 2);
        Property(entry, CGameObjectDef::PROP_CHAIRSLOTS, 3);
        Property(entry, CGameObjectDef::PROP_RADIUS, 20);
        Property(entry, CGameObjectDef::PROP_MINLEVEL, 10);
        Property(entry, CGameObjectDef::PROP_MAXLEVEL, 80);
        Property(entry, CGameObjectDef::PROP_AREAID, 12);
        Property(entry, CGameObjectDef::PROP_WORLDSTATE1, 1234);
    }

    s_things[TYPE_DOOR].Set(F_GAMEOBJECT_FLAGS, 0);
    Property(FIRST_ENTRY + TYPE_BUTTON, CGameObjectDef::PROP_LOCK, s_keyLock);
    s_things[TYPE_BUTTON].Set(F_GAMEOBJECT_FLAGS, CGGameObjectData::FLAG_LOCKED);
    Property(FIRST_ENTRY + TYPE_CHEST, CGameObjectDef::PROP_LOCK, s_herbLock);
    s_things[TYPE_CHEST].Set(F_GAMEOBJECT_LEVEL, 1);
    Property(FIRST_ENTRY + TYPE_FISHINGHOLE, CGameObjectDef::PROP_LOCK, s_herbLock);
    Property(FIRST_ENTRY + TYPE_TEXT, CGameObjectDef::PROP_TEXTID, 1);
    Property(FIRST_ENTRY + TYPE_TEXT, CGameObjectDef::PROP_TEXTMATERIAL, 1);
    Property(FIRST_ENTRY + TYPE_GOOBER, CGameObjectDef::PROP_ONLYCREATORUSE, 1);
    s_things[TYPE_GOOBER].SetGuid(F_GAMEOBJECT + CGGameObjectData::OBJECT_FIELD_CREATED_BY, g_server.player.guid);
    Property(FIRST_ENTRY + TYPE_QUESTGIVER, CGameObjectDef::PROP_CUSTOMANIM, 0);
    s_things[TYPE_TRAP].Set(F_GAMEOBJECT_FACTION, 14);
    s_things[TYPE_RITUAL].SetGuid(F_GAMEOBJECT + CGGameObjectData::OBJECT_FIELD_CREATED_BY, g_server.player.guid);
    g_server.gameObjects[FIRST_ENTRY + TYPE_GOOBER].caption = "Opening";
    g_server.gameObjects[FIRST_ENTRY + TYPE_SPELLCASTER].icon = "Interact";
    // A gate with two states: the time one of them takes is in the level field.
    s_things[TYPE_TRANSPORT].extraFlags = OBJECT_UPDATE_FLAGS::UPDATEFLAG_TRANSPORT;

    if (g_destructibleModelDataDB.GetNumRecords()) {
        Property(FIRST_ENTRY + TYPE_DESTRUCTIBLE_BUILDING, CGameObjectDef::PROP_DESTRUCTIBLE_DATA, static_cast<uint32_t>(g_destructibleModelDataDB.GetRecordByIndex(0)->m_id));
    }

    // Turned and grown: what comes from the rotation and the scale shows.
    s_things[TYPE_GENERIC].SetFloat(F_SCALE, 1.5f);

    if (g_gameObjectArtKitDB.GetNumRecords()) {
        s_things[TYPE_CAPTUREPOINT].SetBytes(F_GAMEOBJECT_BYTES_1, 1, TYPE_CAPTUREPOINT, static_cast<uint8_t>(g_gameObjectArtKitDB.GetRecordByIndex(0)->m_id), 255);
    }
}

static void Ride(Thing& thing, const Thing& transport, float x, float y, float z) {
    thing.place.x = transport.place.x + x;
    thing.place.y = transport.place.y + y;
    thing.place.z = transport.place.z + z;
    thing.place.transport = transport.guid;
    thing.place.tx = x;
    thing.place.ty = y;
    thing.place.tz = z;
    thing.place.tfacing = 1.0f;
}

// The first lift of the files that goes somewhere: its entry, and how long its way is.
static uint32_t LiftEntry(uint32_t& period) {
    const int32_t count = g_transportAnimationDB.GetNumRecords();

    for (int32_t i = 0; i + 1 < count; i++) {
        const TransportAnimationRec* first = g_transportAnimationDB.GetRecordByIndex(i);
        const TransportAnimationRec* last = first;
        bool moves = false;

        while (i + 1 < count && g_transportAnimationDB.GetRecordByIndex(i + 1)->m_TransportID == first->m_TransportID) {
            last = g_transportAnimationDB.GetRecordByIndex(++i);
            moves = moves || last->m_pos[2] != first->m_pos[2];
        }

        if (moves && first->m_TimeIndex == 0 && last->m_TimeIndex >= 2000 && last->m_TimeIndex <= 60000) {
            period = static_cast<uint32_t>(last->m_TimeIndex);
            return static_cast<uint32_t>(first->m_TransportID);
        }
    }

    return 0;
}

// The way of the files that starts nearest to the character and stays on its map.
static uint32_t ShipWay(float (&start)[3]) {
    uint32_t best = 0;
    float nearest = 0.0f;
    const int32_t count = g_taxiPathNodeDB.GetNumRecords();

    for (int32_t i = 0; i < count;) {
        const TaxiPathNodeRec* first = g_taxiPathNodeDB.GetRecordByIndex(i);
        bool here = true;
        int32_t next = i;

        for (; next < count && g_taxiPathNodeDB.GetRecordByIndex(next)->m_PathID == first->m_PathID; next++) {
            here = here && g_taxiPathNodeDB.GetRecordByIndex(next)->m_ContinentID == 0;
        }

        const float x = first->m_loc[0] - PLACE[0];
        const float y = first->m_loc[1] - PLACE[1];
        const float away = x * x + y * y;

        if (here && next - i >= 6 && (!best || away < nearest)) {
            best = static_cast<uint32_t>(first->m_PathID);
            nearest = away;
            memcpy(start, first->m_loc, sizeof(start));
        }

        i = next;
    }

    return best;
}

static void MakeRiders(Riders& riders, uint32_t low) {
    riders.chair = MakeGameObject(FIRST_ENTRY + 100, 8101 + low, "Scene Chair on the Lift", TYPE_CHAIR, Shown("chair", 1), 0.0f, 0.0f, 0.0f, 0.5f);
    Property(FIRST_ENTRY + 100, CGameObjectDef::PROP_CHAIRSLOTS, 2);
    Ride(riders.chair, s_lift, -1.0f, -1.0f, 0.0f);
    riders.rider = MakePlayer(8110 + low, "Scenerider", 0.0f, 0.0f, 0.0f, 1.0f);
    Ride(riders.rider, s_lift, 1.0f, 0.0f, 0.0f);

    const ChrRacesRec* human = g_chrRacesDB.GetRecord(1);
    riders.corpse.guid = 0xF101000000000000ull | (8120 + low);
    riders.corpse.typeId = ID_CORPSE;
    riders.corpse.name = "Scenecorpse";
    riders.corpse.SetGuid(F_GUID, riders.corpse.guid).Set(F_TYPE, HEIR_TYPE_CORPSE).SetFloat(F_SCALE, 1.0f);
    riders.corpse.SetGuid(F_CORPSE_OWNER, riders.rider.guid).Set(F_CORPSE_DISPLAY_ID, human ? static_cast<uint32_t>(human->m_MaleDisplayId) : 49).SetBytes(F_CORPSE_BYTES_1, 0, 1, 0, 2).SetBytes(F_CORPSE_BYTES_2, 1, 2, 3, 1);
    Ride(riders.corpse, s_lift, 0.0f, 1.0f, 0.0f);
    const float area[3] = { s_lift.place.x, s_lift.place.y, s_lift.place.z };
    riders.area = MakeArea(0xF100000000000000ull | (8130 + low), 10, riders.rider.guid, area, ClockNow());
    Ride(riders.area, s_lift, 0.0f, -1.0f, 0.0f);
}

static void MakeTransports() {
    float place[3];
    uint32_t period = 0;
    const uint32_t lift = LiftEntry(period);
    Check(lift != 0, "the files of the game have a lift that moves");
    Spot(14.0f, -9.0f, place);
    s_lift = MakeGameObject(lift, 8100, "Scene Lift", TYPE_TRANSPORT, GameObjectDisplay("elevator", 0), place[0], place[1], place[2], 0.0f);
    s_lift.Set(F_GAMEOBJECT_FLAGS, CGGameObjectData::FLAG_TRANSPORT);
    s_lift.extraFlags = OBJECT_UPDATE_FLAGS::UPDATEFLAG_TRANSPORT;

    // The same lift with a time for the state it is in: it stands at one end, and goes to the other when told.
    s_things[TYPE_TRANSPORT] = MakeGameObject(lift, FIRST_LOW + TYPE_TRANSPORT, "Scene Gate", TYPE_TRANSPORT, GameObjectDisplay("elevator", 0), s_things[TYPE_TRANSPORT].place.x, s_things[TYPE_TRANSPORT].place.y, PLACE[2], 0.0f);
    s_things[TYPE_TRANSPORT].extraFlags = OBJECT_UPDATE_FLAGS::UPDATEFLAG_TRANSPORT;
    s_things[TYPE_TRANSPORT].Set(F_GAMEOBJECT_LEVEL, period / 2).Set(F_GAMEOBJECT_DYNAMIC, 0xFFFF0000);
    g_server.gameObjects[lift].name = "Scene Lift";

    MakeRiders(s_firstRiders, 50);
    MakeRiders(s_riders, 0);
    s_earlyChest = MakeGameObject(FIRST_ENTRY + TYPE_CHEST, 8150, "Scene Chest", TYPE_CHEST, s_things[TYPE_CHEST].Get(F_GAMEOBJECT_DISPLAYID), s_things[TYPE_CHEST].place.x + 1.0f, s_things[TYPE_CHEST].place.y + 1.0f, PLACE[2], 0.0f);
    s_earlyGate = s_things[TYPE_TRANSPORT];
    s_earlyGate.guid += 8151 - (FIRST_LOW + TYPE_TRANSPORT);
    s_earlyGate.SetGuid(F_GUID, s_earlyGate.guid);
    s_earlyGate.place.y += 12.0f;

    float start[3] = {};
    const uint32_t way = ShipWay(start);
    Trace("lift %u, a way of %u ms; ship on the way %u from %.2f %.2f %.2f", lift, period, way, start[0], start[1], start[2]);
    Check(way != 0, "the files of the game have a way for a ship");
    s_ship = MakeGameObject(FIRST_ENTRY + 101, 8140, "Scene Ship", TYPE_MO_TRANSPORT, Shown("transportship", 0), start[0], start[1], start[2], 0.0f);
    s_ship.guid = GuidTransport(8140);
    s_ship.SetGuid(F_GUID, s_ship.guid).Set(F_GAMEOBJECT_FLAGS, CGGameObjectData::FLAG_TRANSPORT).Set(F_GAMEOBJECT_LEVEL, 120000);
    s_ship.extraFlags = OBJECT_UPDATE_FLAGS::UPDATEFLAG_TRANSPORT;
    Property(FIRST_ENTRY + 101, CGameObjectDef::PROP_TAXIPATHID, way);
    Property(FIRST_ENTRY + 101, CGameObjectDef::PROP_MOVESPEED, 20);
    Property(FIRST_ENTRY + 101, CGameObjectDef::PROP_ACCELRATE, 1);
    Property(FIRST_ENTRY + 101, CGameObjectDef::PROP_TRANSPORTPHYSICS, 1);
    Property(FIRST_ENTRY + 101, CGameObjectDef::PROP_ALLOW_STOPPING, 1);
}

static void CreateThings() {
    Update update;

    for (const Kind& kind : KINDS) {
        update.Create(s_things[kind.type]);
    }

    update.Create(s_lift).Create(s_ship).Create(s_earlyChest).Create(s_earlyGate).Send();
}

static void CreateRiders(const Riders& riders) {
    Update().Create(riders.chair).Create(riders.rider).Create(riders.corpse).Create(riders.area).Send();
}

static std::vector<uint64_t> AllGuids() {
    std::vector<uint64_t> guids;

    for (const Kind& kind : KINDS) {
        guids.push_back(s_things[kind.type].guid);
    }

    for (const Thing* thing : { &s_lift, &s_ship, &s_earlyChest, &s_earlyGate, &s_firstRiders.chair, &s_firstRiders.rider, &s_firstRiders.corpse, &s_firstRiders.area, &s_riders.chair, &s_riders.rider, &s_riders.corpse, &s_riders.area }) {
        guids.push_back(thing->guid);
    }

    return guids;
}

// ---- What the client shows

static CGObject_C* Object(uint64_t guid) {
    return ClntObjMgrObjectPtr(WOWGUID{ guid }, TYPE_OBJECT, __FILE__, __LINE__);
}

static const char* FileOf(const CM2Model* model) {
    return model && model->m_shared ? model->m_shared->m_fileName : "";
}

static void LookPlace(const char* what, uint64_t guid) {
    CGObject_C* object = Object(guid);

    if (!object) {
        Trace("  %s: not there%s", what, InLazyList(guid) ? ", kept aside" : "");
        return;
    }

    const C3Vector position = object->GetPosition();
    const C3Vector raw = object->GetRawPosition();
    Trace("  %s: at %.3f %.3f %.3f, raw %.3f %.3f %.3f, faces %.4f, raw %.4f, speed %.3f, on %016llX", what, position.x, position.y, position.z, raw.x, raw.y, raw.z, object->GetFacing(), object->GetRawFacing(), object->GetSpeed(),
        static_cast<unsigned long long>(object->GetTransportGUID()));
}

static void Look(const char* what, uint64_t guid) {
    LookPlace(what, guid);
    CGObject_C* object = Object(guid);

    if (!object) {
        return;
    }

    uint32_t effects = 0;

    for (const CEffect* effect = object->m_effectList; effect; effect = effect->m_next) {
        effects++;
    }

    const char* name = object->GetObjectName();
    const C3Vector label = object->GetNamePosition();
    const C3Vector position = object->GetPosition();
    Trace("    scale %.4f, true %.4f, highlight %d, suppressed %d, model flags %08X, alpha %u, base %.2f, in the map %d, effects %u, name %s at %.3f %.3f %.3f", object->GetScale(), object->GetTrueScale(), object->CanHighlight(),
        object->IsHighlightSuppressed(), static_cast<uint32_t>(object->m_modelFlags), object->m_fade->m_alpha, object->GetBaseAlpha(), object->m_worldObject ? 1 : 0, effects, name ? name : "none", label.x, label.y, label.z);
    Trace("    solid to the mouse %d, collides %d %d, tooltip floats %d, fades in %d, transport %d, inside %d, quests %d, icon %d", object->IsSolidSelectable(), object->IsCollidable(0), object->IsCollidable(static_cast<int32_t>(WORLD_QUERY_IGNORE_DOORS)),
        object->FloatingTooltip(), object->ShouldFadeIn(), object->IsTransport(), object->IsPointInside(position), object->IsQuestGiver(), object->m_interactIcon ? 1 : 0);
    const C4Quaternion turn = object->IsA(TYPE_GAMEOBJECT) ? object->GetRotation() : C4Quaternion(C4QuaternionCompressed{});
    const C44Matrix matrix = object->GetMatrix();
    Trace("    turned %.4f %.4f %.4f %.4f, matrix %.4f %.4f %.4f, %.4f %.4f %.4f, %.3f %.3f %.3f", turn.x, turn.y, turn.z, turn.w, matrix.a0, matrix.a1, matrix.a2, matrix.b0, matrix.b1, matrix.b2, matrix.d0, matrix.d1, matrix.d2);

    if (object->IsA(TYPE_GAMEOBJECT)) {
        TraceKept(object);
    }

    CM2Model* model = object->GetObjectModel();

    if (!model) {
        Trace("    no model");
        return;
    }

    M2BoneSequenceInfo info = {};
    const bool loaded = model->IsLoaded(0, 0);

    if (loaded) {
        model->GetBoneSequenceInfo(M2_KEY_BONE_NONE, info);
    }

    const C44Matrix& world = model->m_worldTransform;
    Trace("    model %s, loaded %d, sequence %u, stands still %d, placed %.4f %.4f %.4f, %.3f %.3f %.3f", FileOf(model), loaded ? 1 : 0, info.m_sequenceId, model->m_lastAnimTime ? 1 : 0, world.a0, world.a1, world.a2, world.d0, world.d1, world.d2);

    for (const CM2Model* attached = model->m_attachList; attached; attached = attached->m_attachNext) {
        Trace("    holds %s", FileOf(attached));
    }
}

static uint32_t s_boxChecks;

// A check that writes only when it fails.
template <typename... Args>
static void Fault(bool ok, const char* format, Args... args) {
    s_boxChecks++;

    if (!ok) {
        Check(false, format, args...);
    }
}

// Every game object, in range or not, has the state of one in the box of its entity, and nothing else has.
static void CheckBoxes() {
    ObjectMgr* manager = ClntObjMgrGetCurrent();

    if (!manager) {
        return;
    }

    uint32_t count = 0;

    for (auto* table : { &manager->m_objects, &manager->m_lazyCleanupObjects }) {
        for (CGObject_C* object = table->Head(); object; object = table->Next(object)) {
            const bool isOne = object->IsA(TYPE_GAMEOBJECT);
            const uint64_t guid = object->m_obj->m_guid.m_guid;
            const GameObject thing = GameObject::From(object);
            count += isOne ? 1 : 0;
            Fault(static_cast<bool>(thing) == isOne, "%016llX has the state of a game object exactly when it is one", guid);
            Fault(Ecs::BoxOf(object->m_entity, Ecs::BOX_GAME_OBJECT) == (thing ? &thing.State() : nullptr), "%016llX: the box of the game object is the one the object points at", guid);
        }
    }

    Fault(Ecs::BoxCount(Ecs::BOX_GAME_OBJECT) == count, "%u boxes of game objects in the world for %u game objects", Ecs::BoxCount(Ecs::BOX_GAME_OBJECT), count);
}

static void CheckNothingLeft() {
    Fault(Ecs::BoxCount(Ecs::BOX_GAME_OBJECT) == 0, "%u boxes of game objects are left once the character is out of the world", Ecs::BoxCount(Ecs::BOX_GAME_OBJECT));
    Log("measure: %u checks of the boxes of game objects", s_boxChecks);
}

static void CheckEntities(const char* when) {
    CheckBoxes();
    Check(Entities() == ObjectsInManager() + ObjectsOutOfRange(), "%s: an entity for each object", when);
}

static void LookThings() {
    CheckBoxes();

    for (const Kind& kind : KINDS) {
        Look(kind.name, s_things[kind.type].guid);
    }

    Look("the lift", s_lift.guid);
    Look("the ship", s_ship.guid);
}

static void LookRiders(const Riders& riders = s_riders) {
    CheckBoxes();
    LookPlace("the lift", s_lift.guid);
    LookPlace("the ship", s_ship.guid);
    LookPlace("the chair on the lift", riders.chair.guid);
    LookPlace("the rider", riders.rider.guid);
    LookPlace("the corpse on the lift", riders.corpse.guid);
    LookPlace("the area on the lift", riders.area.guid);
    LookPlace("the character", g_server.player.guid);
}

static void LookEarly() {
    Look("the early chest", s_earlyChest.guid);
    Look("the early gate", s_earlyGate.guid);
}

static bool Loaded() {
    for (uint64_t guid : AllGuids()) {
        CGObject_C* object = Object(guid);
        CM2Model* model = object ? object->GetObjectModel() : nullptr;

        if (model && !model->IsLoaded(0, 1)) {
            return false;
        }
    }

    return true;
}

// The time of the last transport that moved is kept by the movement, and goes in the messages of the character.
static void ForgetTransportTime() {
    MovementGetGlobals()->m_transportTime = 0;
    MovementGetGlobals()->m_transportTime2 = 0;
    MovementGetGlobals()->m_hasTransportTime2 = 0;
}

// After a wait whose length is not the same in two runs: the models, then a fixed time on the clock.
static void Align(Script& script) {
    script.After(100, "the client took it", [] {});
    script.When("the models asked for are read", Loaded, 60000);
    // What is drawn as a map object says nothing of its files here: a time that is enough for them.
    script.After(4000, "everything stands still", [] {});
    script.After(0, "the clock is set", [] {
        const uint32_t time = 120000 + 120000 * s_alignments++;
        Check(ClockAlign(time), "the clock was before %u ms", time);
        ForgetTransportTime();

        for (const Thing* thing : { &s_lift, &s_ship, &s_things[TYPE_TRANSPORT] }) {
            if (CGObject_C* object = Object(thing->guid)) {
                // The ship waits at the start of its way.
                SetTimeOffset(object, (thing == &s_ship ? 45000u : 0u) - time);
            }
        }
    });
    script.After(500, "the frames go on", [] {});
}

// ---- The mouse and what an addon sees

static void Listen() {
    // The map in the corner asserts when it draws the tiles of a place far from the last one.
    RunLua("MinimapCluster:Hide() ThingLines = {} "
           "ThingFrame = ThingFrame or CreateFrame('Frame') "
           "for _, event in ipairs({ 'LOOT_OPENED', 'LOOT_CLOSED', 'UI_ERROR_MESSAGE', 'UI_INFO_MESSAGE', 'MAIL_SHOW', 'MAIL_CLOSED', 'ITEM_TEXT_BEGIN', 'ITEM_TEXT_READY', 'ITEM_TEXT_CLOSED', 'BARBER_SHOP_OPEN', "
           "'GUILDBANKFRAME_OPENED', 'CURSOR_UPDATE', 'UNIT_SPELLCAST_START', 'UNIT_SPELLCAST_SENT', 'UPDATE_WORLD_STATES' }) do ThingFrame:RegisterEvent(event) end "
           "ThingFrame:SetScript('OnEvent', function(self, event, ...) local line = event for index = 1, select('#', ...) do line = line .. ' ' .. tostring((select(index, ...))) end "
           "ThingLines[#ThingLines + 1] = line end)");
}

static void Drain() {
    TraceLines("ThingLines");
}

static void AskTooltip() {
    RunLua("local function add(text) ThingLines[#ThingLines + 1] = (tostring(text):gsub('|', '!'):gsub('\\n', '/')) end "
           "add('tooltip ' .. (GameTooltip:IsShown() and 'shown' or 'hidden') .. ', ' .. GameTooltip:NumLines() .. ' lines') "
           "for index = 1, GameTooltip:NumLines() do local left = _G['GameTooltipTextLeft' .. index] local r, g, b = left:GetTextColor() "
           "add('  ' .. tostring(left:GetText()) .. string.format(' %.2f %.2f %.2f', r, g, b)) end");
    Drain();
}

static void PointAt(float x, float y) {
    EVENT_DATA_MOUSE data = {};
    data.mode = MOUSE_MODE_NORMAL;
    data.button = MOUSE_BUTTON_NONE;
    data.x = x;
    data.y = y;
    data.time = ClockNow();
    EventQueuePost(nullptr, EVENT_ID_MOUSEMOVE, &data, sizeof(data));
}

static bool PointsAtWorld() {
    return CSimpleTop::GetInstance()->m_mouseFocus == CGWorldFrame::GetActive();
}

static void MouseTo(uint64_t guid, float up) {
    CGObject_C* object = Object(guid);
    CGWorldFrame* frame = CGWorldFrame::GetActive();

    if (!object || !frame) {
        Check(false, "the thing the mouse goes to is there");
        return;
    }

    C3Vector place = object->GetPosition();
    place.z += up;
    C3Vector screen(0.0f, 0.0f, 0.0f);
    uint32_t bounds = 0;
    Trace("  on the screen %d", frame->GetScreenCoordinates(place, &screen, &bounds));
    float x;
    float y;
    DDCToNDC(screen.x, screen.y, &x, &y);
    PointAt(x, y);
}

static void Click(MOUSEBUTTON button) {
    if (CGWorldFrame* frame = CGWorldFrame::GetActive()) {
        frame->SetupDefaultAction();
        frame->PerformDefaultAction(button);
    }
}

static void Meet(Script& script, const char* name, const Thing& thing, float up) {
    script.After(100, name, [&thing, up] { MouseTo(thing.guid, up); });
    script.After(300, "the mouse is over it", [] {
        Check(PointsAtWorld(), "no window is under the mouse");
        Trace("  the thing under the mouse %016llX", static_cast<unsigned long long>(CGWorldFrame::GetActive()->m_trackedGuid.m_guid));
        AskTooltip();
    });
    script.After(50, "a left click", [] { Click(MOUSE_BUTTON_LEFT); });
    script.After(200, "a right click", [] {
        Drain();
        Click(MOUSE_BUTTON_RIGHT);
    });
    script.After(300, "after the clicks", [] {
        Drain();
        RunLua("CloseLoot() CloseMail() CloseItemText() CloseGuildBankFrame() SpellStopTargeting() SpellStopCasting() ClearCursor()");
    });
    script.After(200, "its windows are closed", Drain);
}

// Every one under the mouse and clicked with the right button, by the functions the mouse calls.
static void MeetAll(Script& script, const char* when) {
    script.After(50, "the mouse goes to the sky", [] { PointAt(0.5f, 0.9f); });
    script.After(100, "it is there", [] { Check(PointsAtWorld(), "no window is under the mouse"); });

    for (const Kind& kind : KINDS) {
        const uint32_t type = kind.type;
        script.After(20, when, [type] {
            Trace("  %s", s_things[type].name.c_str());
            CGWorldFrame::GetActive()->HandleSpriteTrack(WOWGUID{ s_things[type].guid });
            AskTooltip();
            CGWorldFrame::GetActive()->HandleSpriteTrack(WOWGUID());

            if (CGObject_C* object = Object(s_things[type].guid)) {
                object->OnRightClick();
            }
        });
        script.After(100, "after the click", [] {
            Drain();
            RunLua("CloseLoot() CloseMail() CloseItemText() CloseGuildBankFrame() SpellStopTargeting() SpellStopCasting() ClearCursor()");
        });
    }

    script.After(200, "all the windows are closed", Drain);
}

// ---- The changes the server tells

static void SetState(Thing& thing, uint8_t state) {
    thing.Set(F_GAMEOBJECT_BYTES_1, (thing.Get(F_GAMEOBJECT_BYTES_1) & 0xFFFFFF00u) | state);
}

static void ChangeStates(uint8_t state) {
    Update update;

    for (const Kind& kind : KINDS) {
        SetState(s_things[kind.type], state);
        update.Values(s_things[kind.type], { F_GAMEOBJECT_BYTES_1 });
    }

    SetState(s_ship, state);
    update.Values(s_ship, { F_GAMEOBJECT_BYTES_1 }).Send();
}

static void ChangeFlags(uint32_t flags) {
    Update update;

    for (const Kind& kind : KINDS) {
        update.Values(s_things[kind.type].guid, { { F_GAMEOBJECT_FLAGS, s_things[kind.type].Get(F_GAMEOBJECT_FLAGS) | flags } });
    }

    update.Send();
}

static void ChangeDynamic(uint32_t value) {
    Update update;

    for (const Kind& kind : KINDS) {
        update.Values(s_things[kind.type].guid, { { F_GAMEOBJECT_DYNAMIC, value } });
    }

    update.Send();
}

static void Change(Thing& thing, uint16_t field, uint32_t value) {
    thing.Set(field, value);
    Update().Values(thing, { field }).Send();
}

static void SendCustom(uint32_t animation) {
    for (const Kind& kind : KINDS) {
        Out().U64(s_things[kind.type].guid).U32(animation).Send(SMSG_GAME_OBJECT_CUSTOM_ANIM);
    }
}

static void TellPlace() {
    const Place& place = g_server.player.place;
    Out out;
    out.Packed(g_server.player.guid).U32(s_counter++);
    out.U32(place.transport ? MOVEMENTFLAG_ONTRANSPORT : 0).U16(0).U32(ClockNow()).F32(place.x).F32(place.y).F32(place.z).F32(place.facing);

    if (place.transport) {
        out.Packed(place.transport).F32(place.tx).F32(place.ty).F32(place.tz).F32(place.tfacing).U32(ClockNow()).U8(static_cast<uint8_t>(place.seat));
    }

    out.U32(0).Send(MSG_MOVE_TELEPORT_ACK);
}

// The server moves the character: MSG_MOVE_TELEPORT_ACK, which the character answers.
static void Teleport(float x, float y, float z, float facing) {
    Thing& self = g_server.player;
    self.place = Place();
    self.place.x = x;
    self.place.y = y;
    self.place.z = z;
    self.place.facing = facing;
    TellPlace();
}

static void TeleportBack() {
    Teleport(PLACE[0], PLACE[1], PLACE[2], PLACE[3]);
}

static void TeleportOn(const Thing& transport, float up) {
    if (CGObject_C* object = Object(transport.guid)) {
        const C3Vector at = object->GetPosition();
        Place& place = g_server.player.place;
        place = Place();
        place.x = at.x;
        place.y = at.y;
        place.z = at.z + up;
        place.facing = PLACE[3];
        place.transport = transport.guid;
        place.tz = up;
        TellPlace();
    } else {
        Check(false, "the transport is there to stand on");
    }
}

static void Run(bool on) {
    Check(CGGameUI::CanPerformAction(UI_ACTION::UI_ACTION_MOVEMENT), "the character may move");
    CGInputControl::GetActive()->ToggleControlBit(INPUT_MOVE_PLAYER_FORWARD_KEY, on, ClockNow(), 0);
}

// How much of the world stands in the box of a game object, with the objects and without them.
static void TraceFacets(const char* what, const Thing& thing) {
    CGObject_C* object = Object(thing.guid);

    if (!object) {
        return;
    }

    static World::FacetData s_facets;
    uint32_t counts[3] = {};
    const uint32_t masks[3] = { WORLD_QUERY_COLLISION_MASK, WORLD_QUERY_OBJECT_COLLISION, WORLD_QUERY_OBJECT_COLLISION | WORLD_QUERY_IGNORE_DOORS };

    for (uint32_t i = 0; i < 3; i++) {
        const C3Vector at = object->GetPosition();
        CAaBox box;
        box.b = C3Vector(at.x - 2.0f, at.y - 2.0f, at.z + 0.2f);
        box.t = C3Vector(at.x + 2.0f, at.y + 2.0f, at.z + 3.0f);
        counts[i] = World::GetFacets(&box, &s_facets, masks[i], nullptr) ? s_facets.facets.Count() : 0;
    }

    Trace("  %s: %u facets, %u of objects, %u without doors", what, counts[0], counts[1], counts[2]);
}

// ---- The steps

static void StepsArrival(Script& script) {
    script.After(500, "one of each type, and the server says nothing of their entries yet", [] {
        MakeThings();
        MakeTransports();

        for (const auto& [entry, known] : g_server.gameObjects) {
            g_server.gameObjectsKeptBack.insert(entry);
        }

        CreateThings();
    });
    Align(script);
    script.After(0, "the client does not know what they are", [] {
        CheckEntities("before the records");
        LookThings();
        Update().OutOfRange({ s_earlyChest.guid, s_earlyGate.guid }).Send();
    });
    script.After(300, "two went, one of them came back, still without its record", [] {
        Update().Create(s_earlyChest).Send();
        SendDestroy(s_earlyGate.guid, false);
    });
    script.After(300, "the server tells the records", [] {
        LookEarly();

        for (uint32_t entry : g_server.gameObjectsKeptBack) {
            ServerTellGameObject(entry);
        }

        g_server.gameObjectsKeptBack.clear();
        Update().Create(s_earlyGate).Send();
    });
    script.After(500, "what rides the lift", [] { CreateRiders(s_firstRiders); });
    // From here every file is read: they all leave and come back at a time that is the same in every run.
    Align(script);
    script.After(100, "they all leave", [] {
        LookThings();
        LookEarly();
        LookRiders(s_firstRiders);
        Update().OutOfRange(AllGuids()).Send();
    });
    script.After(700, "none is there", [] {
        LookThings();
        LookEarly();
        LookRiders(s_firstRiders);
        TraceOutOfRange(ID_GAMEOBJECT);
        CheckEntities("with all of them out of range");
        CreateThings();
        ForgetTransportTime();
    });
    script.After(300, "they are back, then what rides the lift, others first", [] {
        CreateRiders(s_riders);
        CreateRiders(s_firstRiders);
    });
    script.After(1500, "everything is there", [] {
        LookThings();
        LookEarly();
        LookRiders(s_firstRiders);
        LookRiders();
        CheckEntities("with one of each");
        Drain();
    });
}

static void StepsUse(Script& script) {
    Meet(script, "the mouse goes over the chest", s_things[TYPE_CHEST], 0.3f);
    Meet(script, "the mouse goes over the mail box", s_things[TYPE_MAILBOX], 0.8f);
    Meet(script, "the mouse goes over the chair", s_things[TYPE_CHAIR], 0.3f);
    Meet(script, "the mouse goes over the lever", s_things[TYPE_BUTTON], 0.3f);
    Meet(script, "the mouse goes over the door", s_things[TYPE_DOOR], 1.0f);
    MeetAll(script, "it comes under the mouse and is clicked");

    script.After(100, "the character learns to pick herbs and looks for them", [] {
        Update().Values(g_server.player.guid, { { F_PLAYER_TRACK_RESOURCES, 2 }, { F_UNIT_POWER1, 90000 }, { F_UNIT_MAXPOWER1, 90000 } }).Send();
        Out().U32(SPELL_HERBS).U16(0).Send(SMSG_LEARNED_SPELL);
    });
    script.After(500, "what can be picked sparkles", [] {
        Look("the chest", s_things[TYPE_CHEST].guid);
        Look("the fish", s_things[TYPE_FISHINGHOLE].guid);
    });
    Meet(script, "the mouse goes over the chest that can be picked", s_things[TYPE_CHEST], 0.3f);
    script.After(100, "the server opens the loot of the chest", [] {
        if (Player player = ClntObjMgrGetActivePlayerObj()) {
            Players::OnLootGameObject(player, WOWGUID{ s_things[TYPE_CHEST].guid });
        }

        Change(s_things[TYPE_CHEST], F_GAMEOBJECT_BYTES_1, TYPE_CHEST << 8 | 0xFF000000u);
        Out().U64(s_things[TYPE_CHEST].guid).U8(1).U32(250).U8(0).Send(SMSG_LOOT_RESPONSE);
    });
    script.After(500, "the loot is open", [] {
        Drain();
        Look("the chest", s_things[TYPE_CHEST].guid);
        RunLua("CloseLoot()");
    });
    script.After(300, "the character closes it: the chest is shown closed", [] {
        Drain();
        Look("the chest", s_things[TYPE_CHEST].guid);
        Out().U64(s_things[TYPE_CHEST].guid).Send(SMSG_GAME_OBJECT_RESET_STATE);
    });
    script.After(1500, "the server shows it as it is", [] {
        Look("the chest", s_things[TYPE_CHEST].guid);
        Update().Values(g_server.player.guid, { { F_PLAYER_TRACK_RESOURCES, 0 } }).Send();
    });
    script.After(300, "nothing is looked for any more", [] {
        Look("the chest", s_things[TYPE_CHEST].guid);
        Change(s_things[TYPE_CHEST], F_GAMEOBJECT_BYTES_1, 1 | TYPE_CHEST << 8 | 0xFF000000u);
        Out().U64(s_things[TYPE_TEXT].guid).Send(SMSG_PAGE_TEXT);
    });
    script.After(300, "the server shows the book", [] {
        Drain();
        Look("the book", s_things[TYPE_TEXT].guid);
        RunLua("CloseItemText()");
    });

    for (uint32_t type : { static_cast<uint32_t>(TYPE_MAILBOX), static_cast<uint32_t>(TYPE_QUESTGIVER), static_cast<uint32_t>(TYPE_TEXT), static_cast<uint32_t>(TYPE_GUILD_BANK), static_cast<uint32_t>(TYPE_GENERIC) }) {
        script.After(200, "the character begins with it", [type] { CGGameUI::SetInteractTarget(WOWGUID{ s_things[type].guid }); });
        script.After(300, "it shows it", [type] {
            Look(s_things[type].name.c_str(), s_things[type].guid);
            CGGameUI::SetInteractTarget(WOWGUID());
        });
        script.After(300, "the character is done with it", [type] {
            Look(s_things[type].name.c_str(), s_things[type].guid);
            Drain();
        });
    }

    // ---- The rules of who may use what.
    script.After(100, "the character sits on the chair", [] {
        Teleport(s_things[TYPE_CHAIR].place.x, s_things[TYPE_CHAIR].place.y, PLACE[2], PLACE[3]);
        Update().Values(g_server.player.guid, { { static_cast<uint16_t>(F_UNIT_BYTES_1), 5 } }).Send();
    });
    script.After(500, "it cannot sit there again", [] {
        Look("the chair", s_things[TYPE_CHAIR].guid);
        Look("the barber chair", s_things[TYPE_BARBER_CHAIR].guid);
        Update().Values(g_server.player.guid, { { static_cast<uint16_t>(F_UNIT_BYTES_1), 0 } }).Send();
        TeleportBack();
    });
    script.After(500, "the character fishes", [] {
        Update().Values(g_server.player.guid, { { static_cast<uint16_t>(F_UNIT_CHANNEL_OBJECT), static_cast<uint32_t>(s_things[TYPE_FISHINGNODE].guid) },
            { static_cast<uint16_t>(F_UNIT_CHANNEL_OBJECT + 1), static_cast<uint32_t>(s_things[TYPE_FISHINGNODE].guid >> 32) }, { F_UNIT_CHANNEL_SPELL, SPELL_FISHING } }).Send();
    });
    script.After(700, "its bobber", [] {
        Look("the bobber", s_things[TYPE_FISHINGNODE].guid);
        Trace("  a line %d", Units::Effects(ClntObjMgrGetActivePlayerObj()).m_fishingLineEffect ? 1 : 0);

        if (CGObject_C* object = Object(s_things[TYPE_FISHINGNODE].guid)) {
            object->OnRightClick();
        }

        Out().U64(s_things[TYPE_FISHINGNODE].guid).U32(0).Send(SMSG_GAME_OBJECT_CUSTOM_ANIM);
    });
    script.After(300, "a fish bites, and the character stops", [] {
        Look("the bobber", s_things[TYPE_FISHINGNODE].guid);
        Update().Values(g_server.player.guid, { { static_cast<uint16_t>(F_UNIT_CHANNEL_OBJECT), 0 }, { static_cast<uint16_t>(F_UNIT_CHANNEL_OBJECT + 1), 0 }, { F_UNIT_CHANNEL_SPELL, 0 } }).Send();
        SendDestroy(s_things[TYPE_FISHINGNODE].guid, false);
    });
    script.After(500, "the bobber went", [] {
        Trace("  a line %d", Units::Effects(ClntObjMgrGetActivePlayerObj()).m_fishingLineEffect ? 1 : 0);
        Update().Create(s_things[TYPE_FISHINGNODE], true).Values(g_server.player.guid, { { F_UNIT_FLAGS, 0x8 | 0x80000 } }).Send();
    });
    MeetAll(script, "in a fight");
    script.After(100, "the fight is over, and the character is far", [] {
        Update().Values(g_server.player.guid, { { F_UNIT_FLAGS, 0x8 } }).Send();
        Teleport(PLACE[0] - 40.0f * std::cos(PLACE[3]), PLACE[1] - 40.0f * std::sin(PLACE[3]), PLACE[2] + 1.0f, PLACE[3]);
    });
    script.After(700, "from there", LookThings);
    MeetAll(script, "from too far");
    script.After(100, "the character comes back", TeleportBack);
}

static void StepsChanges(Script& script) {
    script.After(500, "all open", [] { ChangeStates(0); });
    script.After(150, "while they open", [] {
        LookThings();
        ChangeFlags(CGGameObjectData::FLAG_KEEP_ANIMATION_TIME);
    });
    script.After(200, "their animation is held", [] {
        LookThings();
        ChangeFlags(0);
    });
    script.After(200, "it goes on, and they are told to close before they are open", [] { ChangeStates(1); });
    script.After(300, "while they close", LookThings);
    script.After(4000, "closed", [] {
        LookThings();
        ChangeStates(2);
    });
    script.After(300, "while they are destroyed", LookThings);
    script.After(4000, "destroyed", [] {
        LookThings();
        ChangeStates(1);
    });
    script.After(4000, "rebuilt", [] {
        LookThings();
        ChangeDynamic(0x40000000u | CGGameObjectData::DYNFLAG_PASSIVE_HIGHLIGHT | CGGameObjectData::DYNFLAG_UNKNOWN_0);
    });
    script.After(300, "in the middle of their way, and they sparkle", [] {
        LookThings();
        ChangeDynamic(0xFFFF0000u | CGGameObjectData::DYNFLAG_INTERACTION_DISABLED);
    });
    script.After(300, "nobody may use them", [] {
        LookThings();
        ChangeDynamic(0xFFFF0000u);
    });

    for (uint32_t animation = 0; animation < 4; animation++) {
        script.After(200, "an animation of their own", [animation] { SendCustom(animation); });
        script.After(150, "while it plays", LookThings);
    }

    script.After(3000, "it is over", [] {
        LookThings();

        for (int32_t index = 0; index < 3 && index < g_gameObjectArtKitDB.GetNumRecords(); index++) {
            Thing& thing = s_things[index == 0 ? TYPE_CAPTUREPOINT : index == 1 ? TYPE_GENERIC : TYPE_FLAGSTAND];
            const uint32_t kit = static_cast<uint32_t>(g_gameObjectArtKitDB.GetRecordByIndex(g_gameObjectArtKitDB.GetNumRecords() - 1 - index)->m_id) & 0xFF;
            Change(thing, F_GAMEOBJECT_BYTES_1, (thing.Get(F_GAMEOBJECT_BYTES_1) & 0xFF00FFFFu) | kit << 16);
        }

        s_things[TYPE_CHEST].SetFloat(F_SCALE, 2.0f);
        Update().Values(s_things[TYPE_CHEST], { F_SCALE }).Send();
    });
    script.After(3000, "three have other looks, the chest grew", [] {
        Look("the flag", s_things[TYPE_CAPTUREPOINT].guid);
        Look("the barrel", s_things[TYPE_GENERIC].guid);
        Look("the flag stand", s_things[TYPE_FLAGSTAND].guid);
        Look("the chest", s_things[TYPE_CHEST].guid);
        s_things[TYPE_CHEST].SetFloat(F_SCALE, 1.0f);
        Update().Values(s_things[TYPE_CHEST], { F_SCALE }).Send();
    });

    // ---- The states of a building, in the flags of its object: intact, damaged, destroyed, being rebuilt.
    for (uint32_t state : { 1u, 2u, 3u, 0u }) {
        script.After(100, "the building changes", [state] {
            Out hit;
            hit.Packed(s_things[TYPE_DESTRUCTIBLE_BUILDING].guid).Packed(s_riders.rider.guid).Packed(g_server.player.guid).U32(state == 3 ? 0xFFFFFF00u : 1500 * (state + 1)).U32(SPELL_HERBS);
            hit.Send(SMSG_DESTRUCTIBLE_BUILDING_DAMAGE);
            Change(s_things[TYPE_DESTRUCTIBLE_BUILDING], F_GAMEOBJECT_FLAGS, state << CGGameObjectData::DESTRUCTIBLE_STATE_SHIFT | (state & 1) << CGGameObjectData::DESTRUCTIBLE_DATA_SHIFT);
        });
        script.After(400, "while it changes", [] { Look("the building", s_things[TYPE_DESTRUCTIBLE_BUILDING].guid); });
        script.After(3000, "it changed", [] { Look("the building", s_things[TYPE_DESTRUCTIBLE_BUILDING].guid); });
    }

    // ---- A door in the way.
    script.After(100, "the character runs against the closed door", [] {
        TraceFacets("the closed door", s_things[TYPE_DOOR]);
        Run(true);
    });
    script.After(1500, "it is stopped", [] {
        LookPlace("the character", g_server.player.guid);
        Run(false);
        SetState(s_things[TYPE_DOOR], 0);
        Update().Values(s_things[TYPE_DOOR], { F_GAMEOBJECT_BYTES_1 }).Send();
        TeleportBack();
    });
    script.After(2000, "the character runs through the open door", [] {
        TraceFacets("the open door", s_things[TYPE_DOOR]);
        Run(true);
    });
    script.After(1500, "it is on the other side", [] {
        LookPlace("the character", g_server.player.guid);
        Run(false);
        TraceFacets("the chest", s_things[TYPE_CHEST]);
        TraceFacets("the mail box", s_things[TYPE_MAILBOX]);
        TeleportBack();
    });
}

static void StepsRide(Script& script) {
    script.After(500, "the character is put on the lift", [] { TeleportOn(s_lift, 0.5f); });

    for (uint32_t i = 0; i < 16; i++) {
        script.After(250, "the lift goes its way", [] { LookRiders(); });
    }

    script.After(100, "somebody opens the gate", [] { Change(s_things[TYPE_TRANSPORT], F_GAMEOBJECT_BYTES_1, TYPE_TRANSPORT << 8 | 0xFF000000u); });

    for (uint32_t i = 0; i < 6; i++) {
        script.After(400, "the gate moves", [] { LookPlace("the gate", s_things[TYPE_TRANSPORT].guid); });
    }

    script.After(100, "it closes on its way", [] { Change(s_things[TYPE_TRANSPORT], F_GAMEOBJECT_BYTES_1, 1 | TYPE_TRANSPORT << 8 | 0xFF000000u); });

    for (uint32_t i = 0; i < 6; i++) {
        script.After(400, "the gate comes back", [] { LookPlace("the gate", s_things[TYPE_TRANSPORT].guid); });
    }

    script.After(100, "the lift goes out of range under all of them", [] { Update().OutOfRange({ s_lift.guid }).Send(); });
    script.After(500, "without the lift", [] {
        LookRiders();
        Update().Create(s_lift).Send();
    });
    script.After(1000, "the lift is back", [] {
        LookRiders();
        SendDestroy(s_lift.guid, false);
    });
    script.After(500, "the lift is destroyed under them", [] {
        LookRiders();
        Update().Create(s_lift, true).Send();
        TeleportBack();
    });

    // ---- The ship.
    script.After(500, "the character is put on the ship", [] { TeleportOn(s_ship, 12.0f); });
    Align(script);

    for (uint32_t i = 0; i < 12; i++) {
        script.After(500, "the ship goes its way", [] { LookRiders(); });
    }

    script.After(100, "the server tells the ship to stop", [] { Change(s_ship, F_GAMEOBJECT_DYNAMIC, 0x80000000u | CGGameObjectData::DYNFLAG_STOP_AT_CURRENT_LOCATION); });
    script.After(500, "the ship", [] {
        Look("the ship", s_ship.guid);
        SetState(s_ship, 0);
        Update().Values(s_ship, { F_GAMEOBJECT_BYTES_1 }).Send();
    });
    script.After(1500, "the ship was told to go", [] {
        LookRiders();
        CheckEntities("on the ship");
        LinkTraceWithoutBytes(CMSG_TIME_SYNC_RESPONSE);
        LinkTraceWithoutBytes(MSG_MOVE_FALL_LAND);
        LinkTraceWithoutBytes(MSG_MOVE_HEARTBEAT);

        // The server moves the character to another map with its ship: SMSG_TRANSFER_PENDING names the ship.
        g_server.inRange.clear();
        ServerForgetAuras();
        g_server.mapId = 1;
        Place& place = g_server.player.place;
        place = Place();
        place.x = OTHER_PLACE[0];
        place.y = OTHER_PLACE[1];
        place.z = OTHER_PLACE[2];
        place.facing = OTHER_PLACE[3];
        Out().U32(1).U32(FIRST_ENTRY + 101).U32(0).Send(SMSG_TRANSFER_PENDING);
        Out().U32(1).F32(place.x).F32(place.y).F32(place.z).F32(place.facing).Send(SMSG_NEW_WORLD);
    });
}

static bool Present() {
    return InWorld() && HasObject(g_server.player.guid);
}

static void SceneGameObjects(Script& script) {
    BuildPlayer(0, 1519, PLACE[0], PLACE[1], PLACE[2], PLACE[3]);
    StepsEnterWorld(script);
    script.After(1000, "the scene listens", Listen);
    StepsArrival(script);
    StepsUse(script);
    StepsChanges(script);
    StepsRide(script);

    script.When("the character is on the other map", [] { return Present() && MapOfManager() == 1; }, 300000, [] {
        CheckEntities("on the other map");

        for (uint64_t guid : AllGuids()) {
            Check(!HasObject(guid) && !InLazyList(guid), "nothing of the first map came along");
        }

        // A few of them beside the character, there.
        for (const auto& [type, ahead, left] : { std::tuple<uint32_t, float, float>{ TYPE_CHEST, 4.0f, 1.0f }, { TYPE_DOOR, 6.0f, -2.0f }, { TYPE_CAPTUREPOINT, -3.0f, 3.0f }, { TYPE_CHAIR, -3.0f, -3.0f } }) {
            Place& place = s_things[type].place;
            place.x = OTHER_PLACE[0] + ahead;
            place.y = OTHER_PLACE[1] + left;
            place.z = OTHER_PLACE[2];
        }

        Update().Create(s_things[TYPE_CHEST]).Create(s_things[TYPE_DOOR]).Create(s_things[TYPE_CAPTUREPOINT]).Create(s_things[TYPE_CHAIR]).Send();
    });
    Align(script);
    script.After(500, "four of them there", [] {
        LookThings();

        for (const Thing* thing : { &s_things[TYPE_CHEST], &s_things[TYPE_CHAIR] }) {
            Out().U64(thing->guid).Send(SMSG_GAMEOBJECT_DESPAWN_ANIM);
            SendDestroy(thing->guid, false);
        }
    });
    script.After(150, "two are destroyed with an animation of their end", [] {
        Look("the chest", s_things[TYPE_CHEST].guid);
        Look("the chair", s_things[TYPE_CHAIR].guid);
    });
    script.After(4000, "it is over", [] {
        Look("the chest", s_things[TYPE_CHEST].guid);
        CheckEntities("before the character leaves");
        Drain();
    });
    StepsLogout(script);
    script.After(500, "the character comes back", [] {
        CheckNothingLeft();
        RunLua("SelectCharacter(1) EnterWorld()");
    });
    script.When("the character is in the world", Present, 300000, [] {
        Listen();
        Update().Create(s_things[TYPE_CHEST]).Create(s_things[TYPE_DOOR]).Create(s_things[TYPE_CAPTUREPOINT]).Create(s_things[TYPE_CHAIR]).Send();
    });
    Align(script);
    script.After(500, "they are there again", [] {
        LookThings();
        CheckEntities("in the world again");
        Drain();
    });
    StepsLogout(script);
    script.After(300, "nothing is left", CheckNothingLeft);
    StepsQuit(script);
}

static SceneEntry s_gameObjects("gameobjects", "game objects of every type: told late, under the mouse, used, changed, in the way, out of range and back, a lift and a ship with riders", SceneGameObjects);
