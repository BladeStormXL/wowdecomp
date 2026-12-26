#include "tools/scripted-world/ScriptedWorld.h"

#include "engine/event/Event.h"
#include "engine/models/M2Model.h"
#include "game/ecs/Ecs.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/units/Types.h"
#include <cstdint>
#include "game/entities/objects/Object_C.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitNamePlate.h"
#include "game/entities/units/UnitState.h"
#include "game/network/Types.h"
#include "game/spells/SpellEnums.h"
#include "game/spells/Types.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/ui/input/Types.h"
#include "game/world/camera/Camera.h"
#include "tools/scripted-world/Fields.h"
#include <cmath>
#include <cstdlib>
#include <windows.h>

// Scene "plates": the name plates of units, as an addon sees them. The server makes units come, go, return, die, live
// again, walk in depth and change (health, level, faction, display, icon, cast); the character targets them, puts the
// mouse over them, turns the camera, switches the settings of plates; 40 units stand together; the interface is loaded
// again; the map changes. The addon ScriptedWorldPlates looks at the children of the world frame each frame and writes
// what changed: the scene puts its lines in the trace.
//
// The frame a model is read from the disk is not the same in two runs, and a plate comes with the model. So a keeper of
// each kind stands there first: a unit nobody can touch has no plate, and holds the model the others use. The displays
// are of models whose place for the name does not move with their animation.
//
// The clock moves by 17, 17 and 16 ms: the steps begin at the same one of the three, and are a multiple of 50 ms apart.

static const float PLACE[4] = { -8833.38f, 628.63f, 94.01f, 0.6f };
static const float OTHER_PLACE[4] = { 1629.36f, -4373.39f, 31.26f, 3.5f };

enum : uint16_t {
    F_UNIT_CHARMEDBY = F_UNIT + CGUnitData::UNIT_FIELD_CHARMEDBY,
    F_UNIT_SUMMON = F_UNIT + CGUnitData::UNIT_FIELD_SUMMON,
    F_UNIT_SUMMONEDBY = F_UNIT + CGUnitData::UNIT_FIELD_SUMMONEDBY,
    F_UNIT_CREATEDBY = F_UNIT + CGUnitData::UNIT_FIELD_CREATEDBY,
};

enum : uint32_t {
    FACTION_MONSTER = 14,  // hated by everybody
    FACTION_CREATURE = 7,  // attacks nobody, may be attacked
    FACTION_FRIENDLY = 35, // a friend of everybody

    SPELL_FIREBALL = 133,
    SPELL_DRAIN_LIFE = 689,
};

static const uint32_t DISPLAYS[] = { 13, 15, 16, 17, 19, 21, 26, 31 };
static const uint32_t KINDS = sizeof(DISPLAYS) / sizeof(DISPLAYS[0]);

static const float* s_place = PLACE;
static Thing s_near, s_middle, s_deep, s_distant, s_quiet, s_guard, s_rabbit, s_giant, s_hound, s_guardian, s_totem, s_theirs, s_theirGuardian, s_theirTotem, s_friend, s_enemy;
static std::vector<Thing> s_keepers, s_crowd;
static uint32_t s_spline = 1;

// A point in front of the character, `front` yards away and `side` to its left.
static void At(float front, float side, float& x, float& y) {
    x = s_place[0] + front * cosf(s_place[3]) - side * sinf(s_place[3]);
    y = s_place[1] + front * sinf(s_place[3]) + side * cosf(s_place[3]);
}

static Thing Make(uint32_t low, const char* name, float front, float side, uint32_t faction, uint32_t type = 7) {
    uint32_t entry = 910000 + low;
    g_server.creatures[entry] = { name, "", type, DISPLAYS[low % KINDS] };
    float x, y;
    At(front, side, x, y);
    Thing unit = MakeUnit(entry, low, name, x, y, s_place[2], s_place[3]);
    unit.Set(F_UNIT_FACTIONTEMPLATE, faction);
    return unit;
}

static Thing MakePerson(uint32_t low, const char* name, float front, float side) {
    float x, y;
    At(front, side, x, y);
    return MakePlayer(low, name, x, y, s_place[2], s_place[3]);
}

static void MakeKeepers() {
    s_keepers.clear();

    for (uint32_t i = 0; i < KINDS; i++) {
        Thing keeper = Make(8000 + i, "Keeper", 15.0f, -10.0f + 2.0f * static_cast<float>(i), FACTION_FRIENDLY);
        // The same display as the units of this kind.
        g_server.creatures[910000 + 8000 + i].displayId = DISPLAYS[i];
        keeper.Set(F_UNIT_DISPLAYID, DISPLAYS[i]).Set(F_UNIT_NATIVEDISPLAYID, DISPLAYS[i]).Set(F_UNIT_FLAGS, UNIT_FLAGS::UNIT_FLAG_UNINTERACTIBLE);
        s_keepers.push_back(keeper);
    }

    // The two other players of the scene, as they will look.
    for (uint32_t low : { 6100u, 6101u }) {
        Thing keeper = MakePerson(low + 200, "Keeper", 16.0f, low == 6100u ? -6.0f : 6.0f);
        keeper.Set(F_UNIT_FLAGS, UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED | UNIT_FLAGS::UNIT_FLAG_UNINTERACTIBLE);
        s_keepers.push_back(keeper);
    }

    Update update;

    for (const Thing& keeper : s_keepers) {
        update.Create(keeper);
    }

    update.Send();
}

