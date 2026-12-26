#include "tools/scripted-world/ScriptedWorld.h"

#include "engine/models/M2Model.h"
#include "game/data/dbc/DBClient.h"
#include "game/ecs/Ecs.h"
#include "game/data/records/TransportAnimationRec.h"
#include "game/data/records/VehicleRec.h"
#include "game/entities/game-objects/GameObjects.h"
#include "game/entities/manager/CClientObjCreate.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/movement/MovementGlobals.h"
#include "game/entities/movement/Movement_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/units/Types.h"
#include <cstdint>
#include "engine/math/C3Vector.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitFacing.h"
#include "game/entities/units/UnitMotion.h"
#include "game/entities/units/UnitMoves.h"
#include "game/entities/units/UnitState.h"
#include "game/network/Types.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/input/InputControl.h"
#include "game/ui/input/Types.h"
#include "game/world/map/CMap.h"
#include "tools/scripted-world/Fields.h"
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <map>

// Scenes "moves-1" to "moves-4": where objects are and how they move, in four parts that each run alone. The character
// walks, runs, backs, strafes, turns, jumps and falls by its keys, and is rooted, sped up, knocked back and teleported
// by the server; other players and creatures do the same by the messages of the server, follow paths of every kind,
// turn to each other, die and live again; a lift and a vehicle carry riders; the character takes a flight, changes map
// on a lift, leaves and comes back.
//
// What is written is bits, not rounded numbers: the place, the facing, the scale and the transport of each object, the
// state of its movement, and every message the client sends. A sum of the places of every object is kept in each frame
// and written with them, so that a frame that differs shows even when nothing is written in it.
//
// Two runs write the same bytes because the clock is the scene's: a wait for files (models, a map) takes a number of
// frames that is not the same in two runs, so after each such wait the clock is set to a fixed time, and from there on
// every frame has its time. Nothing moves while the clock is set.

static const uint32_t MAP = 0;
static const uint32_t ZONE = 1519;
// A square of a city, where the other scenes are: the map of the corner of the screen has one picture there.
static const float PLACE[4] = { -8833.38f, 628.63f, 94.01f, 0.6f };
static const uint32_t OTHER_MAP = 1;
static const float OTHER_PLACE[4] = { 1629.36f, -4373.39f, 31.26f, 3.5f };


static const float* s_place = PLACE;
static float s_ground;
static Thing s_walker, s_swimmer, s_runner, s_flyer, s_circler, s_left, s_right, s_jumper;
static std::vector<Thing*> s_watched;
static uint32_t s_alignments;
static uint32_t s_counter;

// A point in front of where the character arrived, `front` yards away and `side` to its left.
static void At(float front, float side, float& x, float& y) {
    x = s_place[0] + front * cosf(s_place[3]) - side * sinf(s_place[3]);
    y = s_place[1] + front * sinf(s_place[3]) + side * cosf(s_place[3]);
}

static uint32_t Bits(float value) {
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static CGObject_C* ObjectOf(uint64_t guid) {
    return ClntObjMgrObjectPtr(WOWGUID{ guid }, TYPE_OBJECT, __FILE__, __LINE__);
}

static Unit UnitOf(uint64_t guid) {
    return Unit::Find(WOWGUID{ guid });
}

static Unit Self() {
    return UnitOf(g_server.player.guid);
}

static std::string NameOf(uint64_t guid) {
    if (!guid) {
        return "nothing";
    }

    if (guid == g_server.player.guid) {
        return "the character";
    }

    for (const Thing* thing : s_watched) {
        if (thing->guid == guid) {
            return thing->name;
        }
    }

    char text[32];
    snprintf(text, sizeof(text), "a stranger %08X", static_cast<uint32_t>(guid));
    return text;
}

// ---- What the checks need of the client: silent unless they fail.

static uint32_t s_silentChecks;
static uint32_t s_placesChecked;

template <typename... Args>
static void Fault(bool ok, const char* format, Args... args) {
    s_silentChecks++;

    if (!ok) {
        Check(false, format, args...);
    }
}

static void EachObject(const std::function<void(CGObject_C*, bool)>& look) {
    ObjectMgr* mgr = ClntObjMgrGetCurrent();

    if (!mgr) {
        return;
    }

    for (CGObject_C* object = mgr->m_objects.Head(); object; object = mgr->m_objects.Next(object)) {
        look(object, true);
    }

    for (CGObject_C* object = mgr->m_lazyCleanupObjects.Head(); object; object = mgr->m_lazyCleanupObjects.Next(object)) {
        look(object, false);
    }
}

// What an object needs comes from its kind; what it has is asked of its entity. A unit, in range or not, has the boxes
// every unit has from its birth, and they are the ones its pointers name; nothing else has them, and there are as many
// boxes as units.
static void CheckBoxes() {
    static uint32_t units, players;
    units = 0;
    players = 0;
    EachObject([](CGObject_C* object, bool inRange) {
        std::string name = NameOf(object->m_obj->m_guid.m_guid);
        Fault(object->m_entity != 0, "%s has an entity", name.c_str());
        bool needed = (object->m_obj->m_type & TYPE_UNIT) != 0;
        bool isPlayer = (object->m_obj->m_type & TYPE_PLAYER) != 0;
        units += needed ? 1 : 0;
        players += isPlayer ? 1 : 0;
        const void* facing = Ecs::BoxOf(object->m_entity, Ecs::BOX_FACING);
        Fault((facing != nullptr) == needed, "%s %s a box of facing", name.c_str(), needed ? "has" : "has not");

        const void* movement = Ecs::BoxOf(object->m_entity, Ecs::BOX_MOVEMENT);
        Fault((movement != nullptr) == needed, "%s %s a box of movement", name.c_str(), needed ? "has" : "has not");

        const void* state = Ecs::BoxOf(object->m_entity, isPlayer ? Ecs::BOX_PLAYER : Ecs::BOX_UNIT);
        Fault((state != nullptr) == needed, "%s %s the state of a unit", name.c_str(), needed ? "has" : "has not");
        Fault(!Ecs::BoxOf(object->m_entity, isPlayer ? Ecs::BOX_UNIT : Ecs::BOX_PLAYER), "%s has the state of its own kind alone", name.c_str());
        Unit unit = Unit::From(object);
        Fault(static_cast<bool>(unit) == needed, "%s %s a unit by its handle", name.c_str(), needed ? "is" : "is not");

        if (needed && unit) {
            Fault(state == &unit.State(), "the state of %s is the box of its entity", name.c_str());
            Fault(facing == unit.State().m_facing, "the facing of %s is the box of its entity", name.c_str());
            Fault(movement == unit.State().m_movement, "the movement of %s is the box of its entity", name.c_str());
            Fault(unit.State().m_movement && unit.State().m_movement->m_unit == unit, "the movement of %s names it", name.c_str());
        }
    });
    Fault(Ecs::BoxCount(Ecs::BOX_MOVEMENT) == units, "%u boxes of movement for %u units", Ecs::BoxCount(Ecs::BOX_MOVEMENT), units);
    Fault(Ecs::BoxCount(Ecs::BOX_UNIT) == units - players, "%u states of units for %u units that are no player", Ecs::BoxCount(Ecs::BOX_UNIT), units - players);
    Fault(Ecs::BoxCount(Ecs::BOX_PLAYER) == players, "%u states of players for %u players", Ecs::BoxCount(Ecs::BOX_PLAYER), players);
    Fault(Ecs::BoxCount(Ecs::BOX_FACING) == units, "%u boxes of facing for %u units", Ecs::BoxCount(Ecs::BOX_FACING), units);
    Fault(Entities() == ObjectsInManager() + ObjectsOutOfRange(), "%u entities for %u objects in range and %u out of range", Entities(), ObjectsInManager(), ObjectsOutOfRange());
}

static void CheckNothingLeft() {
    Log("measure: %u silent checks until now, %u of them of a place written", s_silentChecks, s_placesChecked);
    Fault(s_placesChecked > 1000, "the places written were looked at (%u times)", s_placesChecked);

    for (uint32_t box = 0; box < Ecs::NUM_BOXES; box++) {
        Fault(Ecs::BoxCount(static_cast<Ecs::Box>(box)) == 0, "no box of kind %u is left once the character is out of the world: %u", box, Ecs::BoxCount(static_cast<Ecs::Box>(box)));
    }
}

// ---- The sum of the frames: every object in range, at the end of the world update of each frame.

static uint64_t s_sum;
static uint64_t s_frameSum;
static uint32_t s_frameTime;
static uint32_t s_framesSummed;
static const ext_api* s_table;

static uint64_t Mix(uint64_t sum, uint64_t value) {
    sum ^= value + 0x9E3779B97F4A7C15ull + (sum << 6) + (sum >> 2);
    return sum * 0x100000001B3ull;
}

static void FoldFrame() {
    if (s_frameTime) {
        s_sum = Mix(s_sum, s_frameSum);
        s_framesSummed++;
    }

    s_frameSum = 0;
    s_frameTime = 0;
}

static uint64_t PlaceSum(CGObject_C* object) {
    C3Vector position = object->GetPosition();
    uint64_t sum = Mix(object->m_obj->m_guid.m_guid, Bits(position.x));
    sum = Mix(sum, Bits(position.y));
    sum = Mix(sum, Bits(position.z));
    sum = Mix(sum, Bits(object->GetFacing()));
    sum = Mix(sum, Bits(object->GetScale()));
    return Mix(sum, object->GetTransportGUID());
}

// The time of the real clock from the last call at AfterNetwork to the first at AfterMove: the movement of a frame.
static bool s_timed;
static bool s_moveSeen;
static std::chrono::steady_clock::time_point s_networkAt;
static uint64_t s_moveNs;
static uint32_t s_moveFrames;

static void AtPhase(const ext_rows* rows) {
    uint32_t phase = *static_cast<const uint32_t*>(rows->user);

    if (s_timed && phase == Ecs::PHASE_AFTER_MOVE && !s_moveSeen) {
        s_moveSeen = true;
        s_moveNs += static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - s_networkAt).count());
        s_moveFrames++;
    }

    for (uint32_t row = 0; row < rows->count; row++) {
        const ext_guid* guid = EXT_AT(const ext_guid, rows->columns[0], row);
        CGObject_C* object = ObjectOf(guid->guid);

        if (!object || object->IsA(TYPE_ITEM)) {
            continue;
        }

        // The place written for the object is the one it has: at the end of movement, and from the end of the world
        // update to the end of the frame.
        if (phase == Ecs::PHASE_AFTER_MOVE || phase >= Ecs::PHASE_UPDATE) {
            static const char* const names[Ecs::NUM_PHASES] = { "BeginFrame", "AfterNetwork", "AfterMove", "BeforeCamera", "Update", "AfterEntities", "AfterAnimate" };
            const ext_transform* place = Ecs::TransformOf(object->m_entity);
            C3Vector position = object->GetPosition();
            bool same = place && Bits(place->x) == Bits(position.x) && Bits(place->y) == Bits(position.y) && Bits(place->z) == Bits(position.z) && Bits(place->facing) == Bits(object->GetFacing())
                && Bits(place->scale) == Bits(object->GetScale()) && place->transport == object->GetTransportGUID();
            s_placesChecked++;
            Fault(same, "at %s the place written for %s is the one it has: %08X %08X %08X facing %08X, it has %08X %08X %08X facing %08X", names[phase], NameOf(guid->guid).c_str(), place ? Bits(place->x) : 0,
                place ? Bits(place->y) : 0, place ? Bits(place->z) : 0, place ? Bits(place->facing) : 0, Bits(position.x), Bits(position.y), Bits(position.z), Bits(object->GetFacing()));
        }

        if (phase == Ecs::PHASE_UPDATE) {
            if (s_frameTime != ClockNow()) {
                FoldFrame();
                s_frameTime = ClockNow();
            }

            // Each object adds its own: the order of the rows does not count.
            s_frameSum += PlaceSum(object);
        }
    }

    if (phase == Ecs::PHASE_AFTER_NETWORK) {
        s_moveSeen = false;
        s_networkAt = std::chrono::steady_clock::now();
    }
}

