#include "game/entities/units/UnitDebug.h"
#include "game/app/DebugFeatures.h"
#include <cstdint>
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "engine/math/CImVector.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitCombat_C.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/game-objects/GameObjects.h"
#include "game/entities/game-objects/ShipPath.h"
#include "engine/console/ConsoleCommand.h"
#include "engine/console/ConsoleVar.h"
#include "engine/console/IConsole.h"
#include "engine/models/M2Model.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "engine/graphics/util/GxuDebugDraw.h"
#include "game/entities/movement/SplineMove.h"
#include "game/entities/movement/Movement_C.h"
#include "game/ui/framework/GameUI.h"
#include "game/world/shadows/ProjectTex.h"
#include "game/world/World.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/platform/TimeManager.h"
#include "game/data/dbc/DBClient.h"
#include "engine/math/cmath.h"

#ifdef WOWDECOMP_DEBUG_FEATURES

static CVar* s_cvDebugTargetPath;

// Debug feature: console command "CombatDebugForceActionOn".
// Not written yet.
static int32_t CCommand_ForceActionSet(const char* command, const char* arguments) {
    return 1;
}

// Debug feature: console command "CombatDebugForceActionOff".
// Not written yet.
static int32_t CCommand_ForceActionUnset(const char* command, const char* arguments) {
    return 1;
}

// Debug feature: console command "CombatDebugForceActionOtherOn".
// Not written yet.
static int32_t CCommand_ForceActionOnOtherSet(const char* command, const char* arguments) {
    return 1;
}

// Debug feature: console command "CombatDebugForceActionOtherOff".
// Not written yet.
static int32_t CCommand_ForceActionOnOtherUnset(const char* command, const char* arguments) {
    return 1;
}

// Debug feature: console command "CombatDebugShowFlags".
// Not written yet.
static int32_t CCommand_ForceActionShowFlags(const char* command, const char* arguments) {
    return 1;
}

// Debug feature: console command "DumpDeathHoldLogs".
// Not written yet.
static int32_t CCommand_DumpDeathHoldLogs(const char* command, const char* arguments) {
    return 1;
}

// Debug feature: console command "playercombatlogdebug".
// Not written yet.
static int32_t DebugCombatLogHandler(const char* command, const char* arguments) {
    return 1;
}

// Debug feature: combat force-action flags display.
// Not written yet.
static void ShowForceActionFlags() {
}

// Debug feature: combat debug log.
// Not written yet.
void UnitCombatDebugLogEnable(BOOL enable) {
}

// Not written yet.
void UnitDebugCombatLogOnEnable(BOOL enable) {
}

// Debug feature: unit pathing display.
// It draws the path of the movement spline of a unit (CMoveSpline, built by Units::OnMonsterMove):
//   - a flying spline: a green solid sphere at each control point and a line strip through the unit and the samples of
//     the curve;
//   - a spline on the ground, or a unit that has stopped: projected circles, green at the start the server told, red
//     at every point.
// A ground spline is [lead-in extrapolated behind the start, start, path points..., end, end again], so the start the
// server told is point 1. The circles are queued here and drawn by RenderDebugPathingCircles during the world render,
// where the client draws its selection circles. A stopped unit has no spline left: a copy of the last one is kept for
// the units shown (DebugPathLast). Points of a unit on a transport are moved to world space with its matrix.
//
// On the ground:
//   - The circles are centered on the ground below each point (World::Intersect against the collision geometry):
//     the points of a server can lie more than the half depth of a circle under it, where nothing would be drawn.
//   - A white line from the start to the end lies on the ground, sampled every yard.
//   - Small green spheres stand at the points, inside their circles.
//
// Transports: a boat or a zeppelin is a game object moving along the curve its ship builds (ShipPath::BuildLegs), not
// a unit spline. While the active player rides one, the legs of its path on the current map are drawn like a flying
// spline: green spheres at the control points and a white line along the curve, sampled every 2 yards.

// A projected circle, for this frame's queue and for a kept path.
struct DebugPathCircle {
    C3Vector m_position;
    CImVector m_color;
};

static const uint32_t DEBUG_PATH_GREEN = 0xFF00FF00; // the start, and the spheres
static const uint32_t DEBUG_PATH_RED = 0xFFFF0000; // the points