static Unit UnitOf(const Thing& thing) {
    return Unit::Find(WOWGUID{ thing.guid });
}

static bool Loaded(const std::vector<Thing>& things) {
    for (const Thing& thing : things) {
        Unit unit = UnitOf(thing);

        if (!unit || !unit->GetObjectModel() || !unit->GetObjectModel()->IsLoaded(0, 0)) {
            return false;
        }
    }

    return true;
}

static void MakePeople() {
    uint64_t self = g_server.player.guid;
    s_friend = MakePerson(6100, "Platefriend", 9.0f, 5.0f);
    s_enemy = MakePerson(6101, "Platefoe", 13.0f, 5.5f);
    s_near = Make(7000, "Near Raider", 6.0f, -2.0f, FACTION_MONSTER);
    s_middle = Make(7001, "Middle Raider", 12.0f, 0.5f, FACTION_MONSTER);
    s_deep = Make(7002, "Deep Raider", 20.0f, 2.0f, FACTION_MONSTER);
    s_distant = Make(7003, "Distant Raider", 46.0f, 0.0f, FACTION_MONSTER);
    s_quiet = Make(7004, "Quiet Beast", 9.0f, 2.5f, FACTION_CREATURE, 1);
    s_guard = Make(7005, "City Guard", 8.0f, -4.0f, FACTION_FRIENDLY);
    s_rabbit = Make(7006, "Small Rabbit", 5.0f, 1.0f, FACTION_MONSTER, 8);
    s_giant = Make(7007, "Old Giant", 16.0f, -3.0f, FACTION_MONSTER, 5);
    s_giant.Set(F_UNIT_LEVEL, 95);
    s_hound = Make(7008, "Loyal Hound", 4.0f, -1.0f, FACTION_FRIENDLY, 1);
    s_hound.SetGuid(F_UNIT_SUMMONEDBY, self);
    s_guardian = Make(7009, "Loyal Guardian", 7.0f, 0.0f, FACTION_FRIENDLY, 4);
    s_guardian.SetGuid(F_UNIT_CREATEDBY, self);
    s_totem = Make(7010, "Loyal Totem", 5.0f, 3.0f, FACTION_FRIENDLY, 11);
    s_totem.SetGuid(F_UNIT_SUMMONEDBY, self);
    s_theirs = Make(7011, "Their Hound", 14.0f, 3.0f, FACTION_MONSTER, 1);
    s_theirs.SetGuid(F_UNIT_SUMMONEDBY, s_enemy.guid);
    s_theirGuardian = Make(7012, "Their Guardian", 17.0f, 1.0f, FACTION_MONSTER, 4);
    s_theirGuardian.SetGuid(F_UNIT_CREATEDBY, s_enemy.guid);
    s_theirTotem = Make(7013, "Their Totem", 11.0f, -5.0f, FACTION_MONSTER, 11);
    s_theirTotem.SetGuid(F_UNIT_SUMMONEDBY, s_enemy.guid);
}

static std::vector<const Thing*> People() {
    return { &s_friend, &s_enemy, &s_near, &s_middle, &s_deep, &s_distant, &s_quiet, &s_guard, &s_rabbit, &s_giant, &s_hound, &s_guardian, &s_totem, &s_theirs, &s_theirGuardian, &s_theirTotem };
}

static void SendPeople() {
    Update update;

    for (const Thing* thing : People()) {
        update.Create(*thing);
    }

    g_server.player.SetGuid(F_UNIT_SUMMON, s_hound.guid);
    update.Values(g_server.player, { F_UNIT_SUMMON, static_cast<uint16_t>(F_UNIT_SUMMON + 1) });
    update.Send();
}

// Rows of ten, 1.6 yards apart, so that the plates of a row overlap those of the next.
static void MakeCrowd(uint32_t count) {
    s_crowd.clear();
    Update update;

    for (uint32_t i = 0; i < count; i++) {
        char name[32];
        snprintf(name, sizeof(name), "Crowd %02u", i);
        s_crowd.push_back(Make(7100 + i, name, 7.0f + 1.6f * static_cast<float>(i / 10), -7.2f + 1.6f * static_cast<float>(i % 10), i % 4 == 3 ? FACTION_FRIENDLY : FACTION_MONSTER));
        update.Create(s_crowd.back());
    }

    update.Send();
}