static void WatchPhases() {
    if (s_table) {
        return;
    }

    static const char* const names[Ecs::NUM_PHASES] = { "BeginFrame", "AfterNetwork", "AfterMove", "BeforeCamera", "Update", "AfterEntities", "AfterAnimate" };
    s_table = Ecs::Open("moves");
    Check(s_table != nullptr, "the scene has a table of the entities");

    if (!s_table) {
        return;
    }

    static uint32_t phases[Ecs::NUM_PHASES];
    ext_term term = { s_table->component_find(s_table, "client.Guid.1"), EXT_READ, 0 };

    for (uint32_t phase = Ecs::PHASE_AFTER_NETWORK; phase < Ecs::NUM_PHASES; phase++) {
        char name[48];
        phases[phase] = phase;
        snprintf(name, sizeof(name), "moves.%s", names[phase]);
        int32_t made = s_table->system_create(s_table, name, s_table->phase(s_table, names[phase]), &term, 1, AtPhase, &phases[phase]);
        Check(made == EXT_OK, "the scene is called at %s", names[phase]);
    }
}

// ---- What is written.

static void ShowObject(const char* name, CGObject_C* object) {
    C3Vector position = object->GetPosition();
    C3Vector raw = object->GetRawPosition();
    Trace("  %s: at %08X %08X %08X (%.3f %.3f %.3f) raw %08X %08X %08X facing %08X raw %08X scale %08X on %s", name, Bits(position.x), Bits(position.y), Bits(position.z), position.x, position.y, position.z,
        Bits(raw.x), Bits(raw.y), Bits(raw.z), Bits(object->GetFacing()), Bits(object->GetRawFacing()), Bits(object->GetScale()), NameOf(object->GetTransportGUID()).c_str());

    if (!object->IsA(TYPE_UNIT)) {
        return;
    }

    Unit unit = Unit::From(object);
    const CMovement_C* movement = unit.State().m_movement;
    Trace("    moves: flags %08X %04X seat %u speed %08X fall %u from %08X anchor %08X %08X %08X %08X pitch %08X path %s, queued %s, smooth %08X shown %08X, health %u", movement->m_flags, movement->m_moveFlags2,
        movement->m_transportSeat, Bits(movement->m_currentSpeed), movement->m_fallTimeMs, Bits(movement->m_fallStartZ), Bits(movement->m_anchorPos.x), Bits(movement->m_anchorPos.y), Bits(movement->m_anchorPos.z),
        Bits(movement->m_anchorFacing), Bits(movement->m_pitch), movement->m_spline ? "yes" : "no", movement->m_moveQueue.Head() ? "yes" : "no", Bits(Units::GetSmoothFacing(unit)), Bits(unit->GetRenderFacing()),
        unit.Fields().unitFieldHealth);
}

static void Show() {
    FoldFrame();
    Trace("  frames %u sum %016llX, active mover %s", s_framesSummed, static_cast<unsigned long long>(s_sum), NameOf(Units::s_activeMover.m_guid).c_str());

    if (CGObject_C* self = ObjectOf(g_server.player.guid)) {
        ShowObject("the character", self);
    }

    for (const Thing* thing : s_watched) {
        CGObject_C* object = ObjectOf(thing->guid);

        if (object) {
            ShowObject(thing->name.c_str(), object);
        } else {
            Trace("  %s: %s", thing->name.c_str(), InLazyList(thing->guid) ? "out of range" : "not there");
        }
    }

    CheckBoxes();
}

// ---- The clock of the scene.

// Every unit of the scene in range has its models read from the disk: the box a unit collides with comes from them.
static bool Loaded() {
    std::vector<uint64_t> guids = { g_server.player.guid };

    for (const Thing* thing : s_watched) {
        guids.push_back(thing->guid);
    }

    for (uint64_t guid : guids) {
        CGObject_C* object = ObjectOf(guid);

        if (!object) {
            continue;
        }

        CM2Model* model = object->GetObjectModel();

        // A unit has a model; a game object may be drawn by something else.
        if (model ? !model->IsLoaded(0, 1) : object->IsA(TYPE_UNIT)) {
            return false;
        }

        if (object->IsA(TYPE_UNIT)) {
            CM2Model* shown = Unit::From(object)->GetModel();

            if (!shown || !shown->IsLoaded(0, 1)) {
                return false;
            }
        }
    }

    return true;
}

// After a wait whose length is not the same in two runs: the models, then a fixed time on the clock.
static void Align(Script& script) {
    script.After(100, "the client took it", [] {});
    script.When("the models asked for are read", Loaded, 60000);
    script.After(1500, "everything stands still", [] {});
    script.After(0, "the clock is set", [] {
        uint32_t time = 400000 + 200000 * s_alignments++;
        Check(ClockAlign(time), "the clock was before %u ms", time);

        // The time of the last transport that moved is kept by the movement, and is sent with the message that says
        // the character changed transport. A client where none has moved yet has what the memory held there.
        MovementGetGlobals()->m_transportTime = 0;
        MovementGetGlobals()->m_transportTime2 = 0;
        MovementGetGlobals()->m_hasTransportTime2 = 0;

        // A lift counts its way from the clock it was made at: it starts its way here.
        for (const Thing* thing : s_watched) {
            CGObject_C* object = ObjectOf(thing->guid);

            if (object && object->IsA(TYPE_GAMEOBJECT) && (thing->extraFlags & OBJECT_UPDATE_FLAGS::UPDATEFLAG_TRANSPORT)) {
                GameObjects::SetTransportTimeOffset(GameObject::From(object), 0u - time);
            }
        }
        FoldFrame();
        s_sum = 0;
        s_framesSummed = 0;
    });
    script.After(500, "from here on every frame has its time", Show);
}

// `ms` of frames, written every `every` ms.
static void Watch(Script& script, uint32_t ms, uint32_t every = 250) {
    for (uint32_t waited = every; waited <= ms; waited += every) {
        script.After(every, "now", Show);
    }
}

static void Step(Script& script, uint32_t watch, const char* text, std::function<void()> action, uint32_t every = 250) {
    script.After(50, text, std::move(action));
    Watch(script, watch, every);
}

// ---- The keys of the character.

static void Key(uint32_t bit, bool down) {
    Check(CGGameUI::CanPerformAction(UI_ACTION::UI_ACTION_MOVEMENT), "the character may move");
    CGInputControl::GetActive()->ToggleControlBit(bit, down, ClockNow(), 0);
}

// The jump key, as the binding does it.
static void Jump() {
    Unit mover = UnitOf(Units::s_activeMover.m_guid);
    Check(mover != nullptr, "there is an active mover to jump");

    if (mover) {
        Key(INPUT_ASCEND_PLAYER_KEY, true);
        Units::TryJumpOrAscend(mover, ClockNow());
        Key(INPUT_ASCEND_PLAYER_KEY, false);
    }
}

// ---- The messages of the server.

struct Status {
    uint32_t flags = 0;
    uint16_t flags2 = 0;
    float pitch = 0.0f;
    uint32_t fallTime = 0;
    float zSpeed = 0.0f;
    float sinAngle = 0.0f;
    float cosAngle = 0.0f;
    float xySpeed = 0.0f;
};