// The last path of a shown unit, still drawn after the spline is done: its circles and, for a ground path, the line draped on the ground.
// Positions are world space, or transport-local for a path on a transport.
struct DebugPathLast {
    WOWGUID m_guid;
    uint32_t m_splineId;
    uint32_t m_pointCount;
    WOWGUID m_transportGuid;
    bool m_ground; // a ground (linear) path, drawn with spheres and the draped line
    TSGrowableArray<DebugPathCircle> m_circles;
    TSGrowableArray<C3Vector> m_draped;
};

static const float DEBUG_PATH_DRAPE_STEP = 1.0f; // yards between ground samples
static const float DEBUG_PATH_GROUND_ABOVE = 3.0f; // ground search from this far above the point
static const float DEBUG_PATH_GROUND_BELOW = 10.0f; // to this far below it
static const float DEBUG_PATH_GROUND_FAR = 60.0f; // then, on a miss, from this far above to this far below
static const float DEBUG_PATH_DRAPE_LIFT = 0.1f; // the line sits this far above the ground

// The sampled curve of a flying spline, kept while the same spline (unit, spline id, point count) is shown:
// the curve of a taxi flight runs to thousands of samples.
struct DebugPathCurve {
    WOWGUID m_guid;
    uint32_t m_splineId;
    uint32_t m_pointCount;
    TSGrowableArray<C3Vector> m_samples;
};

static const uint32_t DEBUG_PATH_CURVES = 4; // locked target and player, with room to spare
static const uint32_t DEBUG_PATH_MAX_SAMPLES = 0x4000;
static DebugPathCurve s_debugPathCurves[DEBUG_PATH_CURVES];
static uint32_t s_debugPathCurveNext;
static DebugPathLast s_debugPathLast[DEBUG_PATH_CURVES];
static uint32_t s_debugPathLastNext;

// Circles queued for this frame's world render.
static TSGrowableArray<DebugPathCircle> s_debugPathCircles;

static void QueueDebugPathCircle(const C3Vector& position, const CImVector& color) {
    DebugPathCircle* circle = s_debugPathCircles.New();
    circle->m_position = position;
    circle->m_color = color;
}

static void AddDebugPathCircle(TSGrowableArray<DebugPathCircle>& circles, const C3Vector& position, uint32_t argb) {
    DebugPathCircle* circle = circles.New();
    circle->m_position = position;
    *reinterpret_cast<uint32_t*>(&circle->m_color) = argb;
}

// The ground below (or a little above) a point: first close to it, so a bridge or a roof overhead is not taken for the
// ground, then over a wider range for a server point well under (or over) the terrain.
static bool DebugPathGround(const C3Vector& point, C3Vector* ground) {
    float distance = 1.0f;

    if (World::Intersect(C3Vector(point.x, point.y, point.z + DEBUG_PATH_GROUND_ABOVE), C3Vector(point.x, point.y, point.z - DEBUG_PATH_GROUND_BELOW), ground, &distance, WORLD_QUERY_COLLISION_MASK, nullptr)) {
        return true;
    }

    distance = 1.0f;
    return World::Intersect(C3Vector(point.x, point.y, point.z + DEBUG_PATH_GROUND_FAR), C3Vector(point.x, point.y, point.z - DEBUG_PATH_GROUND_FAR), ground, &distance, WORLD_QUERY_COLLISION_MASK, nullptr) != 0;
}

// Drops the points of a line onto the ground. A point with no ground below takes the height of the nearest point that
// has some, so a miss never pulls the line down to the server height under the terrain; with no ground anywhere, the
// points keep their height. Returns the number of misses.
static uint32_t DrapeDebugPath(C3Vector* points, uint32_t count) {
    static TSGrowableArray<uint8_t> found;
    found.SetCount(count);
    uint32_t misses = 0;
    int32_t lastFound = -1;

    for (uint32_t i = 0; i < count; i++) {
        C3Vector hit;
        found.m_data[i] = DebugPathGround(points[i], &hit);

        if (found.m_data[i]) {
            points[i].z = hit.z + DEBUG_PATH_DRAPE_LIFT;
            lastFound = static_cast<int32_t>(i);
        } else {
            misses++;
        }
    }

    if (!misses || lastFound < 0) {
        return misses;
    }

    for (uint32_t i = 0; i < count; i++) {
        if (found.m_data[i]) {
            continue;
        }

        float best = 0.0f;
        uint32_t bestDistance = UINT32_MAX;

        for (uint32_t j = 0; j < count; j++) {
            uint32_t d = j > i ? j - i : i - j;

            if (found.m_data[j] && d < bestDistance) {
                bestDistance = d;
                best = points[j].z;
            }
        }

        points[i].z = best;
    }

    return misses;
}