static uint32_t Shown() {
    std::string value;
    return LuaGlobal("ScriptedWorldPlates_Shown", value) ? static_cast<uint32_t>(strtoul(value.c_str(), nullptr, 10)) : 0;
}

static uint32_t s_boxesSeen;

// What a unit keeps for its plate belongs to its entity, and goes when the unit goes out of range. Only a fault is
// written: the trace says what a player sees. The scenes do not see whether the box goes before or after the scripts of
// OnHide.
static void CheckBoxes() {
    ObjectMgr* mgr = ClntObjMgrGetCurrent();

    if (!mgr) {
        return;
    }

    auto look = [](CGObject_C* object, bool inRange) {
        if (!object->IsA(TYPE_UNIT)) {
            return;
        }

        Unit unit = Unit::From(object);
        void* box = Ecs::BoxOf(unit->m_entity, Ecs::BOX_NAME_PLATE);

        if (box != unit.State().m_namePlate || (box && (!inRange || !Units::GetNamePlateFrame(unit)))) {
            Check(false, "the plate of a unit %s is the one of its entity", inRange ? "in range" : "out of range");
        }

        s_boxesSeen += box ? 1 : 0;
    };

    for (CGObject_C* object = mgr->m_objects.Head(); object; object = mgr->m_objects.Next(object)) {
        look(object, true);
    }

    for (CGObject_C* object = mgr->m_lazyCleanupObjects.Head(); object; object = mgr->m_lazyCleanupObjects.Next(object)) {
        look(object, false);
    }
}

static void Drain() {
    TraceLines("ScriptedWorldPlates_Lines");
    CheckBoxes();
}

// The linker's --wrap: all the units are freed here, at a change of map and at the logout, where the interface goes right
// after them. The plates still shown are hidden inside, and what the addon saw of it is read before it is lost. A scene
// without this addon has no such lines.
extern "C" void __real__Z17ClntObjMgrDestroyv();
extern "C" void __wrap__Z17ClntObjMgrDestroyv() {
    __real__Z17ClntObjMgrDestroyv();
    TraceLines("ScriptedWorldPlates_Lines");
}

// What happens, then `watch` ms of frames, then what the addon saw meanwhile.
static void Step(Script& script, uint32_t watch, const char* text, std::function<void()> action) {
    script.After(50, text, [action] {
        RunLua("ScriptedWorldPlates_Since = GetTime()");
        action();
    });
    script.After(watch, "what the addon saw", Drain);
}

// After a wait of any length: the next step begins with the first of the three lengths of a frame again.
static void Align(Script& script) {
    script.When("the clock is at a multiple of 50 ms", [] { return ClockNow() % 50 == 0; }, 1000);
}

static void Set(const char* setting, bool on) {
    std::string source = std::string("SetCVar('") + setting + "', " + (on ? "1" : "0") + ")";
    RunLua(source.c_str());
}

// The settings of a character come from the server at each login and each load of the interface, and this one keeps none.
static void SetShown() {
    Set("nameplateShowEnemies", true);
    Set("nameplateShowFriends", true);
}

// The addon forgets the plates it knows and writes them all down.
static void LookAgain() {
    RunLua("ScriptedWorldPlates_Again = true");
}

static void Target(const Thing& unit) {
    CGGameUI::Target(WOWGUID{ unit.guid });
}

static void Walk(Thing& unit, float front, float side, uint32_t durationMs) {
    float x, y;
    At(front, side, x, y);
    SendMonsterMove(unit, unit.place.x, unit.place.y, unit.place.z, x, y, unit.place.z, durationMs, s_spline++);
    unit.place.x = x;
    unit.place.y = y;
}

static void Change(Thing& unit, uint16_t field, uint32_t value) {
    unit.Set(field, value);
    Update().Values(unit, { field }).Send();
}

// The mouse at a place of the screen, 0 to 1 from the left and from the bottom, as the window tells it.
static void Mouse(float x, float y) {
    EVENT_DATA_MOUSE data = {};
    data.mode = MOUSE_MODE_NORMAL;
    data.button = MOUSE_BUTTON_NONE;
    data.x = x;
    data.y = y;
    data.time = ClockNow();
    EventQueuePost(nullptr, EVENT_ID_MOUSEMOVE, &data, sizeof(data));
}

// The camera turns around the character, to the right or (less than 0) to the left, at one speed. Not by MoveViewRightStart:
// it begins at the time of the last key or click, and a scene has none.
static void Turn(float degrees, uint32_t milliseconds) {
    float speed = fabsf(degrees) * 1000.0f / static_cast<float>(milliseconds) / 180.0f; // of cameraYawMoveSpeed
    CGWorldFrame::GetActiveCamera()->StartMotion(degrees > 0.0f ? CAMERA_MOVE_RIGHT : CAMERA_MOVE_LEFT, ClockNow(), milliseconds, speed);
}