// operator>>(CDataStore&, CMovementStatus&).
static void PutStatus(Out& out, const Place& place, Status status) {
    if (place.transport) {
        status.flags |= MOVEMENTFLAG_ONTRANSPORT;
    }

    out.U32(status.flags).U16(status.flags2).U32(ClockNow());
    out.F32(place.x).F32(place.y).F32(place.z).F32(place.facing);

    if (place.transport) {
        out.Packed(place.transport);
        out.F32(place.tx).F32(place.ty).F32(place.tz).F32(place.tfacing);
        out.U32(ClockNow()).U8(static_cast<uint8_t>(place.seat));
    }

    if (status.flags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK) {
        out.F32(status.pitch);
    }

    out.U32(status.fallTime);

    if (status.flags & MOVEMENTFLAG_FALLING) {
        out.F32(status.zSpeed).F32(status.sinAngle).F32(status.cosAngle).F32(status.xySpeed);
    }
}

// A movement message of another player: where the server has it now, and what it does from there.
static void Move(Thing& who, uint16_t opcode, float front, float side, float up, float facing, Status status = {}) {
    At(front, side, who.place.x, who.place.y);
    who.place.z = s_ground + up;
    who.place.facing = facing;
    Out out;
    out.Packed(who.guid);
    PutStatus(out, who.place, status);
    out.Send(opcode);
}

static Status Flags(uint32_t flags) {
    Status status;
    status.flags = flags;
    return status;
}

// Units::OnMonsterMove. `face`: 0 none, 2 a spot (3 floats), 3 a target (a GUID), 4 an angle (a float).
struct Path {
    uint8_t face = 0;
    float spot[3] = {};
    uint64_t target = 0;
    float angle = 0.0f;
    uint32_t flags = 0;
    uint32_t durationMs = 2000;
    float acceleration = 0.0f;
    uint32_t parabolaStartMs = 0;
    std::vector<C3Vector> points;
};

static void SendPath(const Thing& unit, const C3Vector& from, const Path& path, uint32_t splineId, const Thing* transport = nullptr) {
    Out out;
    out.Packed(unit.guid);

    // Units::HandleMonsterMovePacket: on a transport, the transport and the seat come first, and the points are
    // counted from the transport.
    if (transport) {
        out.Packed(transport->guid).U8(static_cast<uint8_t>(unit.place.seat));
    }

    out.U8(0);
    out.F32(from.x).F32(from.y).F32(from.z);
    out.U32(splineId).U8(path.face);

    if (path.face == 2) {
        out.F32(path.spot[0]).F32(path.spot[1]).F32(path.spot[2]);
    } else if (path.face == 3) {
        out.U64(path.target);
    } else if (path.face == 4) {
        out.F32(path.angle);
    }

    out.U32(path.flags).U32(path.durationMs);

    if (path.flags & SPLINEFLAG_PARABOLIC) {
        out.F32(path.acceleration).U32(path.parabolaStartMs);
    }

    out.U32(static_cast<uint32_t>(path.points.size()));

    if (path.flags & SPLINEFLAG_CATMULLROM_MASK) {
        for (const C3Vector& point : path.points) {
            out.F32(point.x).F32(point.y).F32(point.z);
        }
    } else {
        // The end, then the points between as steps of a quarter of a yard from the middle of the way.
        const C3Vector& end = path.points.back();
        out.F32(end.x).F32(end.y).F32(end.z);
        C3Vector middle = { (from.x + end.x) * 0.5f, (end.y + from.y) * 0.5f, 0.5f * (end.z + from.z) };

        for (size_t i = 0; i + 1 < path.points.size(); i++) {
            int32_t x = static_cast<int32_t>((middle.x - path.points[i].x) * 4.0f);
            int32_t y = static_cast<int32_t>((middle.y - path.points[i].y) * 4.0f);
            int32_t z = static_cast<int32_t>((middle.z - path.points[i].z) * 4.0f);
            out.U32((static_cast<uint32_t>(x) & 0x7FF) | ((static_cast<uint32_t>(y) & 0x7FF) << 11) | ((static_cast<uint32_t>(z) & 0x3FF) << 22));
        }
    }

    out.Send(transport ? SMSG_MONSTER_MOVE_TRANSPORT : SMSG_ON_MONSTER_MOVE);
}

static C3Vector Spot(float front, float side, float up = 0.0f) {
    C3Vector spot;
    At(front, side, spot.x, spot.y);
    spot.z = s_ground + up;
    return spot;
}

static C3Vector Where(const Thing& thing) {
    return { thing.place.x, thing.place.y, thing.place.z };
}

// A path of a creature from where the server has it; the server has it at the end from then on.
static void Run(Thing& unit, Path path) {
    static uint32_t s_splineId = 100;
    SendPath(unit, Where(unit), path, s_splineId++);

    if (!(path.flags & SPLINEFLAG_CYCLIC)) {
        unit.place.x = path.points.back().x;
        unit.place.y = path.points.back().y;
        unit.place.z = path.points.back().z;
    }
}

static void Change(Thing& unit, uint16_t field, uint32_t value) {
    unit.Set(field, value);
    Update().Values(unit, { field }).Send();
}

static void ChangeGuid(Thing& unit, uint16_t field, uint64_t value) {
    unit.SetGuid(field, value);
    Update().Values(unit, { field, static_cast<uint16_t>(field + 1) }).Send();
}

// The server moves the character: MSG_MOVE_TELEPORT_ACK, which the character answers.
static void TeleportSelf(float front, float side, float up, float facing) {
    Thing& self = g_server.player;
    At(front, side, self.place.x, self.place.y);
    self.place.z = s_ground + up;
    self.place.facing = facing;
    Out out;
    out.Packed(self.guid).U32(s_counter++);
    PutStatus(out, self.place, {});
    out.Send(MSG_MOVE_TELEPORT_ACK);
}

static void SendMode(uint16_t opcode, const std::function<void(Out&)>& more = nullptr) {
    Out out;
    out.Packed(g_server.player.guid).U32(s_counter++);

    if (more) {
        more(out);
    }

    out.Send(opcode);
}

// ---- The start and the end of each part.

static Thing MakeCreature(uint32_t low, const char* name, float front, float side, float facing) {
    uint32_t entry = 940000 + low;
    uint32_t display = CreatureDisplay(7);
    g_server.creatures[entry] = { name, "", 7, display };
    float x, y;
    At(front, side, x, y);
    Thing unit = MakeUnit(entry, low, name, x, y, s_ground, facing);
    unit.Set(F_UNIT_FACTIONTEMPLATE, 35).Set(F_UNIT_DISPLAYID, display).Set(F_UNIT_NATIVEDISPLAYID, display);
    return unit;
}

static Thing MakeOther(uint32_t low, const char* name, float front, float side, float facing) {
    float x, y;
    At(front, side, x, y);
    return MakePlayer(low, name, x, y, s_ground, facing);
}

static void StepsStart(Script& script, const float* place, uint32_t map, uint32_t zone) {
    BuildPlayer(map, zone, place[0], place[1], place[2], place[3]);
    s_place = place;
    s_watched.clear();
    StepsEnterWorld(script);
    script.After(500, "the settings of the scene", [] {
        // These carry the clock of the client from before it is set.
        LinkTraceWithoutBytes(CMSG_TIME_SYNC_RESPONSE);
        RunLua("CloseAllWindows()");
        WatchPhases();
        Log("measure: an object is %u bytes, a unit %u, a player %u, a movement %u", static_cast<uint32_t>(sizeof(CGObject_C)), static_cast<uint32_t>(sizeof(CGObject_C) + sizeof(UnitState)), static_cast<uint32_t>(sizeof(CGObject_C) + sizeof(PlayerState)),
            static_cast<uint32_t>(sizeof(CMovement_C)));
    });
    script.After(3000, "the ground under the character", [] {
        float height = 0.0f;
        C3Vector position = { s_place[0], s_place[1], s_place[2] + 3.0f };
        bool found = CMap::QueryHeight(position, 200.0f, &height);
        Check(found, "the map has ground under the place of the scene");
        s_ground = height;
        Trace("ground at %08X (%.3f)", Bits(s_ground), s_ground);
        Check(Units::s_activeMover.m_guid == g_server.player.guid, "the character is the active mover");
    });
}

static void StepsEnd(Script& script) {
    StepsLogout(script);
    script.After(200, "nothing of the objects is left", CheckNothingLeft);
    StepsQuit(script);
}

// ---- The first part: the character on foot, by its keys and by the server.

