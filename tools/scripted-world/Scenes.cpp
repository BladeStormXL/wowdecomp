#include "tools/scripted-world/ScriptedWorld.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "engine/models/M2Model.h"
#include "engine/models/M2Scene.h"
#include "engine/models/M2Shared.h"
#include "engine/models/ModelFilePrograms.h"
#include "engine/models/data/ModelData.h"

#include "game/entities/manager/CClientObjCreate.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/objects/Types.h"
#include "game/entities/units/AuraData.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit_C.h"
#include "game/network/Types.h"
#include "game/world/World.h"
#include "tools/scripted-world/Fields.h"

// The scenes. Each one is a list of steps, played one after the other; what a step sends in one go reaches the client
// in one poll of its connection.

// Where the scenes take place: two maps of the stock data, in the middle of a city each.
static const struct {
    uint32_t map;
    uint32_t zone;
    float x, y, z, facing;
} OTHER_CITY = { 1, 1637, 1629.36f, -4373.39f, 31.26f, 3.5f };

static struct {
    uint32_t map;
    uint32_t zone;
    float x, y, z, facing;
} CITY = { 0, 1519, -8833.38f, 628.63f, 94.01f, 0.6f };

// Compares what the client holds with what the server sent (further down).
static void CheckWorld(const char* when, const std::vector<const Thing*>& things, bool places);
static std::vector<const Thing*> Own();

// ---- Scene 1: enter a map as a level 80 character with full equipment and bags, stay, leave.

/// "-looks <display>,<display>...": the creatures that stand beside the character of scene 1.
static ArgumentEntry s_looksArgument("looks");
static std::vector<Thing> s_looks;

/// In a row on the left of the character, turned as it is.
static void MakeLooks() {
    constexpr float APART = 2.0f;
    s_looks.clear();

    for (const char* text = Option("looks", ""); *text;) {
        char* end = nullptr;
        const uint32_t display = strtoul(text, &end, 10);
        text = *end ? end + 1 : end;

        if (!display) {
            continue;
        }

        const uint32_t number = static_cast<uint32_t>(s_looks.size());
        const float side = APART * static_cast<float>(number + 1);
        const uint32_t entry = 940000 + number;
        g_server.creatures[entry] = { "Scripted Look", "", 7, display };
        s_looks.push_back(MakeUnit(entry, 500 + number, "Scripted Look", CITY.x - side * sinf(CITY.facing), CITY.y + side * cosf(CITY.facing), CITY.z, CITY.facing));
    }
}

/// How many of the lines around a model hit it, as the mouse asks, and how many of its batches are given to the maps of the sun.
static void TraceSeen(const Thing& thing, CM2Model& model) {
    constexpr int32_t STEPS = 4;
    CM2Scene& scene = *World::s_m2Scene;
    const C3Vector place(model.m_matrixF4.d0, model.m_matrixF4.d1, model.m_matrixF4.d2);
    const float step = std::max(model.m_shared->Model().radius, 0.5f) / static_cast<float>(STEPS);
    uint32_t lines = 0;
    uint32_t hits = 0;

    for (int32_t x = -STEPS; x <= STEPS; x++) {
        for (int32_t y = -STEPS; y <= STEPS; y++) {
            for (int32_t z = -STEPS; z <= STEPS; z++) {
                scene.BeginHitTest();
                model.AddToHitList(CM2Model::HIT_TEST_RENDER, 0, &model);
                float at = 1.0f;
                const C3Vector end((place.x + step * static_cast<float>(x)) * 2.0f, (place.y + step * static_cast<float>(y)) * 2.0f, (place.z + step * static_cast<float>(z)) * 2.0f);
                hits += scene.EndHitTest(C3Vector(0.0f, 0.0f, 0.0f), end, at, 0) == &model;
                lines++;
            }
        }
    }

    std::array<CModelBatch, 1024> room;
    CModelBatchList untextured = { room.data(), 0, room.size() / 2 };
    CModelBatchList textured = { room.data() + room.size() / 2, 0, room.size() / 2 };
    model.GatherModelBatchesShadowMap(untextured, textured);
    Trace("%s: %u of %u lines hit it, %u batches cast a shadow (with what it carries)", thing.name.c_str(), hits, lines, untextured.m_count + textured.m_count);
}

/// Which programs draw the model of a thing, by batches.
static void TraceDrawing(const Thing& thing) {
    CGUnit_C* const unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(WOWGUID{ thing.guid }, TYPE_UNIT, __FILE__, __LINE__));
    CM2Model* const model = unit ? unit->GetObjectModel() : nullptr;

    if (!model || !model->m_shared || !model->IsLoaded(0, 0)) {
        Trace("%s: no model yet", thing.name.c_str());
        return;
    }

    const ModelFilePrograms::Drawable drawable = ModelFilePrograms::FindDrawable(*World::s_m2Scene, *model);
    Trace("%s: %s, %u batches: %u by the programs of the player's files, %u by those of the game", thing.name.c_str(), model->m_shared->m_fileName, drawable.batches, drawable.byFilePrograms, drawable.byGamePrograms);
    if (!s_looks.empty()) {
        TraceSeen(thing, *model);
    }
}

static void Scene1(Script& script) {
    sscanf(Option("spot", ""), "%f,%f,%f", &CITY.x, &CITY.y, &CITY.z);
    BuildPlayer(CITY.map, CITY.zone, CITY.x, CITY.y, CITY.z, CITY.facing);
    MakeLooks();
    StepsEnterWorld(script);

    if (!s_looks.empty()) {
        script.After(500, "the creatures of the looks arrive", [] {
            Update update;

            for (const Thing& look : s_looks) {
                update.Create(look);
            }

            update.Send();
        });
    }

    script.After(1000, "the character has its equipment and its bags", [] {
        uint32_t present = 0;

        for (const Thing& item : g_server.carried) {
            present += HasObject(item.guid) ? 1 : 0;
        }

        // 19 pieces worn (18 with "-helm 0"), 4 bags with 3 items each, 5 items in the backpack.
        const uint32_t expected = strcmp(Option("helm", "1"), "0") != 0 ? 40 : 39;
        Check(g_server.carried.size() == expected, "the server made %u carried items, of %u", static_cast<uint32_t>(g_server.carried.size()), expected);
        Check(present == g_server.carried.size(), "%u of %u carried items are in the client", present, static_cast<uint32_t>(g_server.carried.size()));
        Check(Entities() == ObjectsInManager(), "as many entities (%u) as objects (%u)", Entities(), ObjectsInManager());
        CheckWorld("after the login", Own(), true);
    });
    script.After(atoi(Option("stay", "60000")), "the stay is over", [] {
        Check(InWorld(), "still in the world");
        Trace("objects %u, entities %u", ObjectsInManager(), Entities());
        TraceDrawing(g_server.player);

        for (const Thing& look : s_looks) {
            TraceDrawing(look);
        }

        CheckWorld("at the end", Own(), true);
    });
    StepsLogout(script);
    StepsQuit(script);
}

// ---- The cast of the scenes after the first: made-up people and things with names a reader can follow in the log.

static std::vector<Thing> s_units;
static std::vector<Thing> s_players;

static const char* const s_trades[10] = {
    "Market Guard", "Fruit Seller", "Town Crier", "Stray Cat", "Street Sweeper",
    "Lamp Lighter", "Wandering Bard", "Dock Worker", "Canal Fisher", "Bank Clerk",
};

// A place on a ring around a point: the people of a crowd do not stand in each other.
static void Ring(const float* centre, uint32_t index, float& x, float& y) {
    float angle = static_cast<float>(index) * 0.37f;
    float radius = 4.0f + static_cast<float>(index % 40);
    x = centre[0] + radius * cosf(angle);
    y = centre[1] + radius * sinf(angle);
}