// The mouse goes to the middle of the plate that carries this name: the addon is asked where it is.
static void MouseOver(Script& script, const char* name) {
    std::string source = std::string("ScriptedWorldPlates_Find = '") + name + "'";
    script.After(50, "the addon is asked where a plate is", [source] { RunLua(source.c_str()); });
    std::string text = std::string("the mouse goes over the plate of: ") + name;
    Step(script, 200, text.c_str(), [text] {
        std::string x, y;
        bool found = LuaGlobal("ScriptedWorldPlates_FoundX", x) && LuaGlobal("ScriptedWorldPlates_FoundY", y);
        Check(found, "the plate is shown");

        if (found) {
            Mouse(strtof(x.c_str(), nullptr), strtof(y.c_str(), nullptr));
        }
    });
}

// Packet_MSG_RAID_TARGET_UPDATE: not the full list, who set it, the icon, the unit.
static void SendIcon(uint8_t icon, uint64_t guid) {
    Out out;
    out.U8(0).U64(g_server.player.guid).U8(icon).U64(guid);
    out.Send(MSG_RAID_TARGET_UPDATE);
}

static void CheckEntities(const char* when) {
    Check(Entities() == ObjectsInManager() + ObjectsOutOfRange(), "%s: %u entities for %u objects in range and %u out of range", when, Entities(), ObjectsInManager(), ObjectsOutOfRange());
}

// Before anybody is there: the models are read, the camera stands still.
static void StepsKeepers(Script& script) {
    script.After(1000, "the keepers of the models arrive", MakeKeepers);
    script.When("their models are read", [] { return Loaded(s_keepers) && ClntObjMgrGetActivePlayerObj() && ClntObjMgrGetActivePlayerObj()->GetObjectModel() && ClntObjMgrGetActivePlayerObj()->GetObjectModel()->IsLoaded(0, 0); }, 60000);
    script.After(5000, "the world around is there", [] {});
    Align(script);
    Step(script, 200, "the addon writes down what is there before anybody comes", LookAgain);
}