static void SceneMoves1(Script& script) {
    StepsStart(script, PLACE, MAP, ZONE);
    script.After(100, "the server puts the character on the ground", [] { TeleportSelf(0.0f, 0.0f, 0.0f, s_place[3]); });
    Align(script);

    Step(script, 1500, "the character runs forward", [] { Key(INPUT_MOVE_PLAYER_FORWARD_KEY, true); });
    Step(script, 500, "and stops", [] { Key(INPUT_MOVE_PLAYER_FORWARD_KEY, false); });
    Step(script, 1000, "it walks: the walk key, then forward", [] {
        Units::ToggleRunModeLocal(Self(), ClockNow());
        Key(INPUT_MOVE_PLAYER_FORWARD_KEY, true);
    });
    Step(script, 500, "it stops and runs again", [] {
        Key(INPUT_MOVE_PLAYER_FORWARD_KEY, false);
        Units::ToggleRunModeLocal(Self(), ClockNow());
    });
    Step(script, 1000, "it backs", [] { Key(INPUT_MOVE_PLAYER_BACKWARD_KEY, true); });
    Step(script, 500, "and stops", [] { Key(INPUT_MOVE_PLAYER_BACKWARD_KEY, false); });
    Step(script, 1000, "it strafes to the left", [] { Key(INPUT_STRAFE_PLAYER_LEFT_KEY, true); });
    Step(script, 1000, "forward too", [] { Key(INPUT_MOVE_PLAYER_FORWARD_KEY, true); });
    Step(script, 500, "it stops both", [] {
        Key(INPUT_STRAFE_PLAYER_LEFT_KEY, false);
        Key(INPUT_MOVE_PLAYER_FORWARD_KEY, false);
    });
    Step(script, 1000, "it strafes to the right", [] { Key(INPUT_STRAFE_PLAYER_RIGHT_KEY, true); });
    Step(script, 500, "and stops", [] { Key(INPUT_STRAFE_PLAYER_RIGHT_KEY, false); });
    Step(script, 1000, "it turns to the left", [] { Key(INPUT_TURN_PLAYER_LEFT_KEY, true); });
    Step(script, 1000, "it runs while it turns", [] { Key(INPUT_MOVE_PLAYER_FORWARD_KEY, true); });
    Step(script, 500, "it stops turning, then running", [] {
        Key(INPUT_TURN_PLAYER_LEFT_KEY, false);
        Key(INPUT_MOVE_PLAYER_FORWARD_KEY, false);
    });
    Step(script, 1500, "it jumps where it stands", Jump, 100);
    Step(script, 500, "it runs", [] { Key(INPUT_MOVE_PLAYER_FORWARD_KEY, true); });
    Step(script, 1500, "and jumps while it runs", Jump, 100);
    Step(script, 500, "it stops", [] { Key(INPUT_MOVE_PLAYER_FORWARD_KEY, false); });

    // ---- The server.
    Step(script, 500, "the server roots the character", [] { SendMode(SMSG_FORCE_MOVE_ROOT); });
    Step(script, 1000, "it presses forward, rooted", [] { Key(INPUT_MOVE_PLAYER_FORWARD_KEY, true); });
    Step(script, 1000, "the server lets it go: it runs", [] { SendMode(SMSG_FORCE_MOVE_UNROOT); });
    Step(script, 1000, "the server doubles its speed while it runs", [] {
        SendMode(SMSG_FORCE_RUN_SPEED_CHANGE, [](Out& out) { out.U8(0).F32(14.0f); });
    });
    Step(script, 1000, "the server roots it while it runs", [] { SendMode(SMSG_FORCE_MOVE_ROOT); });
    Step(script, 500, "and lets it go: the key is still down", [] { SendMode(SMSG_FORCE_MOVE_UNROOT); });
    Step(script, 500, "it stops; its speed is the usual one again", [] {
        Key(INPUT_MOVE_PLAYER_FORWARD_KEY, false);
        SendMode(SMSG_FORCE_RUN_SPEED_CHANGE, [](Out& out) { out.U8(0).F32(7.0f); });
    });
    Step(script, 2000, "the server knocks it back", [] {
        SendMode(SMSG_MOVE_KNOCK_BACK, [](Out& out) { out.F32(cosf(s_place[3] + 3.14159f)).F32(sinf(s_place[3] + 3.14159f)).F32(8.0f).F32(-9.0f); });
    }, 100);
    Step(script, 2000, "it runs, and the server knocks it up while it runs", [] {
        Key(INPUT_MOVE_PLAYER_FORWARD_KEY, true);
        SendMode(SMSG_MOVE_KNOCK_BACK, [](Out& out) { out.F32(cosf(s_place[3])).F32(sinf(s_place[3])).F32(3.0f).F32(-12.0f); });
    }, 100);
    Step(script, 500, "it stops", [] { Key(INPUT_MOVE_PLAYER_FORWARD_KEY, false); });
    Step(script, 1000, "the server teleports it a few yards", [] { TeleportSelf(3.0f, 2.0f, 0.0f, s_place[3] + 1.0f); });
    Step(script, 1000, "the server teleports it while it runs", [] {
        Key(INPUT_MOVE_PLAYER_FORWARD_KEY, true);
        TeleportSelf(-2.0f, -3.0f, 0.0f, s_place[3]);
    });
    Step(script, 500, "it stops", [] { Key(INPUT_MOVE_PLAYER_FORWARD_KEY, false); });
    Step(script, 500, "the server teleports it fifteen yards up", [] { TeleportSelf(0.0f, 0.0f, 15.0f, s_place[3]); });
    Step(script, 3000, "it steps forward and falls", [] { Key(INPUT_MOVE_PLAYER_FORWARD_KEY, true); }, 100);
    Step(script, 500, "it stops on the ground", [] { Key(INPUT_MOVE_PLAYER_FORWARD_KEY, false); });
    Step(script, 1500, "it dies while it runs", [] {
        Key(INPUT_MOVE_PLAYER_FORWARD_KEY, true);
        Change(g_server.player, F_UNIT_HEALTH, 0);
    });
    Step(script, 500, "the key goes up", [] { Key(INPUT_MOVE_PLAYER_FORWARD_KEY, false); });
    Step(script, 1500, "it lives again and runs", [] {
        Change(g_server.player, F_UNIT_HEALTH, 12000);
        Key(INPUT_MOVE_PLAYER_FORWARD_KEY, true);
    });
    Step(script, 300, "it leaves while it runs", [] {});
    StepsEnd(script);
}

// ---- The second part: other players and creatures, by the messages of the server.

static void MakePeople() {
    float behind = s_place[3] + 3.14159f;
    s_walker = MakeOther(6400, "Movewalker", 8.0f, -6.0f, s_place[3]);
    s_swimmer = MakeOther(6401, "Moveswimmer", 8.0f, 6.0f, s_place[3]);
    s_jumper = MakeOther(6402, "Movejumper", 12.0f, 0.0f, s_place[3]);
    s_runner = MakeCreature(400, "Move Runner", 5.0f, -3.0f, behind);
    s_flyer = MakeCreature(401, "Move Flyer", 5.0f, 3.0f, behind);
    s_circler = MakeCreature(402, "Move Circler", 14.0f, -8.0f, behind);
    s_left = MakeCreature(403, "Move Left", 4.0f, 1.0f, behind);
    s_right = MakeCreature(404, "Move Right", 4.0f, -1.0f, behind);
    s_watched = { &s_walker, &s_swimmer, &s_jumper, &s_runner, &s_flyer, &s_circler, &s_left, &s_right };
    Update update;

    for (const Thing* thing : s_watched) {
        update.Create(*thing);
    }

    update.Send();
}