static DebugPathLast* FindDebugPathLast(const WOWGUID& guid) {
    for (uint32_t i = 0; i < DEBUG_PATH_CURVES; i++) {
        if (s_debugPathLast[i].m_guid == guid) {
            return &s_debugPathLast[i];
        }
    }

    return nullptr;
}

// Builds the kept path of the unit's spline when it is a new one.
static void RememberDebugPath(const WOWGUID& guid, CMoveSpline* spline, const WOWGUID& transportGuid) {
    C3Spline_CatmullRom& path = spline->spline;
    DebugPathLast* last = FindDebugPathLast(guid);

    if (!last) {
        last = &s_debugPathLast[s_debugPathLastNext];
        s_debugPathLastNext = (s_debugPathLastNext + 1) % DEBUG_PATH_CURVES;
        last->m_guid = guid;
    } else if (last->m_splineId == spline->id && last->m_pointCount == path.pointCount) {
        return;
    }

    uint32_t count = path.pointCount;
    last->m_splineId = spline->id;
    last->m_pointCount = count;
    last->m_transportGuid = transportGuid;
    last->m_circles.SetCount(0);
    last->m_draped.SetCount(0);

    if (!count) {
        return;
    }

    // Ground positions are looked up for a ground path in world space only: a flying path ends in the air,
    // where nothing can be drawn on, and a transport deck is not below a
    // transport-local point until the point is moved.
    bool ground = path.GetSplineMode() != MODE_CATMULLROM && !transportGuid;
    last->m_ground = path.GetSplineMode() != MODE_CATMULLROM;

    // The circle centers: every point, dropped onto the ground for a ground path (DrapeDebugPath lifts them by
    // DEBUG_PATH_DRAPE_LIFT, taken off again: the projection box is centered on the ground).
    static TSGrowableArray<C3Vector> centers;
    centers.SetCount(count);

    for (uint32_t i = 0; i < count; i++) {
        centers.m_data[i] = path.Point(i);
    }

    uint32_t misses = 0;

    if (ground) {
        misses += DrapeDebugPath(centers.m_data, count);

        for (uint32_t i = 0; i < count; i++) {
            centers.m_data[i].z -= DEBUG_PATH_DRAPE_LIFT;
        }
    }

    // Green at the server location, then red at every point.
    AddDebugPathCircle(last->m_circles, centers.m_data[count > 1 ? 1 : 0], DEBUG_PATH_GREEN);

    for (uint32_t i = 0; i < count; i++) {
        AddDebugPathCircle(last->m_circles, centers.m_data[i], DEBUG_PATH_RED);
    }

    if (path.GetSplineMode() == MODE_CATMULLROM || count < 3) {
        return;
    }

    // The line, from the start (point 1) to the end (point count - 2), leaving out the extrapolated lead-in and the
    // repeated end, sampled every yard. Draped on the ground in world space; straight on a transport.
    for (uint32_t i = 1; i + 2 < count; i++) {
        const C3Vector& a = path.Point(i);
        const C3Vector& b = path.Point(i + 1);
        float dx = b.x - a.x;
        float dy = b.y - a.y;
        uint32_t steps = static_cast<uint32_t>(CMath::sqrt_(dx * dx + dy * dy) / DEBUG_PATH_DRAPE_STEP) + 1;

        if (!ground || last->m_draped.m_count + steps > DEBUG_PATH_MAX_SAMPLES) {
            steps = 1;
        }

        for (uint32_t s = 0; s < steps; s++) {
            float t = static_cast<float>(s) / steps;
            *last->m_draped.New() = C3Vector(a.x + dx * t, a.y + dy * t, a.z + (b.z - a.z) * t);
        }
    }

    *last->m_draped.New() = path.Point(count - 2);

    if (ground) {
        misses += DrapeDebugPath(last->m_draped.m_data, last->m_draped.m_count);
    }

    // A server path the ground lookups could not follow (out of the loaded map, or far from the
    // terrain), with the end's server height and the height drawn.
    if (misses) {
        const C3Vector& end = path.Point(count - 2);
        const C3Vector& drawn = last->m_draped.m_data[last->m_draped.m_count - 1];
        ConsoleWriteA("DebugTargetPath: no ground under %u of %u path samples; end at server z %.2f, drawn at z %.2f", WARNING_COLOR, misses, count + last->m_draped.m_count, end.z, drawn.z);
    }
}