static void ScenePlates(Script& script) {
    BuildPlayer(0, 1519, PLACE[0], PLACE[1], PLACE[2], PLACE[3]);
    s_place = PLACE;
    StepsEnterWorld(script);
    script.After(500, "no plate is asked for yet", [] {
        std::string loaded;
        Check(LuaGlobal("ScriptedWorldPlates_Loaded", loaded) && loaded == "loaded", "the addon ScriptedWorldPlates is loaded (run.sh --addon <tools/scripted-world/addon/ScriptedWorldPlates>)");
        Set("nameplateShowEnemies", false);
        Set("nameplateShowFriends", false);
        Set("nameplateAllowOverlap", true);
        Set("showVKeyCastbar", true);
        RunLua("CloseAllWindows()");
    });
    StepsKeepers(script);

    // ---- The settings.
    Step(script, 1500, "people arrive, with the plates switched off", [] {
        MakePeople();
        SendPeople();
    });
    Step(script, 300, "the plates of enemies are switched on", [] {
        Check(Shown() == 0, "%u plates are shown, of 0", Shown());
        Set("nameplateShowEnemies", true);
    });
    Step(script, 300, "the plates of friends are switched on", [] {
        Trace("%u plates are shown", Shown());
        Set("nameplateShowFriends", true);
    });

    for (const char* setting : { "nameplateShowEnemyPets", "nameplateShowEnemyGuardians", "nameplateShowEnemyTotems", "nameplateShowFriendlyPets", "nameplateShowFriendlyGuardians", "nameplateShowFriendlyTotems" }) {
        std::string text = std::string(setting) + " is switched off";
        Step(script, 150, text.c_str(), [setting] {
            Trace("%u plates are shown", Shown());
            Set(setting, false);
        });
    }

    Step(script, 150, "these settings are switched on again, all at once", [] {
        for (const char* setting : { "nameplateShowFriendlyTotems", "nameplateShowEnemyPets", "nameplateShowFriendlyGuardians", "nameplateShowEnemyTotems", "nameplateShowFriendlyPets", "nameplateShowEnemyGuardians" }) {
            Set(setting, true);
        }
    });
    Step(script, 150, "the plates of enemies are switched off", [] { Set("nameplateShowEnemies", false); });
    Step(script, 150, "the plates of enemies are switched on, those of friends off", [] {
        Set("nameplateShowEnemies", true);
        Set("nameplateShowFriends", false);
    });
    Step(script, 150, "the plates of friends are switched on again", [] { Set("nameplateShowFriends", true); });
    Step(script, 300, "the bars take the colour of the class", [] { Set("ShowClassColorInNameplate", true); });
    Step(script, 300, "and leave it", [] { Set("ShowClassColorInNameplate", false); });
    Step(script, 200, "the interface is hidden", [] { RunLua("SetUIVisibility(false)"); });
    Step(script, 200, "the interface is shown again", [] { RunLua("SetUIVisibility(true)"); });

    // ---- What a plate shows of its unit.
    Step(script, 300, "the character takes the middle raider as its target", [] { Target(s_middle); });
    Step(script, 300, "the character takes the guard as its target", [] { Target(s_guard); });
    Step(script, 300, "the near raider loses health", [] { Change(s_near, F_UNIT_HEALTH, 7000); });
    Step(script, 200, "it gains some, its greatest health falls", [] {
        s_near.Set(F_UNIT_MAXHEALTH, 9000);
        s_near.Set(F_UNIT_HEALTH, 8000);
        Update().Values(s_near, { F_UNIT_HEALTH, F_UNIT_MAXHEALTH }).Send();
    });
    Step(script, 200, "the deep raider gains two levels", [] { Change(s_deep, F_UNIT_LEVEL, 82); });
    Step(script, 200, "the character gains a level", [] { Change(g_server.player, F_UNIT_LEVEL, 81); });
    Step(script, 200, "the quiet beast becomes a monster", [] { Change(s_quiet, F_UNIT_FACTIONTEMPLATE, FACTION_MONSTER); });
    Step(script, 200, "the guard becomes a monster, the near raider a friend", [] {
        Change(s_guard, F_UNIT_FACTIONTEMPLATE, FACTION_MONSTER);
        Change(s_near, F_UNIT_FACTIONTEMPLATE, FACTION_FRIENDLY);
    });
    Step(script, 200, "both go back to what they were", [] {
        Change(s_guard, F_UNIT_FACTIONTEMPLATE, FACTION_FRIENDLY);
        Change(s_near, F_UNIT_FACTIONTEMPLATE, FACTION_MONSTER);
    });
    Step(script, 200, "the enemy player takes the mind of the middle raider", [] {
        s_middle.SetGuid(F_UNIT_CHARMEDBY, s_enemy.guid);
        Update().Values(s_middle, { F_UNIT_CHARMEDBY, static_cast<uint16_t>(F_UNIT_CHARMEDBY + 1) }).Send();
    });
    Step(script, 200, "and gives it back", [] {
        s_middle.SetGuid(F_UNIT_CHARMEDBY, 0);
        Update().Values(s_middle, { F_UNIT_CHARMEDBY, static_cast<uint16_t>(F_UNIT_CHARMEDBY + 1) }).Send();
    });
    Step(script, 200, "the skull goes on the middle raider, the star on the near one", [] {
        SendIcon(7, s_middle.guid);
        SendIcon(0, s_near.guid);
    });
    Step(script, 200, "the skull goes to the deep raider, the star goes away", [] {
        SendIcon(7, s_deep.guid);
        SendIcon(0, 0);
    });
    Step(script, 200, "the middle raider takes the look of another", [] { Change(s_middle, F_UNIT_DISPLAYID, s_near.Get(F_UNIT_DISPLAYID)); });
    Step(script, 200, "the giant doubles in size", [] {
        s_giant.SetFloat(F_SCALE, 2.0f);
        Update().Values(s_giant, { F_SCALE }).Send();
    });

    // ---- Casts: the plate of the target shows them.
    Step(script, 400, "the middle raider, now the target, starts a cast of 1 s", [] {
        Target(s_middle);
        SendSpellStart(s_middle.guid, 0, SPELL_FIREBALL, 1000, s_guard.guid);
    });
    Step(script, 1800, "the time of the cast ends, and its bar fades", [] {});
    Step(script, 200, "it starts a cast of 3 s", [] { SendSpellStart(s_middle.guid, 0, SPELL_FIREBALL, 3000, s_guard.guid); });
    Step(script, 200, "another unit becomes the target in the middle of it", [] { Target(s_near); });
    Step(script, 200, "the caster becomes the target again", [] { Target(s_middle); });
    Step(script, 300, "the cast is interrupted", [] { SendSpellFailure(s_middle.guid, 0, SPELL_FIREBALL, static_cast<uint8_t>(SpellCastResult::SPELL_FAILED_INTERRUPTED)); });
    Step(script, 200, "the target channels a spell of 3 s", [] {
        SetChannelFields(s_middle, SPELL_DRAIN_LIFE, s_guard.guid);
        SendChannelStart(s_middle.guid, SPELL_DRAIN_LIFE, 3000);
    });
    Step(script, 300, "the channel is cut to 100 ms", [] { SendChannelUpdate(s_middle.guid, 100); });
    Step(script, 200, "the channel ends", [] {
        SendChannelUpdate(s_middle.guid, 0);
        SetChannelFields(s_middle, 0, 0);
    });
    Step(script, 200, "the target starts a cast, and its plate goes and returns with the setting", [] {
        SendSpellStart(s_middle.guid, 0, SPELL_FIREBALL, 3000, s_guard.guid);
        Set("nameplateShowEnemies", false);
    });
    Step(script, 200, "the setting is on again", [] { Set("nameplateShowEnemies", true); });

    // ---- Places.
    Step(script, 1300, "the near and the deep raider change places, the distant one walks up to 30 yards", [] {
        Walk(s_near, 20.0f, 2.0f, 1200);
        Walk(s_deep, 6.0f, -2.0f, 1200);
        Walk(s_distant, 30.0f, 1.0f, 1200);
    });
    Step(script, 1300, "the same with plates that may not overlap", [] {
        Set("nameplateAllowOverlap", false);
        Walk(s_near, 6.0f, -2.0f, 1200);
        Walk(s_deep, 20.0f, 2.0f, 1200);
        Walk(s_distant, 46.0f, 0.0f, 1200);
    });
    Step(script, 600, "the camera turns for 400 ms, plates that may not overlap", [] { Turn(18.0f, 400); });
    Step(script, 600, "plates may overlap again, the camera turns back", [] {
        Set("nameplateAllowOverlap", true);
        Turn(-18.0f, 400);
    });

    // ---- Units go: the target, the one under the mouse, both.
    MouseOver(script, "Deep Raider");
    Step(script, 300, "the unit under the mouse is destroyed", [] { SendDestroy(s_deep.guid, false); });
    Step(script, 300, "it is made again", [] { Update().Create(s_deep, true).Send(); });
    MouseOver(script, "Quiet Beast");
    Step(script, 300, "the unit under the mouse goes out of range", [] { Update().OutOfRange({ s_quiet.guid }).Send(); });
    Step(script, 300, "it returns", [] {
        Check(InLazyList(s_quiet.guid), "it waited out of range");
        Update().Create(s_quiet).Send();
    });
    MouseOver(script, "Middle Raider");
    Step(script, 300, "the target, under the mouse, dies", [] { Change(s_middle, F_UNIT_HEALTH, 0); });
    Step(script, 300, "it lives again", [] { Change(s_middle, F_UNIT_HEALTH, 12000); });
    Step(script, 300, "it is destroyed", [] { SendDestroy(s_middle.guid, true); });
    Step(script, 300, "it is made again; the near raider becomes the target", [] {
        Update().Create(s_middle, true).Send();
        Target(s_near);
    });
    Step(script, 300, "the target goes out of range", [] { Update().OutOfRange({ s_near.guid }).Send(); });
    Step(script, 300, "it returns and becomes the target", [] {
        Update().Create(s_near).Send();
    });
    Step(script, 300, "the target goes out of range and returns in one message", [] {
        Target(s_near);
        Update().OutOfRange({ s_near.guid }).Create(s_near, true).Send();
    });
    Step(script, 300, "all the raiders go out of range, the guard dies", [] {
        Update().OutOfRange({ s_middle.guid, s_near.guid, s_deep.guid, s_giant.guid }).Send();
        Change(s_guard, F_UNIT_HEALTH, 0);
    });
    Step(script, 300, "they return in another order", [] {
        Update().Create(s_giant).Create(s_deep).Create(s_near).Create(s_middle).Send();
        Change(s_guard, F_UNIT_HEALTH, 12000);
    });
    Step(script, 200, "the mouse leaves the plates", [] { Mouse(0.5f, 0.97f); });

    // ---- 40 plates.
    Step(script, 400, "the people go, 40 units arrive", [] {
        std::vector<uint64_t> gone;

        for (const Thing* thing : People()) {
            gone.push_back(thing->guid);
        }

        Update().OutOfRange(gone).Send();
        MakeCrowd(40);
    });
    Step(script, 100, "all of them have a plate", [] { Check(Shown() == 40, "%u plates are shown, of 40", Shown()); });
    Step(script, 400, "their plates may not overlap", [] { Set("nameplateAllowOverlap", false); });
    Step(script, 400, "ten of them walk", [] {
        for (uint32_t i = 0; i < 10; i++) {
            Walk(s_crowd[4 * i], 14.0f + static_cast<float>(i % 3), 6.0f - 1.3f * static_cast<float>(i), 1000);
        }
    });
    Step(script, 300, "the camera turns", [] { Turn(-10.0f, 200); });
    Step(script, 700, "their plates may overlap, the camera turns back", [] {
        Set("nameplateAllowOverlap", true);
        Turn(10.0f, 200);
    });
    MouseOver(script, "Crowd 21");
    Step(script, 300, "one of them becomes the target, another dies, two are destroyed, two go out of range", [] {
        Target(s_crowd[15]);
        Change(s_crowd[16], F_UNIT_HEALTH, 0);
        SendDestroy(s_crowd[0].guid, false);
        SendDestroy(s_crowd[21].guid, false);
        Update().OutOfRange({ s_crowd[5].guid, s_crowd[39].guid }).Send();
    });
    Step(script, 300, "the two return", [] { Update().Create(s_crowd[39]).Create(s_crowd[5]).Send(); });
    script.After(50, "the lines are read before the interface goes", [] {
        Drain();
        CheckEntities("before the interface is loaded again");
        RunLua("ScriptedWorldPlates_Loaded = nil");
        RunLua("ReloadUI()");
    });

    // ---- The interface is new, and so are the plates.
    script.When("the interface is loaded again", [] {
        std::string loaded;
        return LuaGlobal("ScriptedWorldPlates_Loaded", loaded) && loaded == "loaded";
    }, 60000, SetShown);
    script.After(3000, "how long the interface takes is not the same in two runs: what the new addon saw until now is not compared", [] {
        Check(Shown() == 37, "%u plates are shown, of 37", Shown());
        CheckEntities("after the interface was loaded again");
    });
    Align(script);
    Step(script, 200, "the new addon writes everything down", LookAgain);
    Step(script, 200, "one of them becomes the target", [] { Target(s_crowd[10]); });
    MouseOver(script, "Crowd 11");
    Step(script, 300, "the enemies' plates go and return in the new interface", [] { Set("nameplateShowEnemies", false); });
    Step(script, 300, "they return", [] { Set("nameplateShowEnemies", true); });
    Step(script, 400, "the camera turns", [] { Turn(10.0f, 300); });

    // ---- Another map, with plates shown, a target, and one under the mouse.
    script.After(50, "the server moves the character to another map", [] {
        RunLua("ScriptedWorldPlates_Since = GetTime()");
        s_place = OTHER_PLACE;
        ServerChangeMap(1, OTHER_PLACE[0], OTHER_PLACE[1], OTHER_PLACE[2], OTHER_PLACE[3]);
    });
    script.When("the character is on the other map", [] { return InWorld() && MapOfManager() == 1 && HasObject(g_server.player.guid); }, 120000, [] {
        Drain();
        CheckEntities("on the other map");
    });
    StepsKeepers(script);
    Step(script, 1500, "people arrive there", [] {
        Check(Shown() == 0, "%u plates of the other map are still shown, of 0", Shown());
        MakePeople();
        SendPeople();
    });
    Step(script, 300, "the near raider becomes the target and casts", [] {
        Target(s_near);
        SendSpellStart(s_near.guid, 0, SPELL_FIREBALL, 5000, s_guard.guid);
    });
    MouseOver(script, "Middle Raider");
    Step(script, 200, "one goes out of range, the character leaves with plates shown", [] {
        Update().OutOfRange({ s_deep.guid }).Send();
        Check(Shown() > 8, "%u plates are shown, more than 8", Shown());
    });
    StepsLogout(script);

    // ---- The same character again.
    script.After(500, "enter the world again", [] { RunLua("SelectCharacter(1) EnterWorld()"); });
    script.When("the character is in the world again", InWorld, 300000, SetShown);
    StepsKeepers(script);
    Step(script, 1500, "people arrive once more", [] {
        MakePeople();
        SendPeople();
    });
    Step(script, 200, "they are looked at", [] {
        Check(Shown() > 8, "%u plates are shown, more than 8", Shown());
        Check(s_boxesSeen > 0, "the plates of units were looked at in their entities");
        Log("the plate of a unit was looked at %u times", s_boxesSeen);
    });
    StepsLogout(script);
    StepsQuit(script);
}