static void SceneMoves2(Script& script) {
    StepsStart(script, PLACE, MAP, ZONE);
    script.After(100, "the server puts the character on the ground, and people around it", [] {
        TeleportSelf(0.0f, 0.0f, 0.0f, s_place[3]);
        MakePeople();
    });
    Align(script);

    // ---- Players.
    Step(script, 1000, "a player runs forward, another swims up and forward", [] {
        Move(s_walker, MSG_MOVE_START_FORWARD, 8.0f, -6.0f, 0.0f, s_place[3], Flags(MOVEMENTFLAG_FORWARD));
        Status swim = Flags(MOVEMENTFLAG_FORWARD | MOVEMENTFLAG_SWIMMING);
        swim.pitch = 0.4f;
        Move(s_swimmer, MSG_MOVE_START_SWIM, 8.0f, 6.0f, 0.0f, s_place[3], swim);
    });
    Step(script, 1000, "a beat of the heart for both", [] {
        Move(s_walker, MSG_MOVE_HEARTBEAT, 15.0f, -6.0f, 0.0f, s_place[3], Flags(MOVEMENTFLAG_FORWARD));
        Status swim = Flags(MOVEMENTFLAG_FORWARD | MOVEMENTFLAG_SWIMMING);
        swim.pitch = 0.4f;
        Move(s_swimmer, MSG_MOVE_HEARTBEAT, 14.0f, 6.0f, 2.0f, s_place[3], swim);
    });
    Step(script, 500, "they stop", [] {
        Move(s_walker, MSG_MOVE_STOP, 22.0f, -6.0f, 0.0f, s_place[3]);
        Move(s_swimmer, MSG_MOVE_STOP, 18.5f, 6.0f, 4.0f, s_place[3], Flags(MOVEMENTFLAG_SWIMMING));
    });
    Step(script, 1000, "the first walks, the second swims back and down", [] {
        Move(s_walker, MSG_MOVE_SET_WALK_MODE, 22.0f, -6.0f, 0.0f, s_place[3], Flags(MOVEMENTFLAG_WALKING));
        Move(s_walker, MSG_MOVE_START_FORWARD, 22.0f, -6.0f, 0.0f, s_place[3], Flags(MOVEMENTFLAG_WALKING | MOVEMENTFLAG_FORWARD));
        Status swim = Flags(MOVEMENTFLAG_BACKWARD | MOVEMENTFLAG_SWIMMING);
        swim.pitch = 0.3f;
        Move(s_swimmer, MSG_MOVE_START_BACKWARD, 18.5f, 6.0f, 4.0f, s_place[3], swim);
    });
    Step(script, 1000, "the first backs at a run, the second leaves the water where it is", [] {
        Move(s_walker, MSG_MOVE_SET_RUN_MODE, 24.5f, -6.0f, 0.0f, s_place[3], Flags(MOVEMENTFLAG_FORWARD));
        Move(s_walker, MSG_MOVE_START_BACKWARD, 24.5f, -6.0f, 0.0f, s_place[3], Flags(MOVEMENTFLAG_BACKWARD));
        Move(s_swimmer, MSG_MOVE_STOP_SWIM, 16.0f, 6.0f, 3.2f, s_place[3]);
    });
    Step(script, 1000, "the first strafes to the left, the second to the right while it turns", [] {
        Move(s_walker, MSG_MOVE_START_STRAFE_LEFT, 20.0f, -6.0f, 0.0f, s_place[3], Flags(MOVEMENTFLAG_STRAFE_LEFT));
        Move(s_swimmer, MSG_MOVE_START_STRAFE_RIGHT, 16.0f, 6.0f, 3.2f, s_place[3], Flags(MOVEMENTFLAG_STRAFE_RIGHT));
        Move(s_swimmer, MSG_MOVE_START_TURN_LEFT, 16.0f, 6.0f, 3.2f, s_place[3], Flags(MOVEMENTFLAG_STRAFE_RIGHT | MOVEMENTFLAG_TURN_LEFT));
    });
    Step(script, 500, "they stop", [] {
        Move(s_walker, MSG_MOVE_STOP_STRAFE, 20.0f, 1.0f, 0.0f, s_place[3]);
        Move(s_swimmer, MSG_MOVE_STOP, 16.0f, 0.0f, 3.2f, s_place[3] + 3.14159f);
    });
    Step(script, 1500, "a player jumps where it stands; the one in the air falls", [] {
        Status jump = Flags(MOVEMENTFLAG_FALLING);
        jump.zSpeed = -7.9555473f;
        jump.cosAngle = cosf(s_place[3]);
        jump.sinAngle = sinf(s_place[3]);
        Move(s_jumper, MSG_MOVE_JUMP, 12.0f, 0.0f, 0.0f, s_place[3], jump);
        Status fall = Flags(MOVEMENTFLAG_FALLING);
        fall.cosAngle = cosf(s_place[3]);
        fall.sinAngle = sinf(s_place[3]);
        Move(s_swimmer, MSG_MOVE_HEARTBEAT, 16.0f, 0.0f, 3.2f, s_place[3] + 3.14159f, fall);
    }, 100);
    Step(script, 500, "both land", [] {
        Move(s_jumper, MSG_MOVE_FALL_LAND, 12.0f, 0.0f, 0.0f, s_place[3]);
        Move(s_swimmer, MSG_MOVE_FALL_LAND, 16.0f, 0.0f, 0.0f, s_place[3] + 3.14159f);
    });
    Step(script, 1500, "it jumps forward at a run", [] {
        Status jump = Flags(MOVEMENTFLAG_FALLING | MOVEMENTFLAG_FORWARD);
        jump.zSpeed = -7.9555473f;
        jump.cosAngle = cosf(s_place[3]);
        jump.sinAngle = sinf(s_place[3]);
        jump.xySpeed = 7.0f;
        Move(s_jumper, MSG_MOVE_JUMP, 12.0f, 0.0f, 0.0f, s_place[3], jump);
    }, 100);
    Step(script, 500, "and lands at a run, then stops", [] {
        Move(s_jumper, MSG_MOVE_FALL_LAND, 17.6f, 0.0f, 0.0f, s_place[3], Flags(MOVEMENTFLAG_FORWARD));
        Move(s_jumper, MSG_MOVE_STOP, 17.6f, 0.0f, 0.0f, s_place[3]);
    });
    Step(script, 2000, "the server knocks a player back", [] {
        Out out;
        out.Packed(s_walker.guid);
        Status status = Flags(MOVEMENTFLAG_FALLING);
        status.zSpeed = -9.0f;
        status.cosAngle = cosf(s_place[3] + 3.14159f);
        status.sinAngle = sinf(s_place[3] + 3.14159f);
        status.xySpeed = 8.0f;
        PutStatus(out, s_walker.place, status);
        out.F32(status.cosAngle).F32(status.sinAngle).F32(8.0f).F32(-9.0f);
        out.Send(MSG_MOVE_KNOCK_BACK);
    }, 100);
    Step(script, 500, "it lands", [] { Move(s_walker, MSG_MOVE_FALL_LAND, 10.0f, 1.0f, 0.0f, s_place[3]); });
    Step(script, 1000, "a player runs; its speed doubles", [] {
        Move(s_jumper, MSG_MOVE_START_FORWARD, 17.6f, 0.0f, 0.0f, s_place[3] + 3.14159f, Flags(MOVEMENTFLAG_FORWARD));
        Out out;
        out.Packed(s_jumper.guid);
        PutStatus(out, s_jumper.place, Flags(MOVEMENTFLAG_FORWARD));
        out.F32(14.0f);
        out.Send(MSG_MOVE_SET_RUN_SPEED);
    });
    Step(script, 1000, "it is rooted where it is", [] { Move(s_jumper, MSG_MOVE_ROOT, 4.0f, 0.0f, 0.0f, s_place[3] + 3.14159f, Flags(MOVEMENTFLAG_ROOT)); });
    Step(script, 500, "and let go", [] { Move(s_jumper, MSG_MOVE_UNROOT, 4.0f, 0.0f, 0.0f, s_place[3] + 3.14159f); });
    Step(script, 500, "it is teleported while another runs", [] {
        Move(s_walker, MSG_MOVE_START_FORWARD, 10.0f, 1.0f, 0.0f, s_place[3], Flags(MOVEMENTFLAG_FORWARD));
        Move(s_jumper, MSG_MOVE_TELEPORT, 12.0f, 4.0f, 0.0f, s_place[3]);
    });
    Step(script, 500, "the one that runs is teleported", [] { Move(s_walker, MSG_MOVE_TELEPORT, 8.0f, -6.0f, 0.0f, s_place[3]); });

    // ---- Creatures on their paths.
    Step(script, 1500, "a creature runs a straight line", [] {
        Path path;
        path.durationMs = 1200;
        path.points = { Spot(11.0f, -3.0f) };
        Run(s_runner, path);
    });
    Step(script, 2500, "then a way of four points", [] {
        Path path;
        path.durationMs = 2000;
        path.points = { Spot(11.0f, -6.0f), Spot(8.0f, -9.0f), Spot(5.0f, -6.0f), Spot(5.0f, -3.0f) };
        Run(s_runner, path);
    });
    Step(script, 2500, "another flies a curve", [] {
        Path path;
        path.flags = SPLINEFLAG_FLYING | SPLINEFLAG_CATMULLROM;
        path.durationMs = 2000;
        path.points = { Spot(8.0f, 5.0f, 3.0f), Spot(12.0f, 8.0f, 5.0f), Spot(16.0f, 5.0f, 3.0f), Spot(18.0f, 3.0f, 0.0f) };
        Run(s_flyer, path);
    });
    Step(script, 4000, "a third flies a circle without end", [] {
        Path path;
        path.flags = SPLINEFLAG_FLYING | SPLINEFLAG_CATMULLROM | SPLINEFLAG_CYCLIC | SPLINEFLAG_ENTER_CYCLE;
        path.durationMs = 3000;
        path.points = { Spot(14.0f, -8.0f, 2.0f), Spot(18.0f, -12.0f, 3.0f), Spot(14.0f, -16.0f, 2.0f), Spot(10.0f, -12.0f, 3.0f) };
        Run(s_circler, path);
    });
    Step(script, 1500, "the first runs and ends facing a spot", [] {
        Path path;
        path.face = 2;
        C3Vector spot = Spot(0.0f, 0.0f);
        path.spot[0] = spot.x;
        path.spot[1] = spot.y;
        path.spot[2] = spot.z;
        path.durationMs = 1000;
        path.points = { Spot(9.0f, -3.0f) };
        Run(s_runner, path);
    });
    Step(script, 1500, "then facing the character, which is its target on the way", [] {
        Path path;
        path.face = 3;
        path.target = g_server.player.guid;
        path.durationMs = 1000;
        path.points = { Spot(6.0f, -5.0f) };
        Run(s_runner, path);
    });
    Step(script, 1500, "then facing an angle", [] {
        Path path;
        path.face = 4;
        path.angle = 1.25f;
        path.durationMs = 1000;
        path.points = { Spot(5.0f, -3.0f) };
        Run(s_runner, path);
    });
    Step(script, 2000, "it leaps: a path with a parabola", [] {
        Path path;
        path.flags = SPLINEFLAG_PARABOLIC;
        path.durationMs = 1200;
        path.acceleration = 19.29f;
        path.points = { Spot(11.0f, -3.0f) };
        Run(s_runner, path);
    }, 100);
    Step(script, 800, "a path, and a new one before the first is done", [] {
        Path path;
        path.durationMs = 1500;
        path.points = { Spot(5.0f, -3.0f) };
        Run(s_runner, path);
    });
    Step(script, 1000, "the new one, from the middle of the first", [] {
        s_runner.place.x = Spot(8.0f, -3.0f).x;
        s_runner.place.y = Spot(8.0f, -3.0f).y;
        Path path;
        path.durationMs = 800;
        path.points = { Spot(8.0f, -7.0f) };
        Run(s_runner, path);
    });
    Step(script, 1000, "a path, and it is told to stop on the way", [] {
        Path path;
        path.durationMs = 2000;
        path.points = { Spot(14.0f, -7.0f) };
        Run(s_runner, path);
    });
    Step(script, 1000, "the stop", [] {
        C3Vector at = Spot(11.0f, -7.0f);
        s_runner.place.x = at.x;
        s_runner.place.y = at.y;
        Out out;
        out.Packed(s_runner.guid).U8(0).F32(at.x).F32(at.y).F32(at.z).U32(999).U8(1);
        out.Send(SMSG_ON_MONSTER_MOVE);
    });

    // ---- Two that turn to each other.
    Step(script, 2500, "two creatures take each other as their target", [] {
        ChangeGuid(s_left, F_UNIT_TARGET, s_right.guid);
        ChangeGuid(s_right, F_UNIT_TARGET, s_left.guid);
    }, 100);
    Step(script, 2000, "one runs around the other, which follows it with its eyes", [] {
        Path path;
        path.durationMs = 1800;
        path.points = { Spot(2.0f, 1.0f), Spot(2.0f, -3.0f), Spot(6.0f, -3.0f) };
        Run(s_left, path);
    }, 100);
    Step(script, 1500, "they have no target any more", [] {
        ChangeGuid(s_left, F_UNIT_TARGET, 0);
        ChangeGuid(s_right, F_UNIT_TARGET, 0);
    });

    // ---- Death on the way, and those who go while they move.
    Step(script, 1000, "a creature dies on its path; a player dies while it runs", [] {
        Path path;
        path.durationMs = 2000;
        path.points = { Spot(5.0f, -3.0f) };
        Run(s_runner, path);
        Move(s_walker, MSG_MOVE_START_FORWARD, 8.0f, -6.0f, 0.0f, s_place[3], Flags(MOVEMENTFLAG_FORWARD));
    });
    Step(script, 1500, "they are dead", [] {
        Change(s_runner, F_UNIT_HEALTH, 0);
        Change(s_walker, F_UNIT_HEALTH, 0);
    });
    Step(script, 1500, "they live again; the creature runs, the player stops", [] {
        Change(s_runner, F_UNIT_HEALTH, 12000);
        Change(s_walker, F_UNIT_HEALTH, 12000);
        Move(s_walker, MSG_MOVE_STOP, 14.0f, -6.0f, 0.0f, s_place[3]);
        Path path;
        path.durationMs = 1000;
        path.points = { Spot(9.0f, -2.0f) };
        Run(s_runner, path);
    });
    Step(script, 500, "a creature goes out of range on its path, the one on the circle is destroyed, a player goes while it runs", [] {
        Path path;
        path.durationMs = 3000;
        path.points = { Spot(20.0f, 3.0f) };
        Run(s_flyer, path);
        Move(s_jumper, MSG_MOVE_START_FORWARD, 12.0f, 4.0f, 0.0f, s_place[3], Flags(MOVEMENTFLAG_FORWARD));
    });
    Step(script, 1000, "gone", [] {
        Update().OutOfRange({ s_flyer.guid, s_jumper.guid }).Send();
        SendDestroy(s_circler.guid, false);
    });
    Step(script, 1500, "they return where the server has them; the circle is a new creature", [] {
        Update().Create(s_flyer).Create(s_jumper).Create(s_circler, true).Send();
    });
    Step(script, 1000, "a creature is destroyed in the message that moves it", [] {
        Path path;
        path.durationMs = 1000;
        path.points = { Spot(5.0f, 3.0f) };
        Run(s_flyer, path);
        SendDestroy(s_flyer.guid, false);
    });
    Step(script, 500, "everybody moves, and the character leaves", [] {
        Path path;
        path.durationMs = 5000;
        path.points = { Spot(20.0f, -3.0f) };
        Run(s_runner, path);
        path.flags = SPLINEFLAG_FLYING | SPLINEFLAG_CATMULLROM | SPLINEFLAG_CYCLIC | SPLINEFLAG_ENTER_CYCLE;
        path.points = { Spot(14.0f, -8.0f, 2.0f), Spot(18.0f, -12.0f, 3.0f), Spot(14.0f, -16.0f, 2.0f), Spot(10.0f, -12.0f, 3.0f) };
        Run(s_circler, path);
        Move(s_walker, MSG_MOVE_START_FORWARD, 14.0f, -6.0f, 0.0f, s_place[3], Flags(MOVEMENTFLAG_FORWARD));
        Status jump = Flags(MOVEMENTFLAG_FALLING);
        jump.zSpeed = -7.9555473f;
        Move(s_jumper, MSG_MOVE_JUMP, 12.0f, 4.0f, 0.0f, s_place[3], jump);
        ChangeGuid(s_left, F_UNIT_TARGET, s_right.guid);
    });
    StepsEnd(script);
}