static void MakeCrowd(uint32_t units, uint32_t players, float cx, float cy, float cz) {
    const float centre[2] = { cx, cy };
    s_units.clear();
    s_players.clear();

    for (uint32_t i = 0; i < units; i++) {
        float x, y;
        Ring(centre, i, x, y);
        char name[64];
        snprintf(name, sizeof(name), "%s", s_trades[i % 10]);
        s_units.push_back(MakeUnit(900001 + i % 10, 1000 + i, name, x, y, cz, static_cast<float>(i % 6)));
    }

    for (uint32_t i = 0; i < players; i++) {
        float x, y;
        Ring(centre, units + i, x, y);
        char name[64];
        snprintf(name, sizeof(name), "Visitor%c%c", 'a' + (i / 26) % 26, 'a' + i % 26);
        s_players.push_back(MakePlayer(2000 + i, name, x, y, cz, static_cast<float>(i % 6)));
    }
}

static uint32_t CountPresent(const std::vector<uint64_t>& guids) {
    uint32_t count = 0;

    for (uint64_t guid : guids) {
        count += HasObject(guid) ? 1 : 0;
    }

    return count;
}

static uint32_t CountOutOfRange(const std::vector<uint64_t>& guids) {
    uint32_t count = 0;

    for (uint64_t guid : guids) {
        count += InLazyList(guid) ? 1 : 0;
    }

    return count;
}

// The entities of the client are its objects: those in range and those that wait out of range.
static void CheckEntities(const char* when) {
    Check(Entities() == ObjectsInManager() + ObjectsOutOfRange(), "%s: %u entities for %u objects in range and %u out of range", when, Entities(), ObjectsInManager(), ObjectsOutOfRange());
}

static std::vector<uint64_t> GuidsOf(const std::vector<Thing>& things, size_t from, size_t count) {
    std::vector<uint64_t> guids;

    for (size_t i = from; i < from + count && i < things.size(); i++) {
        guids.push_back(things[i].guid);
    }

    return guids;
}