// Draws a white line strip through points, moved to world space by an optional transport matrix.
static void DrawDebugPathStrip(const C3Vector* points, uint32_t count, const C44Matrix* transport) {
    CImVector white(0xFF, 0xFF, 0xFF, 0xFF);

    for (uint32_t i = 1; i < count; i++) {
        C3Vector start = points[i - 1];
        C3Vector end = points[i];

        if (transport) {
            start = start * *transport;
            end = end * *transport;
        }

        GxuDebugDrawLine(start, end, white, GXUDEBUGSTYLE_SOLID);
    }
}

// The spheres of a path on the ground are smaller: its circles are 1 yard across, and a 0.5 sphere centered on the ground would cover its circle completely.
static const float DEBUG_PATH_SPHERE_RADIUS = 0.5f;
static const float DEBUG_PATH_GROUND_SPHERE_RADIUS = 0.15f;

static void DrawDebugPathSphere(const C3Vector& point, float radius = DEBUG_PATH_SPHERE_RADIUS) {
    CImVector green(0x00, 0xFF, 0x00, 0xFF);
    C44Matrix sphere;
    sphere.a0 = radius;
    sphere.b1 = radius;
    sphere.c2 = radius;
    sphere.d0 = point.x;
    sphere.d1 = point.y;
    sphere.d2 = point.z;
    GxuDebugDrawShape(GXUDEBUGSHAPE_SPHERE, sphere, green, GXUDEBUGSTYLE_SOLID);
}

// The sampled curve of the active player's transport path, kept while the player rides the same transport on the
// same map.
static const float DEBUG_SHIP_PATH_STEP = 2.0f; // yards between samples
static WOWGUID s_debugShipGuid;
static int32_t s_debugShipMapId = -1;
static TSGrowableArray<C3Vector> s_debugShipControl;
static TSGrowableArray<uint32_t> s_debugShipLegEnds; // end of each leg's samples in s_debugShipSamples
static TSGrowableArray<C3Vector> s_debugShipSamples;

static void RenderDebugShipPath(const WOWGUID& transportGuid) {
    GameObject object = GameObject::Find(transportGuid);

    if (!object) {
        return;
    }

    ShipPath* shipPath = GameObjects::GetShipPath(object);

    if (!shipPath || !shipPath->GetLegCount()) {
        return;
    }

    int32_t mapId = World::QueryMapId();

    if (s_debugShipGuid != transportGuid || s_debugShipMapId != mapId) {
        s_debugShipGuid = transportGuid;
        s_debugShipMapId = mapId;
        s_debugShipControl.SetCount(0);
        s_debugShipLegEnds.SetCount(0);
        s_debugShipSamples.SetCount(0);

        for (uint32_t l = 0; l < shipPath->GetLegCount(); l++) {
            ShipPath::Leg& leg = shipPath->GetLeg(l);

            if (leg.m_mapId != mapId) {
                continue;
            }

            C3Spline_CatmullRom& path = leg.m_spline;

            for (uint32_t i = 0; i < path.pointCount; i++) {
                *s_debugShipControl.New() = path.Point(i);
            }

            if (path.pointCount > 3 && path.cachedLength > 0.0f) {
                float step = DEBUG_SHIP_PATH_STEP / path.cachedLength;

                if (step < 1.0f / DEBUG_PATH_MAX_SAMPLES) {
                    step = 1.0f / DEBUG_PATH_MAX_SAMPLES;
                }

                for (float t = 0.0f; t < 1.0f; t += step) {
                    path.Pos(t, *s_debugShipSamples.New(), C3Spline::EVAL_ARCLENGTH);
                }

                path.Pos(1.0f, *s_debugShipSamples.New(), C3Spline::EVAL_ARCLENGTH);
            }

            *s_debugShipLegEnds.New() = s_debugShipSamples.m_count;
        }
    }

    for (uint32_t i = 0; i < s_debugShipControl.m_count; i++) {
        DrawDebugPathSphere(s_debugShipControl.m_data[i]);
    }

    uint32_t begin = 0;

    for (uint32_t l = 0; l < s_debugShipLegEnds.m_count; l++) {
        uint32_t end = s_debugShipLegEnds.m_data[l];
        DrawDebugPathStrip(s_debugShipSamples.m_data + begin, end - begin, nullptr);
        begin = end;
    }
}