// ---- Transports: a lift of the game files that moves by itself, and a creature that is a vehicle.

static Thing s_lift, s_cart, s_liftRider, s_liftPlayer, s_cartRider, s_cartPlayer;
static uint32_t s_vehicleId;

// The first lift of the files that goes somewhere: its entry, and how long its way is.
static uint32_t LiftEntry(uint32_t& period) {
    int32_t count = g_transportAnimationDB.GetNumRecords();

    for (int32_t i = 0; i + 1 < count; i++) {
        const TransportAnimationRec* first = g_transportAnimationDB.GetRecordByIndex(i);
        const TransportAnimationRec* last = first;
        bool moves = false;

        while (i + 1 < count && g_transportAnimationDB.GetRecordByIndex(i + 1)->m_TransportID == first->m_TransportID) {
            last = g_transportAnimationDB.GetRecordByIndex(++i);
            moves = moves || last->m_pos[0] != first->m_pos[0] || last->m_pos[1] != first->m_pos[1] || last->m_pos[2] != first->m_pos[2];
        }

        if (moves && first->m_TimeIndex == 0 && last->m_TimeIndex >= 2000 && last->m_TimeIndex <= 60000) {
            period = static_cast<uint32_t>(last->m_TimeIndex);
            return static_cast<uint32_t>(first->m_TransportID);
        }
    }

    return 0;
}

static uint32_t VehicleWithSeats() {
    for (int32_t i = 0; i < g_vehicleDB.GetNumRecords(); i++) {
        const VehicleRec* rec = g_vehicleDB.GetRecordByIndex(i);

        if (rec->m_seatID[0] && rec->m_seatID[1] && g_vehicleSeatDB.GetRecord(rec->m_seatID[0]) && g_vehicleSeatDB.GetRecord(rec->m_seatID[1])) {
            return static_cast<uint32_t>(rec->m_id);
        }
    }

    return 0;
}

// Packet_SMSG_PLAYER_VEHICLE_DATA: the unit, then the record of the vehicle it is, 0 when it is one no more.
static void SendVehicleData(const Thing& unit, uint32_t vehicleId) {
    Out out;
    out.Packed(unit.guid).U32(vehicleId);
    out.Send(SMSG_PLAYER_VEHICLE_DATA);
}

// Where the server has somebody on a transport, or off it at the place it has it in the world.
static void Board(Thing& who, const Thing* transport, float tx, float ty, float tz, int8_t seat = -1) {
    who.place.transport = transport ? transport->guid : 0;
    who.place.tx = tx;
    who.place.ty = ty;
    who.place.tz = tz;
    who.place.tfacing = 0.0f;
    who.place.seat = seat;

    if (transport) {
        who.place.x = transport->place.x + tx;
        who.place.y = transport->place.y + ty;
        who.place.z = transport->place.z + tz;
    }
}

static void Tell(const Thing& who, uint16_t opcode, Status status = {}) {
    Out out;
    out.Packed(who.guid);
    PutStatus(out, who.place, status);
    out.Send(opcode);
}

static void TellSelf() {
    Out out;
    out.Packed(g_server.player.guid).U32(s_counter++);
    PutStatus(out, g_server.player.place, {});
    out.Send(MSG_MOVE_TELEPORT_ACK);
}

// The server puts the character just above the floor of the lift, where the client has it now.
static void DropOnLift() {
    CGObject_C* lift = ObjectOf(s_lift.guid);
    Check(lift != nullptr, "the lift is there to stand on");

    if (lift) {
        C3Vector at = lift->GetPosition();
        Thing& self = g_server.player;
        Board(self, nullptr, 0.0f, 0.0f, 0.0f);
        self.place.x = at.x;
        self.place.y = at.y;
        self.place.z = at.z + 0.5f;
        self.place.facing = s_place[3];
        TellSelf();
    }
}

static void MakeTransports() {
    uint32_t period = 0;
    uint32_t entry = LiftEntry(period);
    Trace("lift of the files: entry %u, a way of %u ms; record of vehicle: %u", entry, period, s_vehicleId = VehicleWithSeats());
    Check(entry != 0, "the files of the game have a lift that moves");
    Check(s_vehicleId != 0, "the files of the game have a vehicle with two seats");
    C3Vector at = Spot(10.0f, 6.0f);
    s_lift = MakeGameObject(entry, 6500, "Move Lift", 11, GameObjectDisplay("elevator", 0), at.x, at.y, at.z, 0.0f);
    s_lift.extraFlags = OBJECT_UPDATE_FLAGS::UPDATEFLAG_TRANSPORT;
    s_cart = MakeCreature(410, "Move Cart", 6.0f, -8.0f, s_place[3]);
    s_cart.guid = WOWGUID_TYPE_VEHICLE | (s_cart.guid & ~WOWGUID_TYPE_MASK);
    s_cart.SetGuid(F_GUID, s_cart.guid);
}

// The riders of the third part: the oldest first, as the world destroys them.
static void MakeRiders() {
    s_liftRider = MakeOther(6412, "Moveliftrider", 10.0f, 6.0f, s_place[3]);
    s_liftPlayer = MakeOther(6410, "Moveliftplayer", 10.0f, 6.0f, s_place[3]);
    s_cartRider = MakeCreature(412, "Move Cart Rider", 6.0f, -8.0f, s_place[3]);
    s_cartPlayer = MakeOther(6411, "Movecartplayer", 6.0f, -4.0f, s_place[3]);
    Board(s_liftRider, &s_lift, 1.0f, 0.0f, 0.0f);
    Board(s_liftPlayer, &s_lift, -1.0f, 0.0f, 0.0f);
}