static std::vector<uint64_t> Join(std::vector<uint64_t> a, const std::vector<uint64_t>& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

static Thing* Carried(uint32_t low) {
    for (Thing& item : g_server.carried) {
        if (item.guid == GuidItem(low)) {
            return &item;
        }
    }

    return nullptr;
}

// ---- What the client holds against what the server sent. That an object is there says little: its fields, its place
// and its auras are read from the client and compared with the server's, and written in the trace.

// The client moves by itself a player or a unit that stands in a wall or on a slope of the map, by some yards, and at
// a moment that depends on when the map around it was loaded. A place is taken as the one the server gave within this
// distance; the moves the scenes send are much longer.
static const float PLACE_SLACK = 6.0f;

// How far the client has an object from where the server put it, on the ground plane: the client finds the height
// itself. 0 for what has no place of its own.
static float PlaceOff(const Thing& thing) {
    float x, y, z;

    if (thing.place.transport || !ClientPlace(thing.guid, x, y, z)) {
        return 0.0f;
    }

    return sqrtf((x - thing.place.x) * (x - thing.place.x) + (y - thing.place.y) * (y - thing.place.y));
}

// The way an object faces is the one the server gave; so is the height of a game object, which the client does not
// put on the ground as it does a unit.
static bool TurnedOrLifted(const Thing& thing) {
    float x, y, z, facing;

    if (thing.place.transport || !ClientPlace(thing.guid, x, y, z) || !ClientFacing(thing.guid, facing)) {
        return false;
    }

    float turn = fabsf(remainderf(facing - thing.place.facing, 6.2831853f));
    return turn > 0.02f || (thing.typeId == ID_GAMEOBJECT && fabsf(z - thing.place.z) > 0.05f);
}

// The place as the trace has it: the same text in every run while the object is where the server put it.
static std::string PlaceText(const Thing& thing) {
    char text[192];
    float off = PlaceOff(thing);

    if (thing.place.transport) {
        return "on a transport";
    }

    if (off <= PLACE_SLACK) {
        snprintf(text, sizeof(text), "where the server put it (%.2f %.2f), %s (%.2f)", thing.place.x, thing.place.y, TurnedOrLifted(thing) ? "NOT turned or lifted as sent" : "turned as sent", thing.place.facing);
    } else {
        snprintf(text, sizeof(text), "%.1f yards from where the server put it (%.2f %.2f)", off, thing.place.x, thing.place.y);
    }

    return text;
}

static std::string AurasText(const std::vector<AuraSlot>& auras);

// One line of what the client has for an object.
static std::string StateOf(const Thing& thing) {
    auto word = [&thing](uint16_t field) {
        uint32_t value = 0xDEADDEAD;
        ClientField(thing.guid, field, value);
        return value;
    };

    char text[1024];
    std::string place = PlaceText(thing);

    if (thing.typeId == ID_UNIT || thing.typeId == ID_PLAYER) {
        std::string auras = AurasText(ClientAuras(thing.guid));
        snprintf(text, sizeof(text), "%s %u: health %u of %u, target %08X%08X, flags %08X, dynamic %X, display %u, bytes1 %08X, channel %u on %08X%08X, auras [%s], health told %u times, model of display %u, %s%s",
            thing.name.c_str(), static_cast<uint32_t>(thing.guid), word(F_UNIT_HEALTH), word(F_UNIT_MAXHEALTH), word(F_UNIT_TARGET + 1), word(F_UNIT_TARGET), word(F_UNIT_FLAGS),
            word(F_UNIT_DYNAMIC_FLAGS), word(F_UNIT_DISPLAYID), word(F_UNIT_BYTES_1), word(F_UNIT_CHANNEL_SPELL), word(F_UNIT_CHANNEL_OBJECT + 1), word(F_UNIT_CHANNEL_OBJECT),
            auras.c_str(), ClientHealthObserved(thing.guid), ClientModelDisplay(thing.guid), place.c_str(), ClientDead(thing.guid) ? ", dead" : "");
    } else if (thing.typeId == ID_GAMEOBJECT) {
        snprintf(text, sizeof(text), "%s %u: bytes1 %08X, dynamic %04X, flags %X, display %u, shown in state %d, %s",
            thing.name.c_str(), static_cast<uint32_t>(thing.guid), word(F_GAMEOBJECT_BYTES_1), word(F_GAMEOBJECT_DYNAMIC) & 0xFFFF, word(F_GAMEOBJECT_FLAGS), word(F_GAMEOBJECT_DISPLAYID),
            ClientDisplayState(thing.guid), place.c_str());
    } else {
        snprintf(text, sizeof(text), "%s %u: entry %u, owner %08X, held by %08X%08X, count %u, durability %u",
            thing.name.c_str(), static_cast<uint32_t>(thing.guid), word(F_ENTRY), word(F_ITEM_OWNER), word(F_ITEM_CONTAINED + 1), word(F_ITEM_CONTAINED), word(F_ITEM_STACK_COUNT), word(F_ITEM_DURABILITY));
    }

    return text;
}

// How many words the fields of an object have, by its kind. For a player, those of a unit: the client holds more for
// its own character than for another, and the scenes send nothing of the rest that they do not also check.
static uint16_t WordsOf(const Thing& thing) {
    switch (thing.typeId) {
        case ID_ITEM:
            return F_ITEM + CGItemData::ITEM_END;

        case ID_CONTAINER:
            return F_CONTAINER + CGContainerData::CONTAINER_END;

        case ID_GAMEOBJECT:
            return F_GAMEOBJECT + CGGameObjectData::GAMEOBJECT_END;

        default:
            return F_PLAYER;
    }
}

// The fields of an object that are not as the server has them; the first one as text. Every word of the object is
// looked at: one the server never sent must be 0, also after the object left and was made again with fewer fields.
static uint32_t FieldsWrong(const Thing& thing, std::string& first) {
    uint32_t wrong = 0;
    uint16_t words = WordsOf(thing);

    if (!thing.fields.empty() && thing.fields.rbegin()->first >= words) {
        words = thing.fields.rbegin()->first + 1;
    }

    for (uint16_t word = 0; word < words; word++) {
        auto found = thing.fields.find(word);

        // Past the fields of a unit only what was sent is looked at.
        if (found == thing.fields.end() && word >= WordsOf(thing)) {
            continue;
        }

        uint32_t has = 0;
        uint32_t sent = found == thing.fields.end() ? 0 : found->second;

        if (!ClientField(thing.guid, word, has)) {
            return 0;
        }

        // The client keeps how far a game object is along its path in the high half of this word.
        if (thing.typeId == ID_GAMEOBJECT && word == F_GAMEOBJECT_DYNAMIC) {
            has &= 0xFFFF;
            sent &= 0xFFFF;
        }

        if (has != sent) {
            if (!wrong && first.empty()) {
                char text[200];
                snprintf(text, sizeof(text), "%s %u, word %u: %s %08X, the client has %08X", thing.name.c_str(), static_cast<uint32_t>(thing.guid), word, found == thing.fields.end() ? "never sent," : "sent", sent, has);
                first = text;
            }

            Log("field: %s %u, word %u: %s %08X, the client has %08X", thing.name.c_str(), static_cast<uint32_t>(thing.guid), word, found == thing.fields.end() ? "never sent," : "sent", sent, has);
            wrong++;
        }
    }

    return wrong;
}

// The auras as the trace has them: the slot, the spell and its stacks, the flags, the level, the caster, the duration.
static std::string AurasText(const std::vector<AuraSlot>& auras) {
    std::string text;

    for (const AuraSlot& aura : auras) {
        char one[96];
        snprintf(one, sizeof(one), "%s%u:%ux%u f%02X l%u c%08X%08X d%u", text.empty() ? "" : ", ", aura.slot, aura.spell, aura.stacks, aura.flags, aura.level,
            static_cast<uint32_t>(aura.caster >> 32), static_cast<uint32_t>(aura.caster), aura.durationMs);
        text += one;
    }

    return text;
}

// The auras the server sent for a unit, as the client must hold them: an aura the unit cast itself names the unit, and
// one without a duration has none.
static std::vector<AuraSlot> AurasSent(const Thing& thing) {
    std::vector<AuraSlot> sent;
    auto found = g_server.auras.find(thing.guid);

    if (found != g_server.auras.end()) {
        for (const auto& slot : found->second) {
            AuraSlot aura = slot.second;

            if (aura.flags & AURA_FLAG_SELF_CAST) {
                aura.caster = thing.guid;
            }

            if (!(aura.flags & AURA_FLAG_HAS_DURATION)) {
                aura.durationMs = 0;
            }

            sent.push_back(aura);
        }
    }

    return sent;
}

static bool AurasWrong(const Thing& thing) {
    if (thing.typeId != ID_UNIT && thing.typeId != ID_PLAYER) {
        return false;
    }

    return AurasText(AurasSent(thing)) != AurasText(ClientAuras(thing.guid));
}

// Compares every one of these objects with the server's, and writes what the client has in the trace: a digest of all
// of them and a few of them in full. `places`: nobody is on the way somewhere, the places are compared too.
static void CheckWorld(const char* when, const std::vector<const Thing*>& things, bool places) {
    uint32_t missing = 0, fields = 0, moved = 0, auras = 0, observers = 0, digest = 2166136261u;
    std::string first;
    size_t every = things.size() > 6 ? things.size() / 6 : 1;

    for (size_t i = 0; i < things.size(); i++) {
        const Thing& thing = *things[i];

        if (!HasObject(thing.guid)) {
            if (!missing && first.empty()) {
                first = thing.name + " " + std::to_string(static_cast<uint32_t>(thing.guid)) + " is not in range";
            }

            missing++;
            continue;
        }

        fields += FieldsWrong(thing, first) ? 1 : 0;
        float off = PlaceOff(thing);
        bool away = places && (off > PLACE_SLACK || TurnedOrLifted(thing));
        bool otherAuras = AurasWrong(thing);
        bool unit = thing.typeId == ID_UNIT || thing.typeId == ID_PLAYER;
        // The client's observers of a field: the tool's own was called once for each message with the health, and
        // the client's own made the model of the display the server sent last.
        uint32_t told = g_server.healthSent.count(thing.guid) ? g_server.healthSent[thing.guid] : 0;
        bool notTold = unit && ClientHealthObserved(thing.guid) != told;
        bool otherModel = unit && ClientModelDisplay(thing.guid) != thing.Get(F_UNIT_DISPLAYID);
        std::string state = StateOf(thing);

        if (otherAuras || (places && off > 0.05f)) {
            Log("%s: %.2f yards from its place, %s", otherAuras ? "other auras" : "moved by the client", off, state.c_str());
        }

        if ((away || otherAuras || notTold || otherModel) && first.empty()) {
            char text[2048];
            snprintf(text, sizeof(text), "%s: %s; the server has it at %.2f %.2f %.2f facing %.2f, with the auras [%s], sent its health %u times and the display %u",
                away ? "not where or not turned as the server put it" : otherAuras ? "not the auras the server sent" : notTold ? "the observer of its health was not called once for each message" : "its model is not of the display sent",
                state.c_str(), thing.place.x, thing.place.y, thing.place.z, thing.place.facing, AurasText(AurasSent(thing)).c_str(), told, thing.Get(F_UNIT_DISPLAYID));
            first = text;
        }

        moved += away ? 1 : 0;
        auras += otherAuras ? 1 : 0;
        observers += notTold || otherModel ? 1 : 0;

        for (char c : state) {
            digest = (digest ^ static_cast<uint8_t>(c)) * 16777619u;
        }

        if (i % every == 0) {
            Trace("  has %s", state.c_str());
        }
    }

    Trace("state %s: %u objects, digest %08X", when, static_cast<uint32_t>(things.size()), digest);
    Check(!missing && !fields && !moved && !auras && !observers, "%s: of %u objects, %u are missing, %u have a field that is not as sent, %u are not where the server put them, %u have other auras, %u were not told to the observers%s%s",
        when, static_cast<uint32_t>(things.size()), missing, fields, moved, auras, observers, first.empty() ? "" : "; first: ", first.c_str());
}

// The character and what it carries.
static std::vector<const Thing*> Own() {
    std::vector<const Thing*> things = { &g_server.player };

    for (const Thing& item : g_server.carried) {
        if (g_server.inRange.count(item.guid)) {
            things.push_back(&item);
        }
    }

    return things;
}

// The people the server believes the client has in range, then the character and what it carries.
static std::vector<const Thing*> People(const std::vector<const Thing*>& more = {}) {
    std::vector<const Thing*> things;

    for (const Thing& unit : s_units) {
        if (g_server.inRange.count(unit.guid)) {
            things.push_back(&unit);
        }
    }

    for (const Thing& player : s_players) {
        if (g_server.inRange.count(player.guid)) {
            things.push_back(&player);
        }
    }

    for (const Thing* thing : more) {
        if (g_server.inRange.count(thing->guid)) {
            things.push_back(thing);
        }
    }

    for (const Thing* thing : Own()) {
        things.push_back(thing);
    }

    return things;
}

// ---- Scene 2: a city. 300 units and players arrive over some seconds; their fields and auras change, they move, go
// out of range, return before the client forgot them or after, die, are destroyed.

static std::vector<uint64_t> s_away;      // out of range, then back in time
static std::vector<uint64_t> s_forgotten; // out of range for longer than the client keeps them

static void Scene2(Script& script) {
    BuildPlayer(CITY.map, CITY.zone, CITY.x, CITY.y, CITY.z, CITY.facing);
    MakeCrowd(200, 100, CITY.x, CITY.y, CITY.z);
    StepsEnterWorld(script);

    // Thirty at a time, one message in two deflated, one creation in three as an object new to the world.
    for (uint32_t wave = 0; wave < 10; wave++) {
        script.After(300, "a wave of 20 units and 10 players arrives", [wave] {
            Update update;

            for (uint32_t i = wave * 20; i < wave * 20 + 20; i++) {
                update.Create(s_units[i], i % 3 == 0);
            }

            for (uint32_t i = wave * 10; i < wave * 10 + 10; i++) {
                update.Create(s_players[i], i % 3 == 0);
            }

            update.Send(wave % 2 == 1);
        });
    }

    script.When("the crowd is there", [] { return CountPresent(GuidsOf(s_units, 0, 200)) + CountPresent(GuidsOf(s_players, 0, 100)) == 300; }, 20000, [] {
        CheckEntities("with the crowd");
        CheckWorld("with the crowd", People(), true);
    });

    // Health, target and flags of 60 units and 30 players, twenty times.
    for (uint32_t round = 0; round < 20; round++) {
        script.After(100, "fields of 90 of them change", [round] {
            Update update;

            for (uint32_t i = 0; i < 60; i++) {
                Thing& unit = s_units[(i * 3 + round) % 200];
                unit.Set(F_UNIT_HEALTH, 12000 - 100 * round - i);
                unit.SetGuid(F_UNIT_TARGET, s_units[(i + round) % 200].guid);
                unit.Set(F_UNIT_FLAGS, round % 2 ? 0x80000 : 0);
                update.Values(unit, { F_UNIT_HEALTH, F_UNIT_TARGET, static_cast<uint16_t>(F_UNIT_TARGET + 1), F_UNIT_FLAGS });
            }

            for (uint32_t i = 0; i < 30; i++) {
                Thing& player = s_players[(i * 3 + round) % 100];
                player.Set(F_UNIT_HEALTH, 20000 - 150 * round - i);
                player.Set(F_UNIT_POWER2, 10 * round);
                update.Values(player, { F_UNIT_HEALTH, F_UNIT_POWER2 });
            }

            update.Send(round % 4 == 3);
        });
    }

    script.After(200, "the client has the fields as they were sent last", [] {
        CheckWorld("after the changes of fields", People(), true);
    });
    script.After(0, "30 units change their display", [] {
        Update update;

        for (uint32_t i = 0; i < 30; i++) {
            Thing& unit = s_units[i * 5];
            unit.Set(F_UNIT_DISPLAYID, CreatureDisplay(200 + i));
            update.Values(unit, { F_UNIT_DISPLAYID });
        }

        update.Send();
    });
    script.After(300, "their models are those of the new displays", [] {
        CheckWorld("after the changes of display", People(), true);
    });
    script.After(0, "50 of them get three auras", [] {
        for (uint32_t i = 0; i < 50; i++) {
            const Thing& unit = i % 2 ? s_players[i] : s_units[i];
            uint8_t flags = AURA_FLAG_EFFECT_0 | AURA_FLAG_CANCELABLE | AURA_FLAG_HAS_DURATION;
            SendAuras(unit.guid, { { 0, 1459, flags, 80, 1, s_players[0].guid, 600000 }, { 1, 1126, flags, 80, 1, s_players[1].guid, 300000 }, { 2, 21562, static_cast<uint8_t>(flags | AURA_FLAG_SELF_CAST), 80, 1, 0, 120000 } }, true);
        }
    });
    script.After(300, "they have the three auras", [] {
        CheckWorld("with three auras on 50", People(), true);
    });
    script.After(200, "an aura ends and another comes on each", [] {
        for (uint32_t i = 0; i < 50; i++) {
            const Thing& unit = i % 2 ? s_players[i] : s_units[i];
            uint8_t flags = AURA_FLAG_EFFECT_0 | AURA_FLAG_HARMFUL | AURA_FLAG_HAS_DURATION;
            SendAuras(unit.guid, { { 1, 0, 0, 0, 0, 0, 0 }, { 3, 589, flags, 80, 3, s_players[2].guid, 18000 } }, false);
        }
    });

    script.After(200, "100 units walk off and 50 players start to run", [] {
        CheckWorld("after an aura ended and another came", People(), true);

        for (uint32_t i = 0; i < 100; i++) {
            Thing& unit = s_units[i * 2];
            float x = unit.place.x + 12.0f;
            float y = unit.place.y - 9.0f;
            SendMonsterMove(unit, unit.place.x, unit.place.y, unit.place.z, x, y, unit.place.z, 3000, 1 + i);
            unit.place.x = x;
            unit.place.y = y;
            // A unit that walked faces the way it went.
            unit.place.facing = atan2f(-9.0f, 12.0f);
        }

        for (uint32_t i = 0; i < 50; i++) {
            const Thing& player = s_players[i * 2];
            SendPlayerMove(MSG_MOVE_START_FORWARD, player, MOVEMENTFLAG_FORWARD, player.place.x, player.place.y, player.place.z, player.place.facing);
        }
    });
    script.After(1000, "the players still run", [] {
        for (uint32_t i = 0; i < 50; i++) {
            Thing& player = s_players[i * 2];
            player.place.x += 7.0f * cosf(player.place.facing);
            player.place.y += 7.0f * sinf(player.place.facing);
            SendPlayerMove(MSG_MOVE_HEARTBEAT, player, MOVEMENTFLAG_FORWARD, player.place.x, player.place.y, player.place.z, player.place.facing);
        }
    });
    script.After(1000, "the players stop", [] {
        for (uint32_t i = 0; i < 50; i++) {
            Thing& player = s_players[i * 2];
            player.place.x += 7.0f * cosf(player.place.facing);
            player.place.y += 7.0f * sinf(player.place.facing);
            SendPlayerMove(MSG_MOVE_STOP, player, 0, player.place.x, player.place.y, player.place.z, player.place.facing);
        }
    });

    script.After(1500, "60 units and 40 players go out of range", [] {
        // The walks took 3 s and the runs ended 1.5 s ago: everybody is where the last message said.
        CheckWorld("after the walks and the runs", People(), true);
        s_away = Join(GuidsOf(s_units, 0, 30), GuidsOf(s_players, 0, 20));
        s_forgotten = Join(GuidsOf(s_units, 30, 30), GuidsOf(s_players, 20, 20));
        Update().OutOfRange(s_away).OutOfRange(s_forgotten).Send();
    });
    script.After(200, "they wait out of range", [] {
        Check(CountOutOfRange(s_away) + CountOutOfRange(s_forgotten) == 100, "%u of 100 wait out of range", CountOutOfRange(s_away) + CountOutOfRange(s_forgotten));
        CheckEntities("with 100 out of range");
    });
    script.After(2000, "30 units and 20 players return while the client still has them", [] {
        Update update;

        for (uint32_t i = 0; i < 30; i++) {
            // The server has no target for them any more and says nothing of it: the client must not keep the old one.
            s_units[i].fields.erase(F_UNIT_TARGET);
            s_units[i].fields.erase(F_UNIT_TARGET + 1);
            update.Create(s_units[i], i % 2 == 0);
        }

        for (uint32_t i = 0; i < 20; i++) {
            update.Create(s_players[i], i % 2 == 0);
        }

        update.Send();
    });
    script.After(200, "they are back", [] {
        Check(CountPresent(s_away) == 50, "%u of 50 are back in range", CountPresent(s_away));
        Check(CountOutOfRange(s_forgotten) == 50, "%u of 50 still wait out of range", CountOutOfRange(s_forgotten));
        CheckEntities("after the return");
        CheckWorld("after the return", People(), true);
    });
    // The client forgets one object out of range for each object of the same kind it makes, once 10 s have passed.
    script.After(9000, "30 new units and 20 new players arrive, more than 10 s after the others left", [] {
        const float centre[2] = { CITY.x, CITY.y };
        Update update;

        for (uint32_t i = 0; i < 50; i++) {
            float x, y;
            Ring(centre, 300 + i, x, y);

            if (i < 30) {
                s_units.push_back(MakeUnit(900001, 5000 + i, "Late Guard", x, y, CITY.z, 0.0f));
                update.Create(s_units.back());
            } else {
                char name[64];
                snprintf(name, sizeof(name), "Latecomer%c", 'a' + i - 30);
                s_players.push_back(MakePlayer(5100 + i, name, x, y, CITY.z, 0.0f));
                update.Create(s_players.back());
            }
        }

        update.Send();
    });
    script.After(200, "the client forgot those that stayed away", [] {
        Check(CountOutOfRange(s_forgotten) == 0 && CountPresent(s_forgotten) == 0, "of the 50 that stayed away, %u wait and %u are in range", CountOutOfRange(s_forgotten), CountPresent(s_forgotten));
        CheckEntities("after the client forgot 50");
    });
    script.After(200, "20 of the forgotten return", [] {
        Update update;

        for (uint32_t i = 30; i < 40; i++) {
            update.Create(s_units[i]);
        }

        for (uint32_t i = 20; i < 30; i++) {
            update.Create(s_players[i]);
        }

        update.Send(true);
    });
    script.After(300, "they are there again", [] {
        Check(CountPresent(Join(GuidsOf(s_units, 30, 10), GuidsOf(s_players, 20, 10))) == 20, "the 20 are in range");
        CheckEntities("after the forgotten returned");
        CheckWorld("after the forgotten returned", People(), true);
    });

    script.After(300, "20 units die", [] {
        Update update;

        for (uint32_t i = 100; i < 120; i++) {
            Thing& unit = s_units[i];
            unit.Set(F_UNIT_HEALTH, 0).Set(F_UNIT_DYNAMIC_FLAGS, UNIT_DYNFLAG_DEAD | UNIT_DYNFLAG_LOOTABLE);
            unit.SetGuid(F_UNIT_TARGET, 0);
            update.Values(unit, { F_UNIT_HEALTH, F_UNIT_DYNAMIC_FLAGS, F_UNIT_TARGET, static_cast<uint16_t>(F_UNIT_TARGET + 1) });
        }

        update.Send();
    });
    script.After(1000, "10 of the dead go, 10 living are destroyed as they die, 30 are destroyed at once", [] {
        uint32_t dead = 0;

        for (uint32_t i = 100; i < 120; i++) {
            dead += ClientDead(s_units[i].guid) ? 1 : 0;
        }

        Check(dead == 20 && !ClientDead(s_units[99].guid), "%u of the 20 that died are dead for the client, and the one before them is %s", dead, ClientDead(s_units[99].guid) ? "dead" : "alive");
        CheckWorld("with 20 dead", People(), true);

        for (uint32_t i = 100; i < 110; i++) {
            SendDestroy(s_units[i].guid, true);
        }

        for (uint32_t i = 120; i < 130; i++) {
            SendDestroy(s_units[i].guid, true);
        }

        for (uint32_t i = 130; i < 150; i++) {
            SendDestroy(s_units[i].guid, false);
        }

        for (uint32_t i = 50; i < 60; i++) {
            SendDestroy(s_players[i].guid, false);
        }
    });
    script.After(500, "they are gone", [] {
        Check(CountPresent(Join(Join(GuidsOf(s_units, 100, 10), GuidsOf(s_units, 120, 30)), GuidsOf(s_players, 50, 10))) == 0, "none of the 50 destroyed is in range");
        CheckEntities("after the destructions");
    });
    script.After(atoi(Option("stay", "3000")), "the stay is over", [] {
        Check(InWorld(), "still in the world");
        CheckEntities("at the end");
        CheckWorld("at the end", People(), true);
        // Nobody is in range that the server did not put there: the character, what it carries, the people.
        Check(ObjectsInManager() == g_server.inRange.size(), "%u objects in range for the client, %u for the server", ObjectsInManager(), static_cast<uint32_t>(g_server.inRange.size()));
    });
    StepsLogout(script);
    StepsQuit(script);
}

// ---- Scene 3: things that go and come back with the GUID they had, things that open, die, cast, and a lift.

static Thing s_door, s_chest, s_lift, s_rider, s_secondRider, s_lateRider, s_traveller;
static Thing s_newItem, s_newBag;

// Everything the scene put around the character, and the character.
static std::vector<const Thing*> Street() {
    return People({ &s_door, &s_chest, &s_lift, &s_rider, &s_secondRider, &s_lateRider, &s_traveller, &s_newItem, &s_newBag });
}

static void Show(const Thing& thing) {
    Trace("  has %s", StateOf(thing).c_str());
}

// A door or a chest is shown in the state its field says: 0 open or in use, 1 closed or ready.
static void CheckShown(const Thing& object, const char* what) {
    int32_t state = ClientDisplayState(object.guid);
    Show(object);
    Check(state == static_cast<int32_t>(object.Get(F_GAMEOBJECT_BYTES_1) & 0xFF), "%s: shown in state %d, the server sent %u", what, state, object.Get(F_GAMEOBJECT_BYTES_1) & 0xFF);
}

static void CheckSameObjects(const char* when) {
    Check(ObjectsInManager() == g_server.inRange.size(), "%s: %u objects in range for the client, %u for the server", when, ObjectsInManager(), static_cast<uint32_t>(g_server.inRange.size()));
}

// A server writes one block for an object in a message: two slots of the character go in the same block.
static void SetSlot(Thing& holder, uint16_t field, uint64_t guid, Update& update, uint16_t otherField = 0, uint64_t otherGuid = 0) {
    std::map<uint16_t, uint32_t> fields;
    holder.SetGuid(field, guid);
    fields[field] = holder.Get(field);
    fields[field + 1] = holder.Get(field + 1);

    if (otherField) {
        holder.SetGuid(otherField, otherGuid);
        fields[otherField] = holder.Get(otherField);
        fields[otherField + 1] = holder.Get(otherField + 1);
    }

    update.Values(holder.guid, fields);
}

static void Scene3(Script& script) {
    BuildPlayer(CITY.map, CITY.zone, CITY.x, CITY.y, CITY.z, CITY.facing);
    MakeCrowd(12, 4, CITY.x, CITY.y, CITY.z);
    StepsEnterWorld(script);

    // The carried items, by the low part of their GUID: 100 to 118 worn, the first bag 119 with 120 to 122 in it, the
    // second bag 123 with 124 to 126, and so on; 135 to 139 in the backpack.
    script.After(1000, "a backpack item goes out of range", [] {
        Update update;
        update.OutOfRange({ GuidItem(135) });
        SetSlot(g_server.player, F_PLAYER_PACK_SLOT_1, 0, update);
        update.Send();
    });
    script.After(300, "the client keeps it aside", [] {
        Check(InLazyList(GuidItem(135)), "the item waits out of range");
        CheckEntities("with an item out of range");
    });
    script.After(300, "the item comes back with its GUID", [] {
        Update update;
        update.Create(*Carried(135));
        SetSlot(g_server.player, F_PLAYER_PACK_SLOT_1, GuidItem(135), update);
        update.Send();
    });
    script.After(300, "the item is there", [] {
        Check(HasObject(GuidItem(135)), "the item is in range again");
        CheckWorld("after the return of an item", Own(), true);
    });
    script.After(300, "an item is destroyed and made again in the same poll", [] {
        SendDestroy(GuidItem(136), false);
        Update().Create(*Carried(136)).Send();
    });
    script.After(300, "the item is there", [] {
        Check(HasObject(GuidItem(136)), "the item destroyed and made again is in range");
        CheckWorld("after an item was destroyed and made again", Own(), true);
    });
    script.After(300, "the first bag and what it holds go out of range", [] {
        Update update;
        update.OutOfRange({ GuidItem(122), GuidItem(119), GuidItem(120), GuidItem(121) });
        SetSlot(g_server.player, F_PLAYER_INV_SLOT_HEAD + 2 * 19, 0, update);
        update.Send();
    });
    script.After(300, "the client keeps them aside", [] {
        Check(CountOutOfRange({ GuidItem(122), GuidItem(119), GuidItem(120), GuidItem(121) }) == 4, "the bag and its three items wait out of range");
    });
    script.After(300, "the bag comes back with what it holds, the bag first", [] {
        Update update;
        update.Create(*Carried(119)).Create(*Carried(120)).Create(*Carried(121)).Create(*Carried(122));
        SetSlot(g_server.player, F_PLAYER_INV_SLOT_HEAD + 2 * 19, GuidItem(119), update);
        update.Send();
    });
    script.After(300, "the bag is there", [] {
        Check(CountPresent({ GuidItem(122), GuidItem(119), GuidItem(120), GuidItem(121) }) == 4, "the bag and its three items are in range again");
        CheckEntities("after the return of the bag");
        CheckWorld("after the return of the bag", Own(), true);
    });
    script.After(300, "an item gets a stack of 5, a worn piece loses durability, a backpack item moves into the first bag", [] {
        Thing& stacked = *Carried(139);
        Thing& worn = *Carried(100);
        Thing& moved = *Carried(138);
        Thing& bag = *Carried(119);
        const uint16_t slot = F_CONTAINER_SLOT_1 + 2 * 3;
        stacked.Set(F_ITEM_STACK_COUNT, 5);
        worn.Set(F_ITEM_DURABILITY, 37);
        moved.SetGuid(F_ITEM_CONTAINED, bag.guid);
        bag.SetGuid(slot, moved.guid);

        Update update;
        update.Values(stacked, { F_ITEM_STACK_COUNT }).Values(worn, { F_ITEM_DURABILITY });
        update.Values(moved, { F_ITEM_CONTAINED, static_cast<uint16_t>(F_ITEM_CONTAINED + 1) }).Values(bag, { slot, static_cast<uint16_t>(slot + 1) });
        SetSlot(g_server.player, F_PLAYER_PACK_SLOT_1 + 2 * 3, 0, update);
        update.Send();
    });
    script.After(300, "the items and the bag hold what was sent", [] {
        uint32_t low = 0, high = 0;
        ClientField(GuidItem(119), F_CONTAINER_SLOT_1 + 2 * 3, low);
        ClientField(GuidItem(119), F_CONTAINER_SLOT_1 + 2 * 3 + 1, high);
        Show(*Carried(139));
        Show(*Carried(100));
        Show(*Carried(138));
        Trace("  the first bag has %08X%08X in its fourth slot", high, low);
        CheckWorld("after the changes of items", Own(), true);
    });
    script.After(300, "an item and the second bag go out of range for long", [] {
        Update update;
        update.OutOfRange({ GuidItem(137), GuidItem(126), GuidItem(123), GuidItem(124), GuidItem(125) });
        SetSlot(g_server.player, F_PLAYER_PACK_SLOT_1 + 4, 0, update, F_PLAYER_INV_SLOT_HEAD + 2 * 20, 0);
        update.Send();
    });

    // While they are away: the people and the things of the street.
    script.After(300, "people arrive: 12 units and 4 players, a door, a chest", [] {
        Update update;

        for (const Thing& unit : s_units) {
            update.Create(unit);
        }

        for (const Thing& player : s_players) {
            update.Create(player);
        }

        s_door = MakeGameObject(910001, 3000, "Cellar Door", 0, GameObjectDisplay("door", 3), CITY.x + 6.0f, CITY.y + 2.0f, CITY.z, 1.0f);
        s_chest = MakeGameObject(910002, 3001, "Old Sea Chest", 3, GameObjectDisplay("chest", 1), CITY.x + 4.0f, CITY.y - 3.0f, CITY.z, 2.0f);
        update.Create(s_door).Create(s_chest);
        update.Send();
    });
    script.When("they are there", [] { return CountPresent(GuidsOf(s_units, 0, 12)) == 12 && HasObject(s_door.guid) && HasObject(s_chest.guid); }, 10000, [] {
        Trace("displays: door %u, chest %u", s_door.Get(F_GAMEOBJECT_DISPLAYID), s_chest.Get(F_GAMEOBJECT_DISPLAYID));
        CheckEntities("with the street");
        CheckWorld("with the street", Street(), true);
    });
    script.After(1500, "the door opens, the chest is opened", [] {
        s_door.SetBytes(F_GAMEOBJECT_BYTES_1, 0, 0, 0, 255);
        s_chest.SetBytes(F_GAMEOBJECT_BYTES_1, 0, 3, 0, 255);
        s_chest.Set(F_GAMEOBJECT_DYNAMIC, 1);
        Update().Values(s_door, { F_GAMEOBJECT_BYTES_1 }).Values(s_chest, { F_GAMEOBJECT_BYTES_1, F_GAMEOBJECT_DYNAMIC }).Send();
        // Packet_SMSG_GAMEOBJECT_CUSTOM_ANIM: the GUID, the animation.
        Out anim;
        anim.U64(s_chest.guid).U32(0);
        anim.Send(SMSG_GAME_OBJECT_CUSTOM_ANIM);
    });
    script.After(1500, "the door closes, the chest goes with its animation", [] {
        CheckShown(s_door, "the open door");
        CheckShown(s_chest, "the opened chest");
        CheckWorld("with the door open", Street(), true);
        s_door.SetBytes(F_GAMEOBJECT_BYTES_1, 1, 0, 0, 255);
        Update().Values(s_door, { F_GAMEOBJECT_BYTES_1 }).Send();
        // Packet_SMSG_GAMEOBJECT_DESPAWN_ANIM: the GUID.
        Out anim;
        anim.U64(s_chest.guid);
        anim.Send(SMSG_GAMEOBJECT_DESPAWN_ANIM);
        SendDestroy(s_chest.guid, false);
    });

    script.After(500, "a guard is killed, a seller is destroyed as it dies", [] {
        CheckShown(s_door, "the closed door");
        Check(!HasObject(s_chest.guid), "the chest is gone");
        Thing& guard = s_units[0];
        guard.Set(F_UNIT_HEALTH, 0).Set(F_UNIT_DYNAMIC_FLAGS, UNIT_DYNFLAG_DEAD | UNIT_DYNFLAG_LOOTABLE | UNIT_DYNFLAG_TAPPED);
        Update().Values(guard, { F_UNIT_HEALTH, F_UNIT_DYNAMIC_FLAGS }).Send();
        SendDestroy(s_units[1].guid, true);
    });
    script.After(500, "the seller is gone, the guard lies there", [] {
        Check(HasObject(s_units[0].guid) && !HasObject(s_units[1].guid), "the dead guard is in range, the seller is not");
        Show(s_units[0]);
        Check(ClientDead(s_units[0].guid) && !ClientDead(s_units[2].guid), "the guard is dead for the client, the crier is not");
        CheckWorld("with a dead guard", Street(), true);
    });

    script.After(300, "a bard channels a spell on a cat, a visitor on a sweeper", [] {
        Thing& bard = s_units[6];
        Thing& visitor = s_players[0];
        bard.SetGuid(F_UNIT_CHANNEL_OBJECT, s_units[3].guid).Set(F_UNIT_CHANNEL_SPELL, 15407);
        visitor.SetGuid(F_UNIT_CHANNEL_OBJECT, s_units[4].guid).Set(F_UNIT_CHANNEL_SPELL, 689);
        Update().Values(bard, { F_UNIT_CHANNEL_OBJECT, static_cast<uint16_t>(F_UNIT_CHANNEL_OBJECT + 1), F_UNIT_CHANNEL_SPELL }).Values(visitor, { F_UNIT_CHANNEL_OBJECT, static_cast<uint16_t>(F_UNIT_CHANNEL_OBJECT + 1), F_UNIT_CHANNEL_SPELL }).Send();
        // Packet_MSG_CHANNEL_START: the caster, the spell, the time it lasts.
        Out start;
        start.Packed(bard.guid).U32(15407).U32(3000);
        start.Send(MSG_CHANNEL_START);
        Out second;
        second.Packed(visitor.guid).U32(689).U32(5000);
        second.Send(MSG_CHANNEL_START);
    });
    script.After(1500, "the cat goes out of range while the bard channels", [] {
        Show(s_units[6]);
        Show(s_players[0]);
        CheckWorld("while two of them channel", Street(), true);
        Update().OutOfRange({ s_units[3].guid }).Send();
    });
    script.After(1000, "the channels end", [] {
        Thing& bard = s_units[6];
        Thing& visitor = s_players[0];
        bard.SetGuid(F_UNIT_CHANNEL_OBJECT, 0).Set(F_UNIT_CHANNEL_SPELL, 0);
        visitor.SetGuid(F_UNIT_CHANNEL_OBJECT, 0).Set(F_UNIT_CHANNEL_SPELL, 0);
        Update().Values(bard, { F_UNIT_CHANNEL_OBJECT, static_cast<uint16_t>(F_UNIT_CHANNEL_OBJECT + 1), F_UNIT_CHANNEL_SPELL }).Values(visitor, { F_UNIT_CHANNEL_OBJECT, static_cast<uint16_t>(F_UNIT_CHANNEL_OBJECT + 1), F_UNIT_CHANNEL_SPELL }).Send();
    });

    // Out and back within one poll, and not ready at once: the creation that brings them back says "new to the world".
    script.After(500, "a crier and a visitor go out of range and return in the same message, a fisher in the next of the same poll", [] {
        Show(s_units[6]);
        Show(s_players[0]);
        CheckWorld("after the channels", Street(), true);
        Update().OutOfRange({ s_units[2].guid, s_players[1].guid }).Create(s_units[2], true).Create(s_players[1], true).Send();
        Update().OutOfRange({ s_units[8].guid }).Send();
        Update().Create(s_units[8], true).Send();
        SendDestroy(s_units[9].guid, false);
        Update().Create(s_units[9], true).Send();
    });
    script.After(500, "they are there", [] {
        Check(CountPresent({ s_units[2].guid, s_players[1].guid, s_units[8].guid, s_units[9].guid }) == 4, "the four that left and returned at once are in range");
        CheckEntities("after the returns at once");
        CheckWorld("after the returns at once", Street(), true);
    });

    // A lift with riders: a transport that does not move, and people who stand on it.
    script.After(300, "a lift arrives with two riders and a traveller", [] {
        s_lift = MakeGameObject(910003, 3002, "Harbor Lift", 11, GameObjectDisplay("elevator", 0), CITY.x - 8.0f, CITY.y - 6.0f, CITY.z, 0.0f);
        s_lift.extraFlags = OBJECT_UPDATE_FLAGS::UPDATEFLAG_TRANSPORT;
        s_rider = MakeUnit(900008, 3100, "Dock Worker", s_lift.place.x + 1.0f, s_lift.place.y, CITY.z, 0.0f);
        s_secondRider = MakeUnit(900006, 3101, "Lamp Lighter", s_lift.place.x - 1.0f, s_lift.place.y, CITY.z, 0.0f);
        s_traveller = MakePlayer(3102, "Traveller", s_lift.place.x, s_lift.place.y + 1.0f, CITY.z, 0.0f);

        for (Thing* rider : { &s_rider, &s_secondRider, &s_traveller }) {
            rider->place.transport = s_lift.guid;
            rider->place.tx = rider->place.x - s_lift.place.x;
            rider->place.ty = rider->place.y - s_lift.place.y;
            rider->place.tz = 0.0f;
        }

        Update().Create(s_lift).Create(s_rider).Create(s_secondRider).Create(s_traveller).Send();
    });
    script.When("the lift and its riders are there", [] { return CountPresent({ s_lift.guid, s_rider.guid, s_secondRider.guid, s_traveller.guid }) == 4; }, 10000, [] {
        Trace("display of the lift: %u", s_lift.Get(F_GAMEOBJECT_DISPLAYID));
        CheckEntities("with the lift");
        CheckWorld("with the lift", Street(), true);
    });
    script.After(1500, "the lift goes out of range in the message that changes a rider and brings a new one", [] {
        s_lateRider = MakeUnit(900005, 3103, "Street Sweeper", s_lift.place.x, s_lift.place.y - 1.0f, CITY.z, 0.0f);
        s_lateRider.place.transport = s_lift.guid;
        s_lateRider.place.ty = -1.0f;
        s_rider.Set(F_UNIT_HEALTH, 9000);
        Update().OutOfRange({ s_lift.guid }).Values(s_rider, { F_UNIT_HEALTH }).Create(s_lateRider).Send();
    });
    script.After(500, "the riders are there without their lift", [] {
        Check(!HasObject(s_lift.guid) && CountPresent({ s_rider.guid, s_secondRider.guid, s_traveller.guid, s_lateRider.guid }) == 4, "the lift is out of range, its four riders are in range");
        CheckEntities("with riders and no lift");
        Show(s_rider);
        CheckWorld("with riders and no lift", Street(), true);
    });
    script.After(500, "the lift returns, then is destroyed with a rider on it; the others go", [] {
        Update().Create(s_lift).Send();
        SendDestroy(s_lift.guid, false);
        Update().OutOfRange({ s_rider.guid, s_traveller.guid }).Send();
    });
    script.After(500, "two riders are left", [] {
        Check(CountPresent({ s_secondRider.guid, s_lateRider.guid }) == 2 && CountPresent({ s_lift.guid, s_rider.guid, s_traveller.guid }) == 0, "two riders in range; the lift and two riders are not");
        CheckEntities("after the lift");
        CheckWorld("after the lift", Street(), true);
    });

    // The item and the bag that left for long: more than 10 s later, a new item and a new bag make the client forget.
    script.After(0, "what waits", [] {
        TraceOutOfRange(ID_ITEM);
        TraceOutOfRange(ID_CONTAINER);
    });
    script.After(4000, "four new items and a new bag arrive, more than 10 s after the others left", [] {
        Update update;

        for (uint32_t i = 0; i < 4; i++) {
            s_newItem = MakeItem(Carried(137)->Get(F_ENTRY), 700 + i, g_server.player.guid, g_server.player.guid);
            update.Create(s_newItem);
        }

        s_newBag = MakeItem(Carried(123)->Get(F_ENTRY), 704, g_server.player.guid, g_server.player.guid);
        update.Create(s_newBag);
        SetSlot(g_server.player, F_PLAYER_PACK_SLOT_1 + 10, s_newItem.guid, update);
        update.Send();
    });
    script.After(300, "the client forgot the item and the bag that stayed away", [] {
        std::vector<uint64_t> gone = { GuidItem(137), GuidItem(126), GuidItem(123), GuidItem(124), GuidItem(125) };

        TraceOutOfRange(ID_ITEM);
        TraceOutOfRange(ID_CONTAINER);

        Check(CountOutOfRange(gone) == 0 && CountPresent(gone) == 0, "of the item, the bag and its 3 items that stayed away, %u wait and %u are in range", CountOutOfRange(gone), CountPresent(gone));
        CheckEntities("after the client forgot the item and the bag");
    });
    script.After(300, "they come back with the GUID they had, what the bag holds before the bag", [] {
        Update update;
        update.Create(*Carried(137)).Create(*Carried(124)).Create(*Carried(125)).Create(*Carried(126)).Create(*Carried(123));
        SetSlot(g_server.player, F_PLAYER_PACK_SLOT_1 + 4, GuidItem(137), update, F_PLAYER_INV_SLOT_HEAD + 2 * 20, GuidItem(123));
        update.Send();
    });
    script.After(500, "they are there", [] {
        Check(CountPresent({ GuidItem(137), GuidItem(126), GuidItem(123), GuidItem(124), GuidItem(125) }) == 5, "the item, the bag and its 3 items are in range again");
        CheckEntities("after their return");
        CheckWorld("after their return", Street(), true);
    });
    script.After(atoi(Option("stay", "2000")), "the stay is over", [] {
        Check(InWorld(), "still in the world");
        CheckEntities("at the end");
        CheckWorld("at the end", Street(), true);
        CheckSameObjects("at the end");
    });
    StepsLogout(script);
    StepsQuit(script);
}

// ---- Scene 4: a change of map with people around, a second map, back, then two changes in one poll.

static void SendStreet() {
    Update update;

    for (const Thing& unit : s_units) {
        update.Create(unit);
    }

    for (const Thing& player : s_players) {
        update.Create(player);
    }

    update.Send(true);
}

static bool OnMap(uint32_t map) {
    return InWorld() && MapOfManager() == map && HasObject(g_server.player.guid);
}

static void Scene4(Script& script) {
    BuildPlayer(CITY.map, CITY.zone, CITY.x, CITY.y, CITY.z, CITY.facing);
    StepsEnterWorld(script);
    script.After(500, "40 units and 20 players arrive", [] {
        MakeCrowd(40, 20, CITY.x, CITY.y, CITY.z);
        SendStreet();
    });
    script.When("they are there", [] { return CountPresent(GuidsOf(s_units, 0, 40)) + CountPresent(GuidsOf(s_players, 0, 20)) == 60; }, 10000, [] {
        CheckEntities("with the street");
        CheckWorld("with the street", People(), true);
        CheckSameObjects("with the street");
    });
    script.After(2000, "the server moves the character to the second map", [] {
        ServerChangeMap(OTHER_CITY.map, OTHER_CITY.x, OTHER_CITY.y, OTHER_CITY.z, OTHER_CITY.facing);
    });
    script.When("the character is on the second map", [] { return OnMap(OTHER_CITY.map); }, 120000, [] {
        Check(CountPresent(GuidsOf(s_units, 0, 40)) + CountPresent(GuidsOf(s_players, 0, 20)) == 0, "nobody of the first map is in range");
        CheckEntities("on the second map");
        CheckWorld("on the second map", People(), true);
        CheckSameObjects("on the second map");
        Check(CountPresent({ GuidItem(100), GuidItem(122), GuidItem(135) }) == 3, "the character has its items on the second map");
    });
    script.After(500, "30 units and 10 players arrive there, some with the GUIDs of the first map", [] {
        MakeCrowd(30, 10, OTHER_CITY.x, OTHER_CITY.y, OTHER_CITY.z);
        SendStreet();
    });
    script.When("they are there", [] { return CountPresent(GuidsOf(s_units, 0, 30)) + CountPresent(GuidsOf(s_players, 0, 10)) == 40; }, 10000, [] {
        CheckEntities("with the second street");
        CheckWorld("with the second street", People(), true);
        CheckSameObjects("with the second street");
    });
    script.After(3000, "the server moves the character back", [] {
        ServerChangeMap(CITY.map, CITY.x, CITY.y, CITY.z, CITY.facing);
    });
    script.When("the character is on the first map again", [] { return OnMap(CITY.map); }, 120000, [] {
        CheckEntities("back on the first map");
        CheckWorld("back on the first map", People(), true);
        CheckSameObjects("back on the first map");
    });
    script.After(500, "40 units and 20 players arrive again", [] {
        MakeCrowd(40, 20, CITY.x, CITY.y, CITY.z);
        SendStreet();
    });
    script.When("they are there", [] { return CountPresent(GuidsOf(s_units, 0, 40)) + CountPresent(GuidsOf(s_players, 0, 20)) == 60; }, 10000, [] {
        CheckEntities("with the street again");
        CheckWorld("with the street again", People(), true);
        CheckSameObjects("with the street again");
    });
    script.After(2000, "the server moves the character twice in one poll: to the second map and back", [] {
        ServerChangeMap(OTHER_CITY.map, OTHER_CITY.x, OTHER_CITY.y, OTHER_CITY.z, OTHER_CITY.facing);
        ServerChangeMap(CITY.map, CITY.x, CITY.y, CITY.z, CITY.facing);
    });
    script.After(3000, "wait for the loads", [] {});
    script.When("the character is in a world again", [] { return InWorld() && HasObject(g_server.player.guid); }, 180000, [] {
        Trace("the object manager is on map %u, the server on map %u; the client said %u times that it arrived", MapOfManager(), g_server.mapId, LinkSentCount(MSG_MOVE_WORLDPORT_ACK));
        Check(MapOfManager() == g_server.mapId, "the client is on the map the server named last");
        CheckEntities("after two changes in one poll");
        CheckWorld("after two changes in one poll", People(), true);
        CheckSameObjects("after two changes in one poll");
    });
    script.After(500, "40 units and 20 players arrive", [] {
        SendStreet();
    });
    script.When("they are there", [] { return CountPresent(GuidsOf(s_units, 0, 40)) + CountPresent(GuidsOf(s_players, 0, 20)) == 60; }, 10000, [] {
        CheckEntities("with the street after two changes");
        CheckWorld("with the street after two changes", People(), true);
        CheckSameObjects("with the street after two changes");
    });
    script.After(atoi(Option("stay", "2000")), "the stay is over", [] {
        Check(InWorld(), "still in the world");
    });
    StepsLogout(script);
    StepsQuit(script);
}

// ---- Scene 5: out to the list of characters and in again; a connection that is lost; the client closed in the world.

static void Scene5(Script& script) {
    BuildPlayer(CITY.map, CITY.zone, CITY.x, CITY.y, CITY.z, CITY.facing);
    StepsEnterWorld(script);
    script.After(500, "20 units and 10 players arrive", [] {
        MakeCrowd(20, 10, CITY.x, CITY.y, CITY.z);
        SendStreet();
    });
    script.When("they are there", [] { return CountPresent(GuidsOf(s_units, 0, 20)) + CountPresent(GuidsOf(s_players, 0, 10)) == 30; }, 10000, [] {
        CheckEntities("with the street");
        CheckWorld("with the street", People(), true);
        CheckSameObjects("with the street");
    });
    script.After(2000, "some go out of range before the character leaves", [] {
        Update().OutOfRange(GuidsOf(s_units, 0, 5)).Send();
    });
    StepsLogout(script);
    script.After(1000, "enter the world again", [] {
        RunLua("SelectCharacter(1) EnterWorld()");
    });
    script.When("the character is in the world a second time", InWorld, 300000, [] {
        Check(HasObject(g_server.player.guid), "the client has the character");
        CheckEntities("in the world a second time");
        CheckWorld("in the world a second time", People(), true);
        CheckSameObjects("in the world a second time");
    });
    script.After(500, "the street again", [] {
        SendStreet();
    });
    script.When("they are there", [] { return CountPresent(GuidsOf(s_units, 0, 20)) + CountPresent(GuidsOf(s_players, 0, 10)) == 30; }, 10000, [] {
        CheckEntities("with the street a second time");
        CheckWorld("with the street a second time", People(), true);
        CheckSameObjects("with the street a second time");
    });
    script.After(2000, "the connection is lost", [] {
        LinkDrop();
    });
    script.When("the client is out of the world", [] { return !InWorld(); }, 60000, [] {
        Check(Entities() == 0, "no entity is left after the lost connection (%u)", Entities());
    });
    script.After(3000, "the screens settle", [] {});
    StepsEnterWorld(script);
    script.After(500, "the street a third time", [] {
        SendStreet();
    });
    script.When("they are there", [] { return CountPresent(GuidsOf(s_units, 0, 20)) + CountPresent(GuidsOf(s_players, 0, 10)) == 30; }, 10000, [] {
        CheckEntities("with the street a third time");
        CheckWorld("with the street a third time", People(), true);
        CheckSameObjects("with the street a third time");
    });
    script.After(2000, "the client is closed in the world", [] {
        Check(InWorld(), "in the world when the client is closed");
        CloseClient();
    });
}

static const Scene s_scenes[] = {
    { "1", "enter a map as a level 80 character with full equipment and bags, stay, leave", Scene1 },
    { "2", "a city: 300 units and players arrive, change, move, go out of range, return, die, are destroyed", Scene2 },
    { "3", "items and bags that return with their GUID, a door, a chest, a death, channelled spells, a lift with riders", Scene3 },
    { "4", "a change of map with people around, a second map, back, then two changes in one poll", Scene4 },
    { "5", "out to the list of characters and in again, a lost connection, the client closed in the world", Scene5 },
};

// The scenes other source files entered. A function holds the list: it is there before the first entry is made.
static std::vector<Scene>& Entered() {
    static std::vector<Scene> scenes;
    return scenes;
}

SceneEntry::SceneEntry(const char* name, const char* text, void (*build)(Script& script)) {
    Entered().push_back({ name, text, build });
}

const Scene* FindScene(const char* name) {
    for (const Scene& scene : s_scenes) {
        if (!strcmp(scene.name, name)) {
            return &scene;
        }
    }

    for (const Scene& scene : Entered()) {
        if (!strcmp(scene.name, name)) {
            return &scene;
        }
    }

    return nullptr;
}