static SceneEntry s_plates("plates", "name plates as an addon sees them, each frame: units that come, go, die, return, walk, are targeted, cast; the settings; 40 plates; the interface loaded again; another map", ScenePlates);

// ---- Scene "plate-load": what the plates of units cost. It checks nothing: its numbers go to the log, not to the
// trace, and are not the same in two runs.

// The linker's --wrap: the two passes of the world frame over the units and over the plates come here.
struct Pass {
    uint64_t ticks = 0;
    uint32_t calls = 0;
};

static Pass s_unitPass, s_platePass;

static uint64_t Ticks() {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return static_cast<uint64_t>(now.QuadPart);
}

extern "C" void __real__ZN5Units11PostAnimateE4UnitP12CGWorldFrame(Unit unit, CGWorldFrame* worldFrame);
extern "C" void __real__ZN5Units24UnitNameplatesRepositionEP12CGWorldFrame(CGWorldFrame* worldFrame);

extern "C" void __wrap__ZN5Units11PostAnimateE4UnitP12CGWorldFrame(Unit unit, CGWorldFrame* worldFrame) {
    uint64_t start = Ticks();
    __real__ZN5Units11PostAnimateE4UnitP12CGWorldFrame(unit, worldFrame);
    s_unitPass.ticks += Ticks() - start;
    s_unitPass.calls++;
}