static const TSGrowableArray<C3Vector>& SampleDebugPathCurve(const WOWGUID& guid, CMoveSpline* spline) {
    C3Spline_CatmullRom& path = spline->spline;

    for (uint32_t i = 0; i < DEBUG_PATH_CURVES; i++) {
        DebugPathCurve& curve = s_debugPathCurves[i];

        if (curve.m_guid == guid && curve.m_splineId == spline->id && curve.m_pointCount == path.pointCount) {
            return curve.m_samples;
        }
    }

    DebugPathCurve& curve = s_debugPathCurves[s_debugPathCurveNext];
    s_debugPathCurveNext = (s_debugPathCurveNext + 1) % DEBUG_PATH_CURVES;
    curve.m_guid = guid;
    curve.m_splineId = spline->id;
    curve.m_pointCount = path.pointCount;
    curve.m_samples.SetCount(0);

    // C3Spline::SetPoints computes the length only for more than 3 points; with fewer the curve is not evaluated.
    if (path.pointCount <= 3 || path.cachedLength <= 0.0f) {
        return curve.m_samples;
    }

    float step = 1.0f / (path.cachedLength * 3.0f);

    if (step < 1.0f / DEBUG_PATH_MAX_SAMPLES) {
        step = 1.0f / DEBUG_PATH_MAX_SAMPLES;
    }

    for (float t = 0.0f; t < 1.0f; t += step) {
        path.Pos(t, *curve.m_samples.New(), C3Spline::EVAL_ARCLENGTH);
    }

    return curve.m_samples;
}

void Units::RenderDebugPathing(Unit unit) {
    const WOWGUID& guid = unit->m_obj->m_guid;
    CMoveSpline* spline = unit.State().m_movement->m_spline;
    bool moving = spline && !(spline->flags & SPLINEFLAG_DONE) && spline->spline.pointCount;

    if (moving) {
        RememberDebugPath(guid, spline, unit.State().m_movement->GetTransportGUID());
    }

    if (!moving || spline->spline.GetSplineMode() != MODE_CATMULLROM) {
        // Ground move, or the unit stopped: the kept path's circles and line.
        DebugPathLast* last = FindDebugPathLast(guid);

        if (!last) {
            return;
        }

        C44Matrix lastTransport;
        bool lastOnTransport = last->m_transportGuid && MovementGetTransportMtxSafe(last->m_transportGuid, &lastTransport);

        if (last->m_transportGuid && !lastOnTransport) {
            return;
        }

        for (uint32_t i = 0; i < last->m_circles.m_count; i++) {
            const DebugPathCircle& circle = last->m_circles.m_data[i];
            C3Vector point = circle.m_position;

            if (lastOnTransport) {
                point = point * lastTransport;
            }

            QueueDebugPathCircle(point, circle.m_color);
        }

        // Small green spheres at the ground path's points, from the start (circle 2, point 1) to the
        // end (point count - 2), inside their circles. Centered on the ground, they show as half spheres.
        for (uint32_t i = 2; last->m_ground && i + 1 < last->m_circles.m_count; i++) {
            C3Vector point = last->m_circles.m_data[i].m_position;

            if (lastOnTransport) {
                point = point * lastTransport;
            }

            DrawDebugPathSphere(point, DEBUG_PATH_GROUND_SPHERE_RADIUS);
        }

        DrawDebugPathStrip(last->m_draped.m_data, last->m_draped.m_count, lastOnTransport ? &lastTransport : nullptr);
        return;
    }

    C3Spline_CatmullRom& path = spline->spline;
    uint32_t count = path.pointCount;
    C44Matrix transport;
    bool onTransport = unit.State().m_movement->GetTransportGUID() && MovementGetTransportMtxSafe(unit.State().m_movement->GetTransportGUID(), &transport);

    for (uint32_t i = 0; i < count; i++) {
        C3Vector point = path.Point(i);

        if (onTransport) {
            point = point * transport;
        }

        DrawDebugPathSphere(point);
    }

    // The line strip through the samples.
    const TSGrowableArray<C3Vector>& samples = SampleDebugPathCurve(unit->m_obj->m_guid, spline);
    DrawDebugPathStrip(samples.m_data, samples.m_count, onTransport ? &transport : nullptr);
}