static void SceneMoves3(Script& script) {
    StepsStart(script, PLACE, MAP, ZONE);
    script.After(100, "the server puts the character on the ground; a lift with two riders, a cart and a player", [] {
        TeleportSelf(0.0f, 0.0f, 0.0f, s_place[3]);
        MakeTransports();
        MakeRiders();
        s_watched = { &s_lift, &s_liftRider, &s_liftPlayer, &s_cart, &s_cartRider, &s_cartPlayer };
        Update().Create(s_lift).Create(s_cartPlayer).Create(s_cart).Send();
    });
    // A rider made in the message that makes its lift is not put on it: the lift carries nobody before it is complete.
    script.After(500, "the riders of the lift arrive", [] { Update().Create(s_liftRider).Create(s_liftPlayer).Send(); });
    // The lift of the scene carries who says it stands on it: a movement message of the rider.
    script.After(500, "they say they stand on it", [] {
        Tell(s_liftRider, MSG_MOVE_HEARTBEAT);
        Tell(s_liftPlayer, MSG_MOVE_HEARTBEAT);
    });
    Align(script);

    // ---- The lift.
    Step(script, 2000, "the lift goes its way with two players on it", [] {});
    Step(script, 1500, "a player climbs on the lift", [] {
        Board(s_cartPlayer, &s_lift, 0.0f, 1.5f, 0.0f);
        Tell(s_cartPlayer, MSG_MOVE_HEARTBEAT);
    });
    Step(script, 1000, "it runs on the lift", [] { Tell(s_cartPlayer, MSG_MOVE_START_FORWARD, Flags(MOVEMENTFLAG_FORWARD)); });
    Step(script, 500, "it stops on the lift", [] {
        Board(s_cartPlayer, &s_lift, 1.5f, 1.5f, 0.0f);
        Tell(s_cartPlayer, MSG_MOVE_STOP);
    });
    Step(script, 1000, "a rider strafes on the lift", [] { Tell(s_liftRider, MSG_MOVE_START_STRAFE_LEFT, Flags(MOVEMENTFLAG_STRAFE_LEFT)); });
    Step(script, 500, "and stops on it", [] {
        Board(s_liftRider, &s_lift, 1.0f, 1.0f, 0.0f);
        Tell(s_liftRider, MSG_MOVE_STOP_STRAFE);
    });
    Step(script, 1500, "the player jumps on the lift", [] {
        Status jump = Flags(MOVEMENTFLAG_FALLING);
        jump.zSpeed = -7.9555473f;
        jump.cosAngle = 1.0f;
        Tell(s_liftPlayer, MSG_MOVE_JUMP, jump);
    }, 100);
    Step(script, 500, "it lands on it", [] { Tell(s_liftPlayer, MSG_MOVE_FALL_LAND); });
    Step(script, 1000, "the player that climbed steps off", [] {
        Board(s_cartPlayer, nullptr, 0.0f, 0.0f, 0.0f);
        Move(s_cartPlayer, MSG_MOVE_HEARTBEAT, 6.0f, -4.0f, 0.0f, s_place[3]);
    });

    // ---- The vehicle.
    Step(script, 500, "the cart becomes a vehicle", [] { SendVehicleData(s_cart, s_vehicleId); });
    Step(script, 2500, "a rider appears on its first seat", [] {
        Board(s_cartRider, &s_cart, 0.0f, 0.0f, 1.0f, 0);
        Update().Create(s_cartRider).Send();
    });
    Step(script, 2500, "the player climbs on the second seat", [] {
        Board(s_cartPlayer, &s_cart, 0.0f, 0.0f, 1.0f, 1);
        Tell(s_cartPlayer, MSG_MOVE_HEARTBEAT);
    });
    Step(script, 1500, "the cart runs a way of three points with both on it", [] {
        Path path;
        path.durationMs = 3000;
        path.points = { Spot(10.0f, -8.0f), Spot(12.0f, -4.0f), Spot(8.0f, -2.0f) };
        Run(s_cart, path);
    });
    Step(script, 1500, "the player steps down on the way", [] {
        Board(s_cartPlayer, nullptr, 0.0f, 0.0f, 0.0f);
        Move(s_cartPlayer, MSG_MOVE_HEARTBEAT, 12.0f, -6.0f, 0.0f, s_place[3]);
    });
    Step(script, 2500, "it climbs on again; the cart turns to an angle at the end of a path", [] {
        Board(s_cartPlayer, &s_cart, 0.0f, 0.0f, 1.0f, 1);
        Tell(s_cartPlayer, MSG_MOVE_HEARTBEAT);
        Path path;
        path.face = 4;
        path.angle = 2.0f;
        path.durationMs = 1500;
        path.points = { Spot(6.0f, -8.0f) };
        Run(s_cart, path);
    });
    Step(script, 1000, "the cart goes out of range on a path, with both on it", [] {
        Path path;
        path.durationMs = 3000;
        path.points = { Spot(14.0f, -8.0f) };
        Run(s_cart, path);
        Update().OutOfRange({ s_cart.guid }).Send();
    });
    Step(script, 1500, "the cart returns, a vehicle again", [] {
        Update().Create(s_cart).Send();
        SendVehicleData(s_cart, s_vehicleId);
    });
    Step(script, 1000, "the rider goes out of range on its seat", [] { Update().OutOfRange({ s_cartRider.guid }).Send(); });
    Step(script, 1500, "the rider returns on its seat", [] { Update().Create(s_cartRider).Send(); });
    Step(script, 1000, "the rider is destroyed on its seat", [] { SendDestroy(s_cartRider.guid, false); });
    Step(script, 1500, "a new rider on the seat", [] { Update().Create(s_cartRider, true).Send(); });
    Step(script, 1000, "the cart is destroyed under both, on a path", [] {
        Path path;
        path.durationMs = 3000;
        path.points = { Spot(6.0f, -8.0f) };
        Run(s_cart, path);
        SendDestroy(s_cart.guid, false);
    });
    // The world destroys its objects the oldest first, and a vehicle must have lost its passengers by then: who stays
    // on the cart to the end is older than the cart.
    Step(script, 1500, "a new cart, a vehicle at once", [] {
        Update().Create(s_cart, true).Send();
        SendVehicleData(s_cart, s_vehicleId);
    });

    // ---- The lift goes while it carries.
    Step(script, 1000, "the lift goes out of range with its riders on it", [] { Update().OutOfRange({ s_lift.guid }).Send(); });
    Step(script, 1500, "the lift returns", [] { Update().Create(s_lift).Send(); });
    Step(script, 1000, "a rider goes out of range on the lift, the other is destroyed on it", [] {
        Update().OutOfRange({ s_liftRider.guid }).Send();
        SendDestroy(s_liftPlayer.guid, false);
    });
    Step(script, 1500, "both return on it", [] { Update().Create(s_liftRider).Create(s_liftPlayer, true).Send(); });
    Step(script, 1000, "the lift is destroyed under them", [] { SendDestroy(s_lift.guid, false); });
    Step(script, 1500, "a new lift", [] { Update().Create(s_lift, true).Send(); });

    // ---- The character on the lift.
    Step(script, 1500, "the server puts the character where the lift is", DropOnLift);
    Step(script, 1000, "it runs there", [] { Key(INPUT_MOVE_PLAYER_FORWARD_KEY, true); });
    Step(script, 500, "it stops", [] { Key(INPUT_MOVE_PLAYER_FORWARD_KEY, false); });
    Step(script, 1500, "it jumps there", Jump, 100);
    Step(script, 1000, "the lift goes out of range under the character", [] { Update().OutOfRange({ s_lift.guid }).Send(); });
    Step(script, 1000, "the lift returns", [] { Update().Create(s_lift).Send(); });
    Step(script, 1000, "the server puts the character back on the ground", [] {
        Board(g_server.player, nullptr, 0.0f, 0.0f, 0.0f);
        TeleportSelf(0.0f, 0.0f, 0.0f, s_place[3]);
    });
    Step(script, 1000, "and where the lift is again", DropOnLift);
    Step(script, 300, "it leaves the world where the lift is, with riders on the lift and on the cart", [] {});
    StepsEnd(script);
}

// ---- The fourth part: the character flies a route, is told to sit on a vehicle, goes far, changes map from a lift,
// leaves and comes back.

// SMSG_CONTROL_UPDATE: whether the client moves this unit itself.
static void Control(const Thing& unit, bool on) {
    Out out;
    out.Packed(unit.guid).U8(on ? 1 : 0);
    out.Send(SMSG_CONTROL_UPDATE);
}

// The ground under the place of the scene is read from the files, and the character put on it.
static void Ground(Script& script, const char* text) {
    script.When(text, [] {
        float height = 0.0f;
        C3Vector position = { s_place[0], s_place[1], s_place[2] + 3.0f };

        if (!CMap::QueryHeight(position, 200.0f, &height)) {
            return false;
        }

        s_ground = height;
        return true;
    }, 120000, [] {
        Trace("ground at %08X (%.3f)", Bits(s_ground), s_ground);
        TeleportSelf(0.0f, 0.0f, 0.0f, s_place[3]);
    });
}