extern "C" void __wrap__ZN5Units24UnitNameplatesRepositionEP12CGWorldFrame(CGWorldFrame* worldFrame) {
    uint64_t start = Ticks();
    __real__ZN5Units24UnitNameplatesRepositionEP12CGWorldFrame(worldFrame);
    s_platePass.ticks += Ticks() - start;
    s_platePass.calls++;
}

static uint32_t s_passClock;

static void PassesStart() {
    s_unitPass = {};
    s_platePass = {};
    s_passClock = ClockNow();
    FramesStart();
}

static void PassesEnd(const char* what) {
    LARGE_INTEGER frequency;
    QueryPerformanceFrequency(&frequency);
    // The two readings of the clock around each call are in its time: they are measured here and taken off.
    uint64_t start = Ticks();

    for (uint32_t i = 0; i < 100000; i++) {
        Ticks();
    }

    double reading = static_cast<double>(Ticks() - start) / 100000.0;
    double perTick = 1e6 / static_cast<double>(frequency.QuadPart);
    double frames = static_cast<double>((ClockNow() - s_passClock) * 3 / 50);
    double units = (static_cast<double>(s_unitPass.ticks) - reading * s_unitPass.calls) * perTick;
    double plates = (static_cast<double>(s_platePass.ticks) - reading * s_platePass.calls) * perTick;

    if (frames > 0.0) {
        Log("measure: %s, %u plates shown: units %.2f us a frame (%.0f units, %.1f ns each), plates placed %.2f us a frame (in %.0f%% of the frames)", what, Shown(), units / frames, s_unitPass.calls / frames,
            s_unitPass.calls ? units * 1000.0 / s_unitPass.calls : 0.0, plates / frames, 100.0 * s_platePass.calls / frames);
    }

    FramesEnd(what);
}