// The circles: SetCircleRenderStates and a projected 1 x 1 yard box, 2 yards deep, centered on the circle's
// position, fade 0.5. The query and the polygon offset are those of the selection circles. Called by
// CGWorldFrame::OnWorldRender right after the selection circles.
void RenderDebugPathingCircles() {
    if (!s_debugPathCircles.m_count) {
        return;
    }

    g_theGxDevicePtr->RsPush();

    if (CGObject_C::SetCircleRenderStates()) {
        for (uint32_t i = 0; i < s_debugPathCircles.m_count; i++) {
            const DebugPathCircle& circle = s_debugPathCircles.m_data[i];
            CAaBox box;
            box.b = C3Vector(circle.m_position.x - 0.5f, circle.m_position.y - 0.5f, circle.m_position.z - 1.0f);
            box.t = C3Vector(circle.m_position.x + 0.5f, circle.m_position.y + 0.5f, circle.m_position.z + 1.0f);
            ProjectTex::Render2d(box, circle.m_color, nullptr, 0.5f, WORLD_QUERY_RENDER_MASK, PROJECT_TEX_NONE, 0.4f);
        }
    }

    g_theGxDevicePtr->RsPop();
    s_debugPathCircles.SetCount(0);
}

// Called from Units::PreAnimate: with DebugTargetPath set, the paths of the locked target and of the active player.
void Units::DebugPathingPreAnimate(Unit unit) {
    if (!s_cvDebugTargetPath || !s_cvDebugTargetPath->m_intValue) {
        return;
    }

    WOWGUID guid = unit->m_obj->m_guid;

    if (guid == CGGameUI::m_lockedTarget || guid == ClntObjMgrGetActivePlayer()) {
        Units::RenderDebugPathing(unit);
    }

    // The path of the transport the active player rides.
    if (guid == ClntObjMgrGetActivePlayer() && unit.State().m_movement->GetTransportGUID()) {
        RenderDebugShipPath(unit.State().m_movement->GetTransportGUID());
    }
}

// Debug feature: combat hit-roll debug.
// Not written yet.
void Units::SetDebugHitRolls(Unit unit, const ATTACKROUNDINFO& info) {
}

// Not written yet.
int32_t Units::GetDebugStateInfo(Unit unit, ATTACKROUNDINFO* info) {
    return 0;
}

// Debug feature: player bounding sphere display.
// Flips boundsPresent and shows or hides the bounding sphere on the active player's model (CM2Model::ShowBoundingSphere
// / HideBounds, drawn through the Gxu debug-draw module).
static bool s_boundsPresent;

void Players::TogglePlayerBounds() {
    CGObject_C* player = ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__);
    CM2Model* model = player ? player->GetObjectModel() : nullptr;

    if (!model) {
        return;
    }

    bool wasPresent = s_boundsPresent;
    s_boundsPresent = !s_boundsPresent;

    if (wasPresent) {
        model->HideBounds();
    } else {
        model->ShowBoundingSphere();
    }
}

// Debug feature: the anim debug target.
// The console command animDebug sets it. CM2Model::SetBoneSequence reports every sequence to AnimDebugSequence, which
// prints those of the model of the target to the console: what is played, and what it falls back to.
static WOWGUID s_animDebugTarget;

// Key bone names, indexed by KEY_BONE_ID (M2Model.h). 0..26 (KEY_BONE_ARM_L..KEY_BONE_ROOT), then the wheels
// (KEY_BONE_WHEEL1..8), named after the enum.
static const char* const s_animDebugKeyBoneNames[NUM_KEY_BONES] = {
    "ArmL", "ArmR", "ShoulderL", "ShoulderR", "SpineLow", "Waist", "Head", "Jaw",
    "IndexFingerR", "MiddleFingerR", "PinkyFingerR", "RingFingerR", "ThumbR",
    "IndexFingerL", "MiddleFingerL", "PinkyFingerL", "RingFingerL", "ThumbL",
    "$BTH", "$CSR", "$CSL", "_Breath", "_Name", "_NameMount", "$CHD", "$CCH", "Root",
    "Wheel1", "Wheel2", "Wheel3", "Wheel4", "Wheel5", "Wheel6", "Wheel7", "Wheel8",
};

// The table follows KEY_BONE_ID (M2Model.h): check a few anchors, so that a change to the enum shows here.
static_assert(KEY_BONE_THUMB_L == 17 && KEY_BONE_ROOT == 26 && KEY_BONE_WHEEL1 == 27 && NUM_KEY_BONES == 35, "s_animDebugKeyBoneNames follows KEY_BONE_ID");