static void SceneMoves4(Script& script) {
    static const float FAR_PLACE[4] = { -8515.0f, 855.0f, 130.0f, 1.0f };
    StepsStart(script, PLACE, MAP, ZONE);
    script.After(100, "the server puts the character on the ground; a lift and a cart", [] {
        TeleportSelf(0.0f, 0.0f, 0.0f, s_place[3]);
        MakeTransports();
        s_watched = { &s_lift, &s_cart };
        Update().Create(s_lift).Create(s_cart).Send();
    });
    Align(script);

    // ---- A flight.
    Step(script, 3500, "the character takes a flight: a curve it follows without its keys", [] {
        Change(g_server.player, F_UNIT_FLAGS, g_server.player.Get(F_UNIT_FLAGS) | UNIT_FLAGS::UNIT_FLAG_ON_TAXI);
        Path path;
        path.flags = SPLINEFLAG_FLYING | SPLINEFLAG_CATMULLROM;
        path.durationMs = 3000;
        path.points = { Spot(0.0f, 0.0f), Spot(6.0f, 4.0f, 6.0f), Spot(14.0f, 0.0f, 8.0f), Spot(8.0f, -6.0f, 4.0f), Spot(2.0f, -2.0f) };
        Run(g_server.player, path);
        g_server.player.place.facing = s_place[3];
    });
    Step(script, 1000, "the flight is over", [] { Change(g_server.player, F_UNIT_FLAGS, g_server.player.Get(F_UNIT_FLAGS) & ~UNIT_FLAGS::UNIT_FLAG_ON_TAXI); });
    Step(script, 1000, "it runs from where it landed", [] { Key(INPUT_MOVE_PLAYER_FORWARD_KEY, true); });
    Step(script, 500, "and stops", [] { Key(INPUT_MOVE_PLAYER_FORWARD_KEY, false); });

    // ---- A vehicle.
    Step(script, 500, "the cart becomes a vehicle", [] { SendVehicleData(s_cart, s_vehicleId); });
    Step(script, 2500, "the server says the character sits on its first seat", [] {
        Board(g_server.player, &s_cart, 0.0f, 0.0f, 1.0f, 0);
        TellSelf();
    });
    Step(script, 1000, "the server takes the keys from the character and gives it those of the cart", [] {
        Control(g_server.player, false);
        Control(s_cart, true);
    });
    Step(script, 1500, "forward: who moves is the active mover", [] { Key(INPUT_MOVE_PLAYER_FORWARD_KEY, true); });
    Step(script, 500, "it stops", [] { Key(INPUT_MOVE_PLAYER_FORWARD_KEY, false); });
    Step(script, 1000, "the keys are the character's again", [] {
        Control(s_cart, false);
        Control(g_server.player, true);
    });
    Step(script, 2500, "the cart runs a path with the character on it", [] {
        Path path;
        path.durationMs = 2000;
        path.points = { Spot(10.0f, -8.0f), Spot(10.0f, -3.0f) };
        Run(s_cart, path);
    });
    Step(script, 1000, "the cart goes out of range under the character", [] { Update().OutOfRange({ s_cart.guid }).Send(); });
    Step(script, 1500, "the cart returns", [] {
        Update().Create(s_cart).Send();
        SendVehicleData(s_cart, s_vehicleId);
    });
    Step(script, 2500, "the server puts the character on the ground", [] {
        Board(g_server.player, nullptr, 0.0f, 0.0f, 0.0f);
        TeleportSelf(0.0f, 0.0f, 0.0f, s_place[3]);
    });

    // ---- Far away on the same map.
    script.After(50, "the server puts the character far away, above the ground", [] {
        s_place = FAR_PLACE;
        Thing& self = g_server.player;
        Board(self, nullptr, 0.0f, 0.0f, 0.0f);
        self.place.x = s_place[0];
        self.place.y = s_place[1];
        self.place.z = s_place[2];
        self.place.facing = s_place[3];
        TellSelf();
    });
    Ground(script, "the ground is read there: the server puts the character on it");
    Align(script);
    Step(script, 1000, "it runs there", [] { Key(INPUT_MOVE_PLAYER_FORWARD_KEY, true); });
    Step(script, 500, "and stops", [] { Key(INPUT_MOVE_PLAYER_FORWARD_KEY, false); });

    // ---- Another map, from the lift.
    Step(script, 1500, "the lift is there too", [] {
        C3Vector at = Spot(6.0f, 0.0f);
        s_lift.place.x = at.x;
        s_lift.place.y = at.y;
        s_lift.place.z = at.z;
        Update().OutOfRange({ s_lift.guid, s_cart.guid }).Send();
        Update().Create(s_lift).Send();
    });
    Step(script, 1000, "the server puts the character where the lift is", DropOnLift);
    Step(script, 500, "it runs on the lift", [] { Key(INPUT_MOVE_PLAYER_FORWARD_KEY, true); });
    script.After(50, "the server sends the character to another map while it runs on the lift", [] {
        s_place = OTHER_PLACE;
        s_watched.clear();
        Board(g_server.player, nullptr, 0.0f, 0.0f, 0.0f);
        ServerChangeMap(OTHER_MAP, s_place[0], s_place[1], s_place[2], s_place[3]);
    });
    script.When("the character is on the other map", [] { return InWorld() && MapOfManager() == OTHER_MAP && HasObject(g_server.player.guid); }, 180000, [] {
        Key(INPUT_MOVE_PLAYER_FORWARD_KEY, false);
        CheckBoxes();
    });
    Ground(script, "the ground is read there: the server puts the character on it");
    Align(script);
    Step(script, 1000, "it runs on the other map", [] { Key(INPUT_MOVE_PLAYER_FORWARD_KEY, true); });
    Step(script, 300, "it leaves while it runs", [] {});

    // ---- Out, and back.
    StepsLogout(script);
    script.After(200, "nothing of the objects is left", CheckNothingLeft);
    script.After(800, "enter the world again", [] {
        g_server.player.place.x = s_place[0];
        g_server.player.place.y = s_place[1];
        g_server.player.place.z = s_ground;
        RunLua("SelectCharacter(1) EnterWorld()");
    });
    script.When("the character is in the world a second time", InWorld, 300000, [] {
        Check(HasObject(g_server.player.guid), "the client has the character");
        Check(Units::s_activeMover.m_guid == g_server.player.guid, "the character is the active mover again");
        CheckBoxes();
    });
    Ground(script, "the ground is read: the server puts the character on it");
    Align(script);
    Step(script, 1000, "it runs", [] { Key(INPUT_MOVE_PLAYER_FORWARD_KEY, true); });
    Step(script, 500, "and stops", [] { Key(INPUT_MOVE_PLAYER_FORWARD_KEY, false); });
    StepsEnd(script);
}

// ---- The load: units that all move, and the time their movement takes in a frame. Its trace is not compared.

static std::vector<Thing> s_movers;

static void MakeMovers(uint32_t from, uint32_t to) {
    Update update;

    for (uint32_t i = from; i < to; i++) {
        s_movers.push_back(MakeCreature(1000 + i, "Move Mover", 6.0f + 1.5f * static_cast<float>(i % 25), -18.0f + 1.5f * static_cast<float>(i / 25), s_place[3]));
        update.Create(s_movers.back());
    }

    update.Send();
}

// Every unit of the scene flies a circle without end.
static void MoveAll() {
    for (uint32_t i = 0; i < s_movers.size(); i++) {
        float front = 6.0f + 1.5f * static_cast<float>(i % 25);
        float side = -18.0f + 1.5f * static_cast<float>(i / 25);
        Path path;
        path.flags = SPLINEFLAG_FLYING | SPLINEFLAG_CATMULLROM | SPLINEFLAG_CYCLIC | SPLINEFLAG_ENTER_CYCLE;
        path.durationMs = 3000;
        path.points = { Spot(front, side, 1.0f), Spot(front + 2.0f, side + 2.0f, 2.0f), Spot(front, side + 4.0f, 1.0f), Spot(front - 2.0f, side + 2.0f, 2.0f) };
        Run(s_movers[i], path);
    }
}

static void Timed(Script& script, uint32_t count) {
    script.After(1000, "they all move: the time of the movement is counted", [] {
        MoveAll();
        s_moveNs = 0;
        s_moveFrames = 0;
        s_timed = true;
    });
    script.After(6000, "counted", [count] {
        s_timed = false;
        uint32_t moving = 0;

        for (const Thing& mover : s_movers) {
            Unit unit = UnitOf(mover.guid);
            moving += unit && unit.State().m_movement->m_spline ? 1 : 0;
        }

        Check(moving == count, "%u of the %u units are on their path", moving, count);
        CheckBoxes();
        Log("measure: the movement of %u movers: %u frames, %.1f microseconds a frame", count, s_moveFrames, s_moveFrames ? static_cast<double>(s_moveNs) / 1000.0 / s_moveFrames : 0.0);
    });
}

static void SceneMovesLoad(Script& script) {
    StepsStart(script, PLACE, MAP, ZONE);
    script.After(100, "the server puts the character on the ground, and 100 units around it", [] {
        TeleportSelf(0.0f, 0.0f, 0.0f, s_place[3]);
        s_movers.clear();
        s_movers.reserve(500);
        MakeMovers(0, 100);
    });
    script.When("they are there", [] { return UnitOf(s_movers.back().guid) != nullptr; }, 30000);
    Timed(script, 100);
    script.After(500, "400 more", [] { MakeMovers(100, 500); });
    script.When("they are there", [] { return UnitOf(s_movers.back().guid) != nullptr; }, 30000);
    Timed(script, 500);
    StepsEnd(script);
}

static SceneEntry s_moves1("moves-1", "where objects are and how they move, first part: the character on foot by its keys, then rooted, sped up, knocked back, teleported, dropped and killed by the server", SceneMoves1);
static SceneEntry s_moves2("moves-2", "where objects are and how they move, second part: other players by their messages, creatures on paths of every kind, two that turn to each other, death, those that go while they move", SceneMoves2);
static SceneEntry s_moves3("moves-3", "where objects are and how they move, third part: a lift that moves with riders, players and creatures that climb on, move on it and step off, a vehicle with passengers on a path, transports that go under their riders, the character on the lift", SceneMoves3);
static SceneEntry s_moves4("moves-4", "where objects are and how they move, fourth part: the character on a flight, told to sit on a vehicle, its keys taken and given back, far away, to another map from a lift, out of the world and back", SceneMoves4);
static SceneEntry s_movesLoad("moves-load", "100 then 500 units that all fly a circle: the time their movement takes in a frame, in the log", SceneMovesLoad);