static uint64_t s_memoryBefore, s_memoryUnits;

// `degrees`: how far the camera turns meanwhile.
static void Measure(Script& script, const char* what, float degrees = 0.0f) {
    script.After(1000, what, [degrees] {
        if (degrees != 0.0f) {
            Turn(degrees, 4000);
        }

        PassesStart();
    });
    script.After(4000, "the numbers", [what] { PassesEnd(what); });
}

static void ScenePlateLoad(Script& script) {
    BuildPlayer(0, 1519, PLACE[0], PLACE[1], PLACE[2], PLACE[3]);
    s_place = PLACE;
    StepsEnterWorld(script);
    script.After(1000, "the plates are off, the keepers of the models arrive", [] {
        Set("nameplateShowEnemies", false);
        Set("nameplateShowFriends", false);
        Set("nameplateAllowOverlap", true);
        MakeKeepers();
    });
    script.When("their models are read", [] { return Loaded(s_keepers); }, 60000);
    script.After(5000, "200 units arrive", [] {
        s_memoryBefore = MemoryNow();
        MakeCrowd(200);
    });
    Measure(script, "200 units, the plates off");
    script.After(1000, "the plates are switched on", [] {
        s_memoryUnits = MemoryNow();
        Log("measure: 200 units without plates: %d bytes each", static_cast<int32_t>((static_cast<int64_t>(s_memoryUnits) - static_cast<int64_t>(s_memoryBefore)) / 200));
        Set("nameplateShowEnemies", true);
        Set("nameplateShowFriends", true);
    });
    Measure(script, "200 units with their plates, nothing moves");
    script.After(1000, "the plates are switched off, 20 times on and off", [] {
        uint32_t shown = Shown();
        Log("measure: %u plates: %d bytes more for each", shown, shown ? static_cast<int32_t>((static_cast<int64_t>(MemoryNow()) - static_cast<int64_t>(s_memoryUnits)) / static_cast<int64_t>(shown)) : 0);
        PassesStart();
    });

    for (uint32_t round = 0; round < 20; round++) {
        script.After(100, "off", [] { Set("nameplateShowEnemies", false); });
        script.After(100, "on", [] { Set("nameplateShowEnemies", true); });
    }

    script.After(100, "the numbers", [] { PassesEnd("200 units whose plates go and return every 100 ms"); });
    script.After(1000, "160 of the units are destroyed", [] {
        for (uint32_t i = 40; i < s_crowd.size(); i++) {
            SendDestroy(s_crowd[i].guid, false);
        }
    });
    Measure(script, "40 units with their plates, nothing moves");
    Measure(script, "40 units with their plates, the camera turns", 18.0f);
    script.After(1000, "plates may not overlap", [] { Set("nameplateAllowOverlap", false); });
    Measure(script, "40 units with plates that may not overlap, the camera turns back", -18.0f);
    script.After(1000, "plates may overlap again", [] { Set("nameplateAllowOverlap", true); });
    script.After(1000, "the units are destroyed", [] {
        for (uint32_t i = 0; i < 40; i++) {
            SendDestroy(s_crowd[i].guid, false);
        }
    });
    script.After(3000, "they are gone", [] {
        Log("measure: after the 200 units: %d bytes more than before them", static_cast<int32_t>(static_cast<int64_t>(MemoryNow()) - static_cast<int64_t>(s_memoryBefore)));
    });
    StepsLogout(script);
    StepsQuit(script);
}

static SceneEntry s_plateLoad("plate-load", "200 units with and without their plates, then 40: memory, time of the passes over the units and over the plates, in the log", ScenePlateLoad);