static const char* AnimDebugName(uint32_t animationId) {
    const AnimationDataRec* rec = g_animationDataDB.GetRecord(animationId);
    return rec && rec->m_name ? rec->m_name : "?";
}

static void AnimDebugSequence(CM2Model* model, uint32_t boneId, uint32_t requestedId, uint32_t playedId) {
    CGObject_C* object = ClntObjMgrObjectPtr(s_animDebugTarget, TYPE_UNIT, __FILE__, __LINE__);

    if (!object || object->m_worldModel != model) {
        return;
    }

    const char* unitName = object->GetObjectName();

    if (!unitName) {
        unitName = "?";
    }

    if (requestedId != playedId) {
        ConsoleWriteA("**** \"%s\" doesn't have \"%s\", falling back to \"%s\"", DEFAULT_COLOR, unitName, AnimDebugName(requestedId), AnimDebugName(playedId));
    }

    if (boneId == M2_KEY_BONE_NONE) {
        ConsoleWriteA("**** %u \"%s\" \"%s\" playing", DEFAULT_COLOR, OsGetAsyncTimeMs(), unitName, AnimDebugName(playedId));
    } else {
        if (boneId < NUM_KEY_BONES) {
            ConsoleWriteA("**** %u \"%s\" \"%s\" playing on bone \"%s\"", DEFAULT_COLOR, OsGetAsyncTimeMs(), unitName, AnimDebugName(playedId), s_animDebugKeyBoneNames[boneId]);
        } else {
            ConsoleWriteA("**** %u \"%s\" \"%s\" playing on key bone %u", DEFAULT_COLOR, OsGetAsyncTimeMs(), unitName, AnimDebugName(playedId), boneId);
        }
    }
}

static int32_t CCommand_AnimDebug(const char* command, const char* arguments) {
    s_animDebugTarget = CGGameUI::m_lockedTarget;
    CGObject_C* object = s_animDebugTarget ? ClntObjMgrObjectPtr(s_animDebugTarget, TYPE_UNIT, __FILE__, __LINE__) : nullptr;

    if (object) {
        const char* unitName = object->GetObjectName();
        ConsoleWriteA("Debugging anims for %s", DEFAULT_COLOR, unitName ? unitName : "?");
        CM2Model::s_debugSequenceCallback = AnimDebugSequence;
    } else {
        s_animDebugTarget = WOWGUID();
        ConsoleWrite("No anim debug target", DEFAULT_COLOR);
        CM2Model::s_debugSequenceCallback = nullptr;
    }

    return 1;
}

static CVar* s_cvShowEffectsStandalone;

// Debug feature: registers the debug commands and the debug CVars of units.
void UnitDebugRegisterConsoleCommands() {
    ConsoleCommandRegister("CombatDebugForceActionOn", CCommand_ForceActionSet, CATEGORY_DEBUG, nullptr);
    ConsoleCommandRegister("CombatDebugForceActionOff", CCommand_ForceActionUnset, CATEGORY_DEBUG, nullptr);
    ConsoleCommandRegister("CombatDebugForceActionOtherOn", CCommand_ForceActionOnOtherSet, CATEGORY_DEBUG, nullptr);
    ConsoleCommandRegister("CombatDebugForceActionOtherOff", CCommand_ForceActionOnOtherUnset, CATEGORY_DEBUG, nullptr);
    ConsoleCommandRegister("CombatDebugShowFlags", CCommand_ForceActionShowFlags, CATEGORY_DEBUG, nullptr);
    ConsoleCommandRegister("DumpDeathHoldLogs", CCommand_DumpDeathHoldLogs, CATEGORY_DEBUG, nullptr);
    ConsoleCommandRegister("playercombatlogdebug", DebugCombatLogHandler, CATEGORY_DEBUG, nullptr);
    ConsoleCommandRegister("animDebug", CCommand_AnimDebug, CATEGORY_DEBUG, "Logs the animations of the target (no target: off)");
    s_cvDebugTargetPath = CVar::Register("DebugTargetPath", nullptr, CVAR_FLAGS::CVAR_NONE, "0", nullptr, CATEGORY_DEBUG, false, nullptr, false);
    s_cvShowEffectsStandalone = CVar::Register("showEffectsStandalone", nullptr, CVAR_FLAGS::CVAR_NONE, "0", nullptr, CATEGORY_DEBUG, false, nullptr, false);
}

#endif
