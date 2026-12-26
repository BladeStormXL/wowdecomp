#include "game/world/buildings/BuildingData.h"
#include "game/world/shadows/ShadowMaps.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <vector>
#include "engine/base/Profile.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/device/modern-programs/SunMaps.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Scene.h"
#include "engine/models/M2Shared.h"
#include "engine/models/ModelDraws.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/graphics/shader-effects/CShaderEffect.h"
#include "engine/graphics/shader-effects/ShadowCache.h"
#include "engine/math/C3Vector.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/math/geometry/CFrustum.h"
#include "engine/math/geometry/CRect.h"
#include "engine/math/geometry/CiRect.h"
#include "game/world/map/MapDefs.h"
#include "game/world/map/CMap.h"
#include "game/world/terrain/CMapArea.h"
#include "game/world/map/CMapBaseObjLink.h"
#include "game/world/terrain/CMapChunk.h"
#include "game/world/buildings/CMapObj.h"
#include "game/world/visibility/CWorldOcclusion.h"
#include "game/world/doodads/MapDoodadDef.h"
#include "game/world/buildings/MapObjDef.h"
#include "game/world/buildings/MapObjGroup.h"
#include "game/world/shadows/ShadowQuery.h"
#include "game/world/World.h"
#include "game/world/visibility/WorldView.h"

// See ShadowMaps.h.

namespace {

/// The shadow map is cut in TILES x TILES squares, to restore only those a moving caster was drawn over, where it is seen.
const uint32_t TILES = 16;
/// Turning by this much moves the shadow of the top of a high tree by less than a texel of the finest map.
const float SUN_STEP = 0.0003f;
/// The light jumped rather than turned: every map has to follow at once.
const float SUN_JUMP = 0.01f;
/// The casters a frame looks at for the far maps, which have thousands, when it is short: a tenth of a millisecond.
const uint32_t STEP_CASTERS = 300;
/// A longer frame looks at more of them, for the maps not to fall behind.
const uint32_t STEP_MS = 17;
/// The longest time a step of the far maps makes up for: the maps are not updated inside buildings, nor during a hitch.
const uint32_t MAX_ELAPSED_MS = 100;
/// The most a frame looks at for a map the window is about to leave, or that has the old shadow of a map object that moves,
/// in times what it does otherwise.
const uint32_t MAX_STEPS = 4;
/// A static map is drawn again when the window has gone this part of the margin from its middle, and it is drawn ahead of
/// the window by the other part.
const float TURN_BACK = 0.5f;
const float AHEAD = 0.4f;
/// Milliseconds between two gatherings of the casters of a map of few casters, and of one of many.
const uint32_t NEAR_CHECK_MS = 100;
const uint32_t FAR_CHECK_MS = 500;
/// Milliseconds between two drawings of a map of the many far casters, that some enter or leave at each step of the camera.
const uint32_t FAR_MS = 1000;
/// The same for a map drawn again because levels of its textures came back.
const uint32_t SHARPER_MS = 1000;
/// The bands move by steps of this many yards, as the original's do.
const float s_steps[CShadowCache::NUM_MAPS] = { 0.0f, 2.0f, 4.0f, 16.0f };

// The maps fitted to the view.

/// Up to which distance along the view a map alone is read, at least.
const float ONLY_SPLIT = 55.0f;
/// The third of four maps: as the middle band of the squares around the player.
const float THIRD_SPLIT = 160.0f;
/// And the second: past it the width a soft edge has in the programs of the newer client, two texels, is no less than that of its
/// own pictures. Never less than this many times the first split, which follows the camera.
const float SECOND_SPLIT = 55.0f;
const float SECOND_SPLIT_RATIO = 1.6f;
/// Two maps are mixed from this share of the distance on up to which the nearer one is read: as FITTED_MIX_FROM of the programs,
/// the newer ones mix them later.
const float MIX_FROM = 0.78f;
/// From this size of a map on, each of four maps ends as many times farther than the one before, with the first where it is
/// the least: a texel then grows by the same factor wherever two maps meet, and no map is coarser than the band of the squares
/// it stands for.
const uint32_t EVEN_SPLITS_SIZE = 4096;
/// The first split holds the player: its distance from the camera and this much more, between these two, on steps.
const float PLAYER_ROOM = 8.0f;
const float LEAST_FIRST_SPLIT = 18.0f;
const float MOST_FIRST_SPLIT = 38.0f;
const float FIRST_SPLIT_STEP = 5.0f;
/// It comes down a step only when the player is this much inside the step below: a zoom that wavers changes nothing.
const float FIRST_SPLIT_SLACK = 1.5f;
/// A far map has room for a camera this far from the viewer, and for one farther by steps, up to the most a player zooms out. One
/// even farther looks at something else: the far maps then go with it.
const float CAMERA_ROOM = 30.0f;
const float CAMERA_ROOM_STEP = 10.0f;
const float MOST_CAMERA_ROOM = 60.0f;
/// A far map moves by steps of this many yards: up to this split, and past it.
const float NEAR_SPLIT = 300.0f;
const float FAR_STEPS[2] = { 4.0f, 16.0f };
/// The texels at each edge of a map that its readers need around a place: the widest ring of points, the filter and
/// the grid.
const float READ_TEXELS = 6.0f;
/// The share of the side of the last map that gives its whole shadow: it fades in the rest.
const float LAST_WHOLE_SHARE = 0.8f;
/// A half side stays what it was while the plan asks for no more, and for less by no more than this share: the numbers
/// of a view wobble in their last digits, and another half side draws the map again.
const float SAME_HALF_SIDE = 0.002f;
/// What a reader takes off its depth: this, and this share of a texel of the map, in yards.
const float DEPTH_OFFSET = 0.02f;
const float DEPTH_OFFSET_TEXELS = 0.25f;
/// The shadow of what a map before holds reaches this share of its distance further.
const float SHADOW_REACH = 0.25f;
/// The distance from the viewer to the camera is rounded up to a multiple of it.
const float ZOOM_STEP = 5.0f;
/// Going further than this between two frames is a jump, not a move.
const float JUMP = 10.0f;
/// How far the camera goes before the doodads too small to be seen are told again.
const float SIZE_STEP = 8.0f;

/// Set in the address of a doodad that was freed, among the events: never set in the address of an object.
const uintptr_t FREED = 1;

/// What a static map was drawn with.
struct StaticMap {
    /// The middle of the static map, and the light it was drawn with.
    C3Vector anchor = C3Vector(0.0f, 0.0f, 0.0f);
    C3Vector sunDir = C3Vector(0.0f, 0.0f, 0.0f);
    /// The axes of the map in the world, and what its look-at was given as the way up to make them.
    C3Vector hint = C3Vector(1.0f, 0.0f, 0.0f);
    C3Vector right = C3Vector(0.0f, 0.0f, 0.0f);
    C3Vector up = C3Vector(0.0f, 0.0f, 0.0f);
    float radius = 0.0f;
    float texel = 0.0f;
    /// Around the casters.
    CAaBox extents = CAaBox(C3Vector(0.0f, 0.0f, 0.0f), C3Vector(0.0f, 0.0f, 0.0f));
    /// Of the casters it was drawn with, and of the map objects alone, that the camera does not change.
    uint64_t signature = 0;
    uint64_t groups = 0;
    /// The levels the textures of these casters lacked together (TextureLackedLevels): the holes of the leaves were rounder.
    uint32_t lacked = 0;
    /// The addresses of the doodads around it that are drawn each frame, in order.
    std::vector<uintptr_t> animated;
    /// The map objects it was drawn with, and those of them that have started to move since: their shadow is still there,
    /// not to be drawn twice.
    std::vector<CMapObjDef*> mapObjDefs;
    std::vector<CMapObjDef*> departed;
};

/// A shadow map, with the static map it is a window of.
struct ShadowMap : StaticMap {
    /// The static map holds what the members say.
    bool valid = false;
    /// A caster of the static map has started to move: it has to be drawn again without it.
    bool stale = false;
    /// A still caster was placed in it or freed: its casters have to be looked at now, and drawn if they have changed.
    bool urgent = false;
    /// From the middle of the static map to that of the window, in texels along right and up.
    int32_t x = 0;
    int32_t y = 0;
    /// The middle of the window.
    C3Vector center = C3Vector(0.0f, 0.0f, 0.0f);
    /// How many casters were looked at the last time, to tell how long the next one takes.
    uint32_t casters = 0;
    /// When the casters were last gathered, and when they were found to be others.
    uint32_t checked = 0;
    uint32_t changed = 0;
    /// The tiles of the shadow map that hold those of the window and nothing else, a bit each.
    uint16_t clean[TILES] = {};
};

/**
 * A walk through the casters around a static map, to draw it or to tell whether they have changed. It can stop at any map
 * object group and any row of chunks, and go on from there on a later frame: no caster is kept from one step to the next.
 */
struct Gathering {
    bool active = false;
    /// Spread over several frames.
    bool steps = false;
    /// For ShadowMap::urgent.
    bool urgent = false;
    /// Each step draws what it gathered.
    bool draw = false;
    /// Only what casts on what the camera sees is gathered: for a map that is drawn whole each frame.
    bool seen = false;
    /// The next step to draw is the first: it clears the static map.
    bool clear = false;
    uint32_t index = 0;
    HTEXTURE texture = nullptr;
    StaticMap map;
    CShadowCacheQueryData data;
    /// The middle of the last band, whose near plane stands for the light when it looks behind the hills.
    C3Vector farthest = C3Vector(0.0f, 0.0f, 0.0f);
    /// The camera, for every step to see the same doodads.
    C3Vector view = C3Vector(0.0f, 0.0f, 0.0f);
    /// The same, for what is left out for its size: s_sizeView.
    C3Vector sizeView = C3Vector(0.0f, 0.0f, 0.0f);
    /// A doodad seen from no further than its fade level is all in the map before this one.
    bool covered[5] = {};
    /// Of the doodads visited: one of their shadowTags when it is in steps, since the others go on between them, or their
    /// queryTag.
    uint32_t tag = 0;
    /// The casters looked at so far.
    uint32_t casters = 0;
    /// Where the next step starts: the map object, null when they are all done, and its group, then the chunk.
    CMapObjDef* def = nullptr;
    uint32_t group = 0;
    CiRect chunks;
    int32_t row = 0;
    int32_t col = 0;
    std::vector<CMapObjDef*> movingDefs;
    /// Those of s_events since the first step.
    std::vector<uintptr_t> events;
};

ShadowMap s_maps[CShadowCache::NUM_MAPS];
/// The map objects that move, wherever they are.
std::vector<CMapObjDef*> s_movingDefs;
/// The first of the maps the casters are gathered for, null while they are not drawn over a copy.
ShadowMap* s_gathering;
/// The gatherings for the far maps, spread over several frames.
Gathering s_far[CShadowCache::NUM_FAR_MAPS];
/// The casters the frames before left for the next step to look at.
uint32_t s_owed;
/// The one for the maps done in one frame.
Gathering s_now;
/// The doodads to draw each frame that were placed since the last frame, and those freed, in the order it happened.
std::vector<uintptr_t> s_events;
/// Another map was loaded.
bool s_loaded;
uint32_t s_shadowTag;
uint32_t s_lastTime;
/// The viewer and the camera on the last frame.
C3Vector s_lastPos = C3Vector(0.0f, 0.0f, 0.0f);
C3Vector s_lastView = C3Vector(0.0f, 0.0f, 0.0f);
/// Where the doodads too small to be seen are told from. It follows the camera by steps, for those that come and go to do so together:
/// each time has the map drawn again.
C3Vector s_sizeView = C3Vector(0.0f, 0.0f, 0.0f);
uint32_t s_generation;
/// The interior map was cleared and nothing was drawn into it since.
bool s_interiorClear;
/// With maps fitted to the view: where the interior map is, and the half of its side, as for squares around the player.
StaticMap s_interior;
const float INTERIOR_RADIUS = 20.0f;
/// The light the fitted maps are drawn along. The sun turns a little on each frame, and a map drawn each frame along another
/// light would have its edges crawl: it waits until the sun has turned by SUN_STEP.
C3Vector s_heldSun = C3Vector(0.0f, 0.0f, 0.0f);

/// The squares of the maps fitted to the view, as the last plan gave them.
struct Squares {
    float firstSplit = 0.0f;
    /// How far from the viewer the camera may be for the far maps to hold what it sees.
    float room = 0.0f;
    float radii[CShadowCache::NUM_MAPS] = {};
    float steps[CShadowCache::NUM_MAPS] = {};
    float slopes[CShadowCache::NUM_MAPS] = {};
    /// Where each map starts to be read, along the view.
    float nearest[CShadowCache::NUM_MAPS] = {};
    C3Vector centers[CShadowCache::NUM_MAPS];
    /// Of the plan, null without one.
    C3Vector down = C3Vector(0.0f, 0.0f, 0.0f);
};

Squares s_squares;

uint32_t MapCount() {
    return CShadowCache::s_mapCount;
}

uint32_t FarMap() {
    return CShadowCache::FirstFarMap();
}

bool IsFar(uint32_t map) {
    return map >= FarMap();
}

/// A map with a static map: the others are drawn whole each frame.
bool IsKept(uint32_t map) {
    return CShadowCache::s_staticShadows[map] != nullptr;
}

float StepOf(uint32_t map) {
    return CShadowCache::IsFitted() ? s_squares.steps[map] : s_steps[map];
}

bool Contains(const std::vector<CMapObjDef*>& defs, const CMapObjDef* def) {
    return std::find(defs.begin(), defs.end(), def) != defs.end();
}

void Remove(std::vector<CMapObjDef*>& defs, const CMapObjDef* def) {
    defs.erase(std::remove(defs.begin(), defs.end(), def), defs.end());
}

float Dot(const C3Vector& a, const C3Vector& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

uint64_t Mix(uint64_t hash, uint64_t value) {
    hash = (hash ^ value) * 0x9E3779B97F4A7C15ull;
    return hash ^ (hash >> 32);
}

uint64_t Mix(uint64_t hash, const C44Matrix& matrix) {
    uint64_t values[sizeof(C44Matrix) / sizeof(uint64_t)];
    memcpy(values, &matrix, sizeof(values));

    for (const uint64_t value : values) {
        hash = Mix(hash, value);
    }

    return hash;
}

CShadowBand& Band(uint32_t map) {
    return map ? CShadowCache::s_extShadowBands[map - 1] : CShadowCache::s_extDynShadow;
}

/// The depth texture of a map.
HTEXTURE MapTexture(uint32_t map) {
    return Band(map).m_textures[map ? 0 : 1];
}

void SetAxes(StaticMap& map, const C3Vector& up) {
    // Those of GxuXformCreateLookAtXXX.
    map.right = C3Vector::Cross(up, map.sunDir);
    map.right.Normalize();
    map.up = C3Vector::Cross(map.sunDir, map.right);
    map.up.Normalize();
}

/// The window of a static map around a point, on its texels.
struct Window {
    /// From the middle of the static map, in texels along right and up.
    int32_t x;
    int32_t y;
    C3Vector center;
    /// The larger of the distances to the middle of the static map, in texels.
    float distance;
};

Window FindWindow(const StaticMap& map, const C3Vector& pos) {
    const C3Vector offset = pos - map.anchor;
    // Far away, the texels do not fit in an integer.
    const float limit = 1000000.0f;
    const float x = floorf(std::clamp(Dot(offset, map.right) / map.texel, -limit, limit) + 0.5f);
    const float y = floorf(std::clamp(Dot(offset, map.up) / map.texel, -limit, limit) + 0.5f);
    return { static_cast<int32_t>(x), static_cast<int32_t>(y), map.anchor + map.right * (x * map.texel) + map.up * (y * map.texel), std::max(fabsf(x), fabsf(y)) };
}

/**
 * The middle of a map to draw around a point, on the texels of the one before it for the edges of the shadows to stay where
 * they are. The light may have turned a little since: the texels then turn around the middle of the map before.
 *
 * @param map  its axes, its light and its texels, and the middle of the map before it
 */
C3Vector FindAnchor(const StaticMap& map, const C3Vector& point) {
    const C3Vector center = FindWindow(map, point).center;
    return center + map.sunDir * Dot(point - center, map.sunDir);
}

/// Puts the window of a map around a point. @return its distance to the middle of the static map, in texels
float PlaceWindow(ShadowMap& map, const C3Vector& pos) {
    const Window window = FindWindow(map, pos);

    if (map.x != window.x || map.y != window.y) {
        memset(map.clean, 0, sizeof(map.clean));
    }

    map.x = window.x;
    map.y = window.y;
    map.center = window.center;
    return window.distance;
}

/// The frustums and the matrix of a square around a point, seen from the light.
void SetFrustum(CShadowCacheQueryData& data, int32_t band, const C3Vector& pos, float radius, C3Vector& up) {
    data.m_pos[band] = pos;
    data.m_radius[band] = radius;
    data.m_bounds[band][0] = -radius;
    data.m_bounds[band][1] = radius;
    data.m_bounds[band][2] = -radius;
    data.m_bounds[band][3] = radius;
    data.m_texBounds[band][0] = 0.0f;
    data.m_texBounds[band][1] = 1.0f;
    data.m_texBounds[band][2] = 0.0f;
    data.m_texBounds[band][3] = 1.0f;
    CShadowQuery::FrustumCallback(data.m_frustums[band], data.m_matrices[band], up, data, band);
    data.m_frustums[band].Extents(data.m_extents[band]);
}

/// Keeps the last event of each doodad, in the order of the addresses.
void SettleEvents(std::vector<uintptr_t>& events) {
    std::stable_sort(events.begin(), events.end(), [](uintptr_t a, uintptr_t b) { return (a | FREED) < (b | FREED); });
    size_t count = 0;

    for (size_t i = 0; i < events.size(); i++) {
        if (i + 1 == events.size() || (events[i] | FREED) != (events[i + 1] | FREED)) {
            events[count++] = events[i];
        }
    }

    events.resize(count);
}

/// Takes the freed doodads out of the list of a static map, and puts in those placed around it.
void ApplyEvents(StaticMap& map, const std::vector<uintptr_t>& events) {
    if (events.empty()) {
        return;
    }

    std::vector<uintptr_t>& animated = map.animated;
    const auto known = [&](uintptr_t address) {
        const auto event = std::lower_bound(events.begin(), events.end(), address);
        return event != events.end() && (*event | FREED) == (address | FREED);
    };
    animated.erase(std::remove_if(animated.begin(), animated.end(), known), animated.end());

    for (const uintptr_t address : events) {
        if (!(address & FREED) && map.extents.Intersects(reinterpret_cast<CMapDoodadDef*>(address)->bbox)) {
            animated.push_back(address);
        }
    }

    std::sort(animated.begin(), animated.end());
}

/// The textures of the casters gathered: without its texture, a caster is not drawn. Adds to `lacked` the levels they lack.
uint64_t LoadedTextures(const CModelBatchList& textured, uint32_t first, uint32_t& lacked) {
    uint64_t loaded = 0;

    for (uint32_t i = first; i < textured.m_count; i++) {
        CM2Model* model = textured.m_batches[i].m_model;
        const uint16_t texture = model->m_shared->GetDraws().FirstTexture(model->GetDrawnBatches()[textured.m_batches[i].m_batchIndex].batch);

        if (texture < model->m_shared->Model().textures.size() && model->m_textures[texture] && TextureGetGxTex(model->m_textures[texture], 0, nullptr)) {
            loaded++;
            lacked += TextureLackedLevels(model->m_textures[texture]);
        }
    }

    return loaded;
}

/// @return false when the gathering has already seen the doodad
bool Visit(CMapDoodadDef* doodad, const Gathering& gathering) {
    if (gathering.steps) {
        uint32_t& tag = doodad->shadowTags[gathering.index - FarMap()];
        const bool first = tag != gathering.tag;
        tag = gathering.tag;
        return first;
    }

    const bool first = doodad->queryTag != static_cast<int32_t>(gathering.tag);
    doodad->queryTag = static_cast<int32_t>(gathering.tag);
    return first;
}

/**
 * Gathers a doodad around a static map: its shadow with the still casters, or the doodad with those drawn each frame.
 *
 * @return what it adds to the signature
 */
uint64_t GatherDoodad(CMapDoodadDef* doodad, Gathering& gathering) {
    CShadowCacheQueryData& data = gathering.data;

    // A doodad is linked to each place it touches.
    if (!Visit(doodad, gathering)) {
        return 0;
    }

    CM2Model* model = doodad->model;

    if (!model || !(doodad->flags & MAPOBJ_FLAG_PREPARED) || !data.m_extents[0].Intersects(doodad->bbox) || !data.m_bandFrustums[0].Cull(doodad->bbox)) {
        return 0;
    }

    if (gathering.covered[doodad->fadeLevel]) {
        return 0;
    }

    const CM2Model::SHADOW_CASTER caster = model->PrepareShadowCaster();

    // One of the game's objects moves when the server says so.
    if (caster == CM2Model::SHADOW_CASTER_ANIMATED || doodad->staticFlags & MAP_STATIC_FLAGS::MAP_STATIC_FLAG_EXTERNAL) {
        gathering.map.animated.push_back(reinterpret_cast<uintptr_t>(doodad));
        return 0;
    }

    if (caster == CM2Model::SHADOW_CASTER_NOT_LOADED || (doodad->sphere.c - gathering.view).SquaredMag() > CWorldScene::s_fadeDistMinSqr[doodad->fadeLevel]) {
        return 0;
    }

    // The camera may be a step nearer: the shadow goes after the doodad, never before.
    if (CWorldScene::IsLeftOutForSize(*doodad, gathering.sizeView, SIZE_STEP)) {
        return 0;
    }

    ShadowQueryBuffers& buffers = CShadowQuery::s_bandBuffers[0];
    const uint32_t untextured = buffers.m_untextured.m_count;
    const uint32_t textured = buffers.m_textured.m_count;
    model->GatherModelBatchesShadowMap(buffers.m_untextured, buffers.m_textured);
    // What casts nothing, not what casts: another level of detail alone, with fewer batches, does not have the map drawn again.
    const uint64_t left = model->GetDrawnBatches().size() - (buffers.m_untextured.m_count - untextured) - (buffers.m_textured.m_count - textured);
    const uint64_t missing = buffers.m_textured.m_count - textured - LoadedTextures(buffers.m_textured, textured, gathering.map.lacked);
    const uint64_t hash = Mix(Mix(std::bit_cast<uintptr_t>(model), left), missing);
    return Mix(hash, model->m_worldTransform);
}

/// @param group  the whole one, whatever level of detail of it is drawn: another level alone does not have the map drawn again
uint64_t GroupSignature(const CMapObjDef* def, CMapObjGroup* group, uint32_t& lacked) {
    uint64_t hash = Mix(reinterpret_cast<uintptr_t>(group), group->BatchCount());
    hash = Mix(hash, def->mat);

    if (group->runtimeFlags & CMapObjGroup::RUNTIME_FLAGS::ALL_BATCHES_OPAQUE) {
        return hash;
    }

    uint32_t loaded = 0;

    for (int32_t i = 0; i < group->BatchCount(); i++) {
        BuildingMaterial& material = group->parent->root->materials[group->data->batches[i].material];
        loaded += TextureGetGxTex(material.textures[BuildingMaterial::MAPID_DIFFUSE], 0, nullptr) != nullptr;
        lacked += TextureLackedLevels(material.textures[BuildingMaterial::MAPID_DIFFUSE]);
    }

    return Mix(hash, loaded);
}

/**
 * CShadowQuery::QueryMapObjDefs for the still map objects and all that is in them.
 *
 * @return false when it stopped before the end, `limit` casters having been looked at
 */
bool GatherMapObjDefs(Gathering& gathering, uint32_t& casters, uint32_t limit) {
    ShadowQueryBuffers& buffers = CShadowQuery::s_bandBuffers[0];
    CAaBox& extents = gathering.data.m_extents[0];
    CFrustum& frustum = gathering.data.m_bandFrustums[0];

    // Between two steps, those loaded are put at the end of the list, and OnMapObjDefFree moves the next step off one that
    // is freed: each of the others is looked at once, whatever comes and goes.
    for (CMapObjDef* def = gathering.def; def; def = CMap::mapObjDefHash.Next(def)) {
        const uint32_t first = def == gathering.def ? gathering.group : 0;

        // One that has started to move after some of its groups were drawn is gathered to the end, for its shadow to be
        // whole until the next drawing.
        if (def->flags & MAPOBJ_FLAG_DISABLED || (def->flags & MAPOBJ_FLAG_NO_DEPTH_SORT && !first)) {
            continue;
        }

        const uint32_t groupCount = def->defGroups.m_count == 0xFFFFFFFF ? def->defGroups.m_dynamic.m_count : def->defGroups.m_count;

        if (!extents.Intersects(def->bbox) || !frustum.Cull(def->bbox)) {
            continue;
        }

        for (uint32_t i = first; i < groupCount; i++) {
            if (casters >= limit) {
                gathering.def = def;
                gathering.group = i;
                return false;
            }

            CMapObjDefGroup* defGroup = def->defGroups[i];
            CMapObjGroup* group = def->mapObj->GetGroup(i, 0);
            casters++;

            if (!group || !(group->flags & BuildingGroup::F_EXTERIOR_CLASSIFICATION_MASK) || !extents.Intersects(defGroup->aaBox) || !frustum.Cull(defGroup->aaBox)) {
                continue;
            }

            std::vector<CMapObjDef*>& defs = gathering.map.mapObjDefs;

            if (defs.empty() || defs.back() != def) {
                defs.push_back(def);
            }

            if (buffers.m_groupCount < 0x800) {
                buffers.m_groupMatrices[buffers.m_groupCount] = &def->mat;
                buffers.m_groups[buffers.m_groupCount++] = def->mapObj->GetGroupLevel(group, defGroup->detailLevel);
                gathering.map.groups += GroupSignature(def, group, gathering.map.lacked);
            }

            for (CMapBaseObjLink* link = defGroup->doodadDefLinkList.Head(); link; link = defGroup->doodadDefLinkList.Next(link)) {
                gathering.map.signature += GatherDoodad(static_cast<CMapDoodadDef*>(link->owner), gathering);
                casters++;
            }
        }
    }

    // The next steps have only the terrain left.
    gathering.def = nullptr;
    return true;
}

/// Has the next step of a gathering start after a map object that leaves the list, when it was to start with it.
void SkipMapObjDef(Gathering& gathering, CMapObjDef* def) {
    if (gathering.active && gathering.def == def) {
        gathering.def = CMap::mapObjDefHash.Next(def);
        gathering.group = 0;
    }
}

/// CShadowQuery::QueryTerrain for a static map. The same return value as GatherMapObjDefs.
bool GatherTerrain(Gathering& gathering, uint32_t& casters, uint32_t limit) {
    CShadowCacheQueryData& data = gathering.data;

    for (; gathering.row <= gathering.chunks.maxY; gathering.row++, gathering.col = gathering.chunks.minX) {
        for (; gathering.col <= gathering.chunks.maxX; gathering.col++) {
            if (casters >= limit) {
                return false;
            }

            CMapArea* area = CMap::GetAreaForChunk(gathering.col, gathering.row);

            if (!area || area->asyncObject) {
                continue;
            }

            CMapChunk* chunk = area->GetChunk(gathering.col, gathering.row);

            if (!chunk || !data.m_extents[0].Intersects(chunk->bbox) || !data.m_bandFrustums[0].Cull(chunk->bbox) || CWorldOcclusion::QueryVolumes(&chunk->sphere)) {
                continue;
            }

            for (CMapBaseObjLink* link = chunk->doodadDefLinkList.Head(); link; link = chunk->doodadDefLinkList.Next(link)) {
                gathering.map.signature += GatherDoodad(static_cast<CMapDoodadDef*>(link->owner), gathering);
                casters++;
            }
        }
    }

    return true;
}

/// Has a gathering leave out the doodads of a map object that moves: they go with it, wherever else they are linked.
void VisitDoodads(CMapObjDef* def, const Gathering& gathering) {
    const uint32_t groupCount = def->defGroups.m_count == 0xFFFFFFFF ? def->defGroups.m_dynamic.m_count : def->defGroups.m_count;

    for (uint32_t i = 0; i < groupCount; i++) {
        CMapObjDefGroup* defGroup = def->defGroups[i];

        for (CMapBaseObjLink* link = defGroup->doodadDefLinkList.Head(); link; link = defGroup->doodadDefLinkList.Next(link)) {
            Visit(static_cast<CMapDoodadDef*>(link->owner), gathering);
        }
    }
}

/// Starts a gathering around the static map `gathering.map` tells, drawn into `texture` unless it is null.
void StartGathering(Gathering& gathering, uint32_t index, HTEXTURE texture, const C3Vector& farthest) {
    StaticMap& map = gathering.map;
    gathering.active = true;
    gathering.draw = texture != nullptr;
    gathering.clear = true;
    gathering.index = index;
    gathering.texture = texture;
    gathering.farthest = farthest;
    gathering.view = CWorldScene::s_activeWorldView;

    if ((gathering.view - s_sizeView).SquaredMag() > SIZE_STEP * SIZE_STEP) {
        s_sizeView = gathering.view;
    }

    gathering.sizeView = s_sizeView;

    if (gathering.steps) {
        if (!++s_shadowTag) {
            s_shadowTag = 1;
        }

        gathering.tag = s_shadowTag;
    } else {
        gathering.tag = ++CMap::s_queryTag;
    }

    gathering.def = CMap::mapObjDefHash.m_fulllist.Head();
    gathering.group = 0;
    gathering.casters = 0;
    gathering.movingDefs.clear();
    gathering.events.clear();
    map.signature = 0;
    map.groups = 0;
    map.lacked = 0;
    map.animated.clear();
    map.mapObjDefs.clear();
    map.departed.clear();

    for (CMapObjDef* def = CMap::mapObjDefHash.m_fulllist.Head(); def; def = CMap::mapObjDefHash.Next(def)) {
        if (def->flags & MAPOBJ_FLAG_DISABLED || !(def->flags & MAPOBJ_FLAG_NO_DEPTH_SORT)) {
            continue;
        }

        gathering.movingDefs.push_back(def);
        VisitDoodads(def, gathering);
    }

    // Small doodads are only drawn near the camera, where the map before this one is read. By steps, for the signature
    // not to change with the camera.
    const bool fitted = CShadowCache::IsFitted();
    const float zoom = ceilf((gathering.view - s_lastPos).Mag() / ZOOM_STEP) * ZOOM_STEP;
    const float margin = gathering.seen ? 0.0f : CShadowCache::s_staticMargin * map.texel;

    for (uint32_t level = 0; level < std::size(gathering.covered); level++) {
        if (fitted) {
            // A fitted map is read from a distance along the view on, and a static one serves until the viewer has gone
            // its margin. What the fade of the doodads lets in when the camera alone moves comes with the next check of the map.
            const float reach = (CWorldScene::s_fadeDistMin[level] + CWorldView::s_fadeSize[level]) * (1.0f + SHADOW_REACH) + margin;
            gathering.covered[level] = index && level < 4 && reach < s_squares.nearest[index];
            continue;
        }

        // The largest of the level, and the step the middle of the map before is rounded to on each axis.
        const float reach = CWorldScene::s_fadeDistMin[level] + zoom + CWorldView::s_fadeSize[level] + 2.0f * s_steps[index ? index - 1 : 0];
        gathering.covered[level] = index && level < 4 && reach < Band(index - 1).m_radius;
    }

    // With the first flag alone, the frustum is not cut to what the camera sees: the static map outlives the view.
    CShadowCache::s_sunDir = map.sunDir;
    gathering.data.m_queryFlags[0] = CShadowCacheQueryData::QUERY_STATIC | (gathering.seen ? CShadowCacheQueryData::QUERY_BILLBOARDED : 0);
    SetFrustum(gathering.data, 0, map.anchor, map.radius + margin, map.hint);
    gathering.data.m_lastBand = 0;
    map.extents = gathering.data.m_extents[0];
    CShadowQuery::GetChunkRect(map.extents, gathering.chunks);
    gathering.row = gathering.chunks.minY;
    gathering.col = gathering.chunks.minX;
}

/// @return true when it is over: the static map is drawn, `gathering.map` tells with what
bool StepGathering(Gathering& gathering, uint32_t limit) {
    PROFILE_ZONE_N("Static shadow casters");
    CShadowBand& last = CShadowCache::s_extShadowBands[2];
    CShadowCache::s_sunDir = gathering.map.sunDir;
    CWorldOcclusion::ClearVolumes();

    if (gathering.index) {
        CShadowCacheQueryData view;
        view.m_queryFlags[0] = CShadowCacheQueryData::QUERY_STATIC;
        SetFrustum(view, 0, gathering.farthest, last.m_radius, last.m_dir);
        const C3Vector* corners = view.m_frustums[0].corners;
        const C3Vector eye = (corners[0] + corners[1] + corners[2] + corners[3]) * 0.25f;
        CWorldScene::CreateOcclusionVolumes(&eye, corners, 1);
    }

    CShadowQuery::AllocBuffers();
    uint32_t casters = 0;
    const bool over = GatherMapObjDefs(gathering, casters, limit) && GatherTerrain(gathering, casters, limit);
    const ShadowQueryBuffers& buffers = CShadowQuery::s_bandBuffers[0];

    if (gathering.draw && (gathering.clear || buffers.m_groupCount || buffers.m_untextured.m_count || buffers.m_textured.m_count)) {
        PROFILE_ZONE_N("Static shadow map");
        CGxTex* color = TextureGetGxTex(CShadowCache::s_extDynShadow.m_textures[0], 1, nullptr);
        CGxTex* depth = TextureGetGxTex(gathering.texture, 1, nullptr);
        CShadowQuery::s_slopeBias = s_squares.slopes[gathering.index];
        CShadowQuery::RenderCasters(gathering.data, 0, color, depth, gathering.map.hint, gathering.clear);
        gathering.clear = false;
    }

    gathering.casters += casters;

    if (!over) {
        return false;
    }

    s_maps[gathering.index].casters = gathering.casters;
    std::sort(gathering.map.animated.begin(), gathering.map.animated.end());
    SettleEvents(gathering.events);
    ApplyEvents(gathering.map, gathering.events);
    s_movingDefs.swap(gathering.movingDefs);
    gathering.active = false;
    return true;
}

/**
 * Places a static map to draw around a point.
 *
 * @param heading  the way the viewer goes, a unit vector, or null when it stays: the map is then put ahead of it
 */
void PlaceStatic(uint32_t index, StaticMap& next, const C3Vector& pos, const C3Vector& heading, const C3Vector& sunDir) {
    ShadowMap& map = s_maps[index];
    const CShadowBand& band = Band(index);
    const float texel = 2.0f * band.m_radius / static_cast<float>(CShadowCache::s_shadowSize);
    const C3Vector middle = pos + heading * (AHEAD * CShadowCache::s_staticMargin * texel);
    const bool fitted = CShadowCache::IsFitted();
    const C3Vector turn = sunDir - map.sunDir;
    const bool isSameGrid = map.valid && (map.sunDir == sunDir || (fitted && Dot(turn, turn) <= SUN_JUMP * SUN_JUMP));

    next.sunDir = sunDir;
    next.radius = band.m_radius;
    next.hint = fitted ? s_squares.down : band.m_dir;

    if (isSameGrid && !fitted) {
        next.anchor = FindAnchor(map, middle);
        next.texel = texel;
        SetAxes(next, next.hint);
        return;
    }

    next.texel = texel;
    SetAxes(next, next.hint);
    next.anchor = map.anchor;
    next.anchor = isSameGrid ? FindAnchor(next, middle) : middle;
}

/// Puts a static map just drawn in the place of the one before.
void TakeStatic(Gathering& gathering, const C3Vector& pos) {
    ShadowMap& map = s_maps[gathering.index];
    std::swap(static_cast<StaticMap&>(map), gathering.map);
    map.stale = !map.departed.empty();
    Band(gathering.index).m_dir = map.hint;

    if (IsKept(gathering.index)) {
        PlaceWindow(map, pos);
    } else {
        // It was drawn itself, around its middle.
        map.x = map.y = 0;
        map.center = map.anchor;
    }

    map.valid = true;
    memset(map.clean, 0, sizeof(map.clean));
    map.checked = World::s_m2Scene->m_time;
    map.changed = map.checked;
}

/// Draws a static map in one go. A map without one is drawn itself, where it is, with what casts on what the camera sees.
void Redraw(uint32_t index, const C3Vector& pos, const C3Vector& heading, const C3Vector& sunDir, const C3Vector& farthest) {
    const bool kept = IsKept(index);
    PlaceStatic(index, s_now.map, pos, kept ? heading : C3Vector(0.0f, 0.0f, 0.0f), sunDir);
    s_maps[index].urgent = false;
    s_now.seen = !kept;
    StartGathering(s_now, index, kept ? CShadowCache::s_staticShadows[index] : MapTexture(index), farthest);
    StepGathering(s_now, UINT32_MAX);
    s_now.seen = false;
    TakeStatic(s_now, pos);

    if (IsFar(index)) {
        s_far[index - FarMap()].active = false;
    }
}

/// Starts to draw a far map into its spare.
void StartDraw(uint32_t index, const C3Vector& pos, const C3Vector& heading, const C3Vector& sunDir, const C3Vector& farthest) {
    Gathering& gathering = s_far[index - FarMap()];
    PlaceStatic(index, gathering.map, pos, heading, sunDir);
    s_maps[index].stale = false;
    s_maps[index].urgent = false;
    StartGathering(gathering, index, CShadowCache::s_staticShadows[CShadowCache::NUM_MAPS + index - FarMap()], farthest);
}

/// Starts to look at the casters of a map as it was drawn.
void StartCheck(Gathering& gathering, uint32_t index, const C3Vector& farthest) {
    ShadowMap& map = s_maps[index];
    StaticMap& next = gathering.map;
    next.anchor = map.anchor;
    next.sunDir = map.sunDir;
    next.hint = map.hint;
    next.right = map.right;
    next.up = map.up;
    next.radius = map.radius;
    next.texel = map.texel;
    map.checked = World::s_m2Scene->m_time;
    gathering.urgent = map.urgent;
    gathering.seen = false;
    map.urgent = false;
    StartGathering(gathering, index, nullptr, farthest);
}

/// @return whether the casters are no longer those the map was drawn with
bool EndCheck(Gathering& gathering) {
    ShadowMap& map = s_maps[gathering.index];
    std::vector<uintptr_t>& animated = gathering.map.animated;
    // Drawn with fewer levels than there are now, though not again for each of those that come back one after the other.
    const bool sharper = gathering.map.lacked < map.lacked && World::s_m2Scene->m_time - map.changed >= SHARPER_MS;
    const bool changed = map.signature != gathering.map.signature || map.groups != gathering.map.groups || sharper;

    if (changed) {
        // One that has become still keeps its shadow until the static map has it.
        const size_t count = animated.size();
        animated.insert(animated.end(), map.animated.begin(), map.animated.end());
        std::inplace_merge(animated.begin(), animated.begin() + static_cast<ptrdiff_t>(count), animated.end());
        animated.erase(std::unique(animated.begin(), animated.end()), animated.end());
    }

    map.animated.swap(animated);
    // The camera does not add or remove a map object: nothing to wait for.
    gathering.urgent |= map.groups != gathering.map.groups;
    // A model may reach out of its box, where nothing restores the map.
    memset(map.clean, 0, sizeof(map.clean));
    return changed;
}

/// The tiles from one side of the shadow map to the other, a bit each. The sides go from -1 to 1.
uint16_t TileRange(float first, float last) {
    // The filter reads a few texels around.
    const float around = 0.01f;
    const int32_t limit = static_cast<int32_t>(TILES) - 1;
    const int32_t from = std::clamp(static_cast<int32_t>((first - around + 1.0f) * 0.5f * TILES), 0, limit);
    const int32_t to = std::clamp(static_cast<int32_t>((last + around + 1.0f) * 0.5f * TILES), 0, limit);
    return static_cast<uint16_t>((2u << to) - (1u << from));
}

/**
 * Copies the window of the static map to the shadow map, where it is not there already.
 *
 * @param seen  the part of the shadow map the camera sees something in: nothing is drawn out of it either
 */
void RestoreWindow(uint32_t index, const CRect& seen) {
    ShadowMap& map = s_maps[index];
    const uint32_t size = CShadowCache::s_shadowSize;
    const uint32_t tile = size / TILES;
    const int32_t left = static_cast<int32_t>(CShadowCache::s_staticMargin) + map.x;
    const int32_t top = static_cast<int32_t>(CShadowCache::s_staticMargin) - map.y;
    CGxDevice::DepthCopy copies[TILES * TILES / 2];
    uint32_t count = 0;

    const uint16_t rows = TileRange(seen.minY, seen.maxY);
    const uint16_t cols = TileRange(seen.minX, seen.maxX);
    uint16_t missing[TILES];

    for (uint32_t row = 0; row < TILES; row++) {
        missing[row] = rows >> row & 1 ? static_cast<uint16_t>(cols & ~map.clean[row]) : 0;
        map.clean[row] |= missing[row];
    }

    for (uint32_t row = 0; row < TILES;) {
        const uint16_t tiles = missing[row];
        const uint32_t first = row++;

        while (row < TILES && missing[row] == tiles) {
            row++;
        }

        for (uint32_t col = 0; col < TILES;) {
            if (!(tiles >> col & 1)) {
                col++;
                continue;
            }

            const uint32_t start = col;

            while (col < TILES && tiles >> col & 1) {
                col++;
            }

            const int32_t x = static_cast<int32_t>(start * tile);
            const int32_t y = static_cast<int32_t>(first * tile);
            copies[count++] = { left + x, top + y, x, y, (col - start) * tile, (row - first) * tile };
        }
    }

    if (!count) {
        return;
    }

    CShadowBand& band = Band(index);
    CGxTex* depth = TextureGetGxTex(band.m_textures[index ? 0 : 1], 1, nullptr);
    // The last map drawn is still the target.
    GxRenderTargetSet(GxBuffers_Depth, nullptr, 0);
    g_theGxDevicePtr->DeviceCopyDepth(TextureGetGxTex(CShadowCache::s_staticShadows[index], 1, nullptr), depth, copies, count);
}

/// Draws what moves over the windows of some maps, the first of which is `first`.
void DrawMoving(CShadowCacheQueryData& data, uint32_t first) {
    CShadowQuery::AllocBuffers();

    if (!++CShadowQuery::s_stamp) {
        CShadowQuery::s_stamp = 1;
    }

    // The tiles of the last frame are restored before those of this one are known. A map without a static one was just
    // drawn whole.
    for (int32_t band = 0; band <= data.m_lastBand; band++) {
        if (IsKept(first + band)) {
            RestoreWindow(first + band, data.m_cullRects[band]);
        }
    }

    {
        PROFILE_ZONE_N("Moving shadow casters");
        s_gathering = &s_maps[first];
        CShadowQuery::GatherShadowCasters(data, 0, data.m_lastBand);

        for (CMapObjDef* def : s_movingDefs) {
            bool departed = false;

            for (int32_t band = 0; band <= data.m_lastBand; band++) {
                departed |= Contains(s_maps[first + band].departed, def);
            }

            if (!departed) {
                CShadowQuery::QueryMapObjDef(def, data, 0, data.m_lastBand);
                continue;
            }

            for (int32_t band = 0; band <= data.m_lastBand; band++) {
                if (!Contains(s_maps[first + band].departed, def)) {
                    CShadowQuery::QueryMapObjDef(def, data, band, band);
                }
            }
        }

        for (int32_t band = 0; band <= data.m_lastBand; band++) {
            ShadowQueryBuffers& buffers = CShadowQuery::s_bandBuffers[band];

            for (const uintptr_t address : s_maps[first + band].animated) {
                CMapDoodadDef* doodad = reinterpret_cast<CMapDoodadDef*>(address);

                if (!doodad->model || !(doodad->flags & MAPOBJ_FLAG_PREPARED) || CWorldScene::IsLeftOut(*doodad)) {
                    continue;
                }

                if (data.m_extents[band].Intersects(doodad->bbox) && data.m_bandFrustums[band].Cull(doodad->bbox) && (!data.m_useCullFrustum[band] || data.m_cullFrustums[band].CullInv(doodad->bbox) != WorldCull_notOutside)) {
                    doodad->model->GatherModelBatchesShadowMap(buffers.m_untextured, buffers.m_textured);
                    CShadowMaps::OnMovingCaster(band, doodad->bbox);
                }
            }
        }

        s_gathering = nullptr;
    }

    CGxTex* color = TextureGetGxTex(CShadowCache::s_extDynShadow.m_textures[0], 1, nullptr);

    for (int32_t band = 0; band <= data.m_lastBand; band++) {
        const ShadowQueryBuffers& buffers = CShadowQuery::s_bandBuffers[band];

        if (buffers.m_groupCount || buffers.m_untextured.m_count || buffers.m_textured.m_count) {
            CShadowCache::s_sunDir = s_maps[first + band].sunDir;
            CShadowBand& target = Band(first + band);
            CShadowQuery::s_slopeBias = s_squares.slopes[first + band];
            CShadowQuery::RenderCasters(data, band, color, TextureGetGxTex(MapTexture(first + band), 1, nullptr), target.m_dir, false);
        }
    }
}

/// The map of the units inside buildings, read with the matrix of the detail map, or with its own beside fitted maps: those go
/// with the camera, and stay where they are while nothing of the outside is seen.
void DrawInterior(const C3Vector& pos) {
    const bool fitted = CShadowCache::IsFitted();
    CShadowBand& band = fitted ? CShadowCache::s_intSquare : CShadowCache::s_extDynShadow;
    CGxTex* color = TextureGetGxTex(CShadowCache::s_extDynShadow.m_textures[0], 1, nullptr);
    C3Vector middle = pos;

    if (fitted) {
        s_interior.sunDir = CShadowCache::s_sunDir;
        s_interior.radius = INTERIOR_RADIUS;
        s_interior.texel = 2.0f * INTERIOR_RADIUS / static_cast<float>(CShadowCache::s_shadowSize);
        SetAxes(s_interior, s_interior.hint);
        s_interior.anchor = (pos - s_interior.anchor).SquaredMag() > JUMP * JUMP ? pos : FindAnchor(s_interior, pos);
        middle = s_interior.anchor;
        band.m_lastPos = middle;
        band.m_sunDir = s_interior.sunDir;
        band.m_radius = INTERIOR_RADIUS;
        band.m_dir = s_interior.hint;
        CShadowQuery::s_slopeBias = 0.0f;
    }

    CShadowCacheQueryData data;
    SetFrustum(data, 0, middle, band.m_radius, band.m_dir);
    CShadowCache::s_extDynShadowCullRect = data.m_cullRects[0];
    data.m_queryFlags[0] = CShadowCacheQueryData::QUERY_UNITS | CShadowCacheQueryData::QUERY_INTERIOR;
    data.m_lastBand = 0;
    CShadowQuery::AllocBuffers();
    CShadowQuery::GatherShadowCasters(data, 0, 0);
    const ShadowQueryBuffers& buffers = CShadowQuery::s_bandBuffers[0];
    const bool empty = !buffers.m_untextured.m_count && !buffers.m_textured.m_count;

    if (!empty || !s_interiorClear) {
        CShadowQuery::RenderCallback(data, 0, color, TextureGetGxTex(CShadowCache::s_intDynShadow, 1, nullptr), band.m_dir);
        s_interiorClear = empty;
    }
}

/// What the static maps are brought up to date for.
struct FrameState {
    C3Vector positions[CShadowCache::NUM_MAPS];
    C3Vector sunDir;
    /// The way the middle of each map goes, a unit vector, or null, and how far it went since the last frame.
    C3Vector headings[CShadowCache::NUM_MAPS];
    float moves[CShadowCache::NUM_MAPS];
    /// The camera has not moved since the last frame.
    bool still;
    uint32_t time;
    /// Since the last frame, in milliseconds.
    uint32_t elapsed;
    /// The static map has to be drawn again.
    bool late[CShadowCache::NUM_MAPS];
    /// How far the viewer can go before the window leaves the static map.
    float left[CShadowCache::NUM_MAPS];
};

/**
 * Makes a step for one of the far maps, into its spare texture: the map before stays in use until it is complete.
 *
 * @param worked  something was done for a near map on this frame
 */
void UpdateFar(const FrameState& frame, bool worked) {
    const uint32_t farMap = FarMap();
    const uint32_t count = MapCount();

    // Maps without a static one were drawn whole already.
    if (farMap >= count || !IsKept(farMap)) {
        s_owed = 0;
        return;
    }

    const C3Vector& farthest = frame.positions[count - 1];
    bool active = false;

    for (uint32_t i = farMap; i < count; i++) {
        Gathering& walk = s_far[i - farMap];

        // It is no use to go on looking at the casters of a map that has to be drawn whatever they are.
        if (frame.late[i] && !(walk.active && walk.draw)) {
            StartDraw(i, frame.positions[i], frame.headings[i], frame.sunDir, farthest);
        }

        active |= walk.active;
    }

    for (uint32_t i = farMap; i < count && !active; i++) {
        if (s_maps[i].urgent || frame.time - s_maps[i].checked >= FAR_CHECK_MS) {
            StartCheck(s_far[i - farMap], i, farthest);
            active = true;
        }
    }

    if (!active) {
        s_owed = 0;
        return;
    }

    const uint32_t share = STEP_CASTERS * std::max(frame.elapsed, STEP_MS) / STEP_MS;

    // First the drawing of the map the window leaves first. A gathering that waits goes on from where it was.
    Gathering* next = nullptr;
    uint32_t casters = 0;
    float needed = 0.0f;
    const uint32_t farCount = count - farMap;
    const uint32_t first = farCount > 1 && frame.left[farMap] > frame.left[farMap + 1] ? 1 : 0;

    for (uint32_t turn = 0; turn < farCount; turn++) {
        const uint32_t i = turn ? 1 - first : first;
        Gathering& walk = s_far[i];

        if (!walk.active) {
            continue;
        }

        if (!next || (walk.draw && !next->draw)) {
            next = &walk;
        }

        const uint32_t map = farMap + i;

        if (frame.late[map] && frame.moves[map] > 0.0f) {
            // For it and those before it to be complete in time.
            casters += s_maps[map].casters - std::min(s_maps[map].casters, walk.casters);
            needed = std::max(needed, static_cast<float>(casters) * frame.moves[map] / std::max(frame.left[map], frame.moves[map]));
        }

        if (!s_maps[map].departed.empty()) {
            needed = static_cast<float>(MAX_STEPS * share);
        }
    }

    s_owed = std::min(s_owed + share, 2 * share);

    // The next frame makes the step of this one with its own, whatever the near maps need then. At a low frame rate, a
    // near map has its turn on every frame.
    if (worked && frame.elapsed <= STEP_MS && s_owed <= share && needed <= static_cast<float>(share)) {
        return;
    }

    const uint32_t limit = std::max(s_owed, static_cast<uint32_t>(std::min(needed, static_cast<float>(MAX_STEPS * share))));
    s_owed = 0;

    if (!StepGathering(*next, limit)) {
        return;
    }

    const uint32_t index = next->index;
    ShadowMap& map = s_maps[index];
    const C3Vector& pos = frame.positions[index];

    if (next->draw) {
        // The viewer may have gone elsewhere meanwhile, and the map before was just found to do.
        if (FindWindow(next->map, pos).distance <= static_cast<float>(CShadowCache::s_staticMargin)) {
            std::swap(CShadowCache::s_staticShadows[CShadowCache::NUM_MAPS + index - farMap], CShadowCache::s_staticShadows[index]);
            TakeStatic(*next, pos);
        } else {
            map.stale = true;
        }
    } else if (EndCheck(*next) && (frame.still || next->urgent || frame.time - map.changed >= FAR_MS)) {
        StartDraw(index, pos, frame.headings[index], frame.sunDir, farthest);
    }
}

/**
 * Brings the static maps up to date. Those of the near maps are drawn in one go, one a frame, those of the far maps in
 * steps. A map without a static one is drawn whole.
 *
 * @param frame  its last members, from `time` on, are set here
 */
void UpdateStatic(FrameState& frame) {
    const float margin = static_cast<float>(CShadowCache::s_staticMargin);
    const uint32_t count = MapCount();
    const uint32_t farMap = FarMap();
    const C3Vector& farthest = frame.positions[count - 1];
    const uint32_t time = World::s_m2Scene->m_time;
    frame.time = time;
    frame.elapsed = std::min(time - s_lastTime, MAX_ELAPSED_MS);
    s_lastTime = time;
    bool drawn = false;

    for (uint32_t i = 0; i < count; i++) {
        ShadowMap& map = s_maps[i];

        if (!IsKept(i)) {
            Redraw(i, frame.positions[i], frame.headings[i], frame.sunDir, farthest);
            frame.late[i] = false;
            frame.left[i] = 0.0f;
            continue;
        }

        // A static map of another size of texel is of no use.
        const bool usable = map.valid && map.radius == Band(i).m_radius;
        const float distance = usable ? PlaceWindow(map, frame.positions[i]) : 0.0f;
        const C3Vector turn = frame.sunDir - map.sunDir;
        const float turned = Dot(turn, turn);
        frame.late[i] = map.stale || distance > margin * TURN_BACK || turned > SUN_STEP * SUN_STEP;
        // Its middle moves by a whole step at once.
        frame.left[i] = (margin - distance) * map.texel - StepOf(i);

        if (!usable || distance > margin || turned > SUN_JUMP * SUN_JUMP) {
            Redraw(i, frame.positions[i], frame.headings[i], frame.sunDir, farthest);
            drawn = true;
        }
    }

    if (drawn) {
        return;
    }

    // The near maps have few casters.
    uint32_t next = CShadowCache::NUM_MAPS;
    bool worked = false;

    for (uint32_t i = 0; i < farMap && !worked; i++) {
        if (!IsKept(i)) {
            continue;
        }

        if (frame.late[i]) {
            Redraw(i, frame.positions[i], frame.headings[i], frame.sunDir, farthest);
            worked = true;
        } else if ((s_maps[i].urgent || time - s_maps[i].checked >= NEAR_CHECK_MS) && (next == CShadowCache::NUM_MAPS || time - s_maps[i].checked > time - s_maps[next].checked)) {
            next = i;
        }
    }

    if (!worked && next < farMap) {
        StartCheck(s_now, next, farthest);
        StepGathering(s_now, UINT32_MAX);

        if (EndCheck(s_now)) {
            Redraw(next, frame.positions[next], frame.headings[next], frame.sunDir, farthest);
        }

        worked = true;
    }

    UpdateFar(frame, worked);
}

/// The first split for a distance from the camera to the player: see PLAYER_ROOM.
float FirstSplit(float zoom) {
    const float wanted = zoom + PLAYER_ROOM;
    float split = std::clamp(s_squares.firstSplit, LEAST_FIRST_SPLIT, MOST_FIRST_SPLIT);

    while (split < MOST_FIRST_SPLIT && wanted > split) {
        split += FIRST_SPLIT_STEP;
    }

    while (split > LEAST_FIRST_SPLIT && wanted < split - FIRST_SPLIT_STEP - FIRST_SPLIT_SLACK) {
        split -= FIRST_SPLIT_STEP;
    }

    return split;
}

/**
 * Asks the plan of the maps of the sun for the squares of this frame, and gives them to the maps: where each is, how
 * wide, along which axes, up to where it is read, and the offsets of its readers.
 *
 * A near map takes the square of the plan. A far map takes a square of its own around the viewer, wide enough to hold its part
 * of the view from wherever the camera is around it and whichever way it looks: neither a turn, nor a wall that pushes the
 * camera draws its many casters again, nor a zoom but for the first time it goes past CAMERA_ROOM and each step after it.
 *
 * @param viewer  the player, or the camera without one
 * @param jump    the viewer or the camera did not go where it is, it was put there: no map is ahead of another
 * @return false without a plan: no sun, or a view that is none. The maps stay where they were
 */
bool PlanSquares(const C3Vector& viewer, FrameState& frame, bool jump) {
    namespace Modern = ModernPrograms;
    const uint32_t count = MapCount();
    const uint32_t farMap = FarMap();
    const float size = static_cast<float>(CShadowCache::s_shadowSize);
    const C3Vector eye = CWorldScene::s_activeWorldView;
    const C3Vector along = CShadowCache::s_sunDir;
    C44Matrix view;
    GxXformView(view);

    Modern::SceneFrame scene;
    scene.frame.origin = { eye.x, eye.y, eye.z };
    std::copy_n(&view.a0, scene.frame.groundToView.m.size(), scene.frame.groundToView.m.begin());
    scene.frame.light.sunDirection = { along.x, along.y, along.z };
    Modern::Matrix toClip;
    std::copy_n(&g_theGxDevicePtr->m_projNative.a0, toClip.m.size(), toClip.m.begin());
    const Modern::PassView seen = Modern::ViewOf(toClip);

    Modern::PassSettings settings;
    settings.shadowMaps = count;
    settings.shadowTextureSize = CShadowCache::s_shadowSize;
    settings.shadowSoft = CShadowCache::s_fit.soft;
    settings.shadowBlendCascades = CShadowCache::s_fit.blend;

    // The grid is that of the static maps, and of the map before for one that has none.
    Modern::SunMapValues values;
    values.snap = false;
    values.softEdge = CShadowCache::s_fit.softEdge;
    const float zoom = (viewer - eye).Mag();
    const float firstSplit = FirstSplit(zoom);
    const float reach = std::max(CShadowCache::s_fit.reach, firstSplit);
    // Up to where each map is read. The far ones have many casters, and one whose square changes is drawn whole at once: where
    // they end does not follow the camera.
    float ends[CShadowCache::NUM_MAPS] = { count == 1 ? std::max(ONLY_SPLIT, firstSplit * SECOND_SPLIT_RATIO) : firstSplit };

    if (count == CShadowCache::NUM_MAPS) {
        const bool even = CShadowCache::s_shadowSize >= EVEN_SPLITS_SIZE;
        ends[2] = even ? cbrtf(LEAST_FIRST_SPLIT * reach * reach) : THIRD_SPLIT;
        ends[1] = even ? sqrtf(firstSplit * ends[2]) : std::max(SECOND_SPLIT, firstSplit * SECOND_SPLIT_RATIO);
        ends[3] = reach;
        std::copy(std::begin(ends), std::end(ends), values.splits.begin());
    } else {
        if (count > 1) {
            ends[1] = sqrtf(LEAST_FIRST_SPLIT * reach);
            ends[count - 1] = reach;
        }

        // Whatever the number of maps, the plan takes four distances that grow. With two or three maps it reads the first and
        // the last of them, with one the second.
        const float ratio = cbrtf(reach / firstSplit);
        values.splits = { firstSplit, count == 1 ? ends[0] : firstSplit * ratio, firstSplit * ratio * ratio, reach };
    }

    Modern::SunMaps plan;

    if (!Modern::PlanSunMaps(scene, seen, settings, values, {}, plan) || plan.count != count) {
        return false;
    }

    const C3Vector down(plan.down.x, plan.down.y, plan.down.z);

    // Other axes: no map kept lies along them.
    if (Dot(down, s_squares.down) < 1.0f - SUN_STEP) {
        for (ShadowMap& map : s_maps) {
            map.valid = false;
        }
    }

    // It does not shrink while the last map serves: a wall between the viewer and the camera comes and goes.
    const bool isNearViewer = zoom <= MOST_CAMERA_ROOM;
    const C3Vector middle = isNearViewer ? viewer : eye;
    s_squares.room = std::max({ s_maps[count - 1].valid ? s_squares.room : 0.0f, CAMERA_ROOM, isNearViewer ? ceilf(zoom / CAMERA_ROOM_STEP) * CAMERA_ROOM_STEP : 0.0f });
    s_squares.firstSplit = firstSplit;
    s_squares.down = down;
    const float corner = seen.tangentAcross * seen.tangentAcross + seen.tangentUp * seen.tangentUp;

    for (uint32_t i = 0; i < count; i++) {
        const Modern::SunMap& map = plan.maps[i];
        const C3Vector start = eye + C3Vector(map.start.x, map.start.y, map.start.z);
        // On the line of the light through the middle of the square, at the depth of the camera.
        C3Vector center = start + along * Dot(eye - start, along);
        float radius = map.halfSide;
        float farthest = map.farthest;
        float step = 0.0f;

        if (i >= farMap && IsKept(i)) {
            // All that the view holds up to the end of the map, wherever the camera is: its corners are the farthest. And the step.
            farthest = ends[i];
            step = FAR_STEPS[farthest < NEAR_SPLIT ? 0 : 1];
            const float share = (i + 1 == count ? LAST_WHOLE_SHARE : 1.0f) - 2.0f * READ_TEXELS / size;
            // The plan asks for more where its texels would be too small for the width of a soft edge.
            radius = std::max((farthest * sqrtf(1.0f + corner) + s_squares.room + step * sqrtf(3.0f)) / share, map.halfSide);
            center = C3Vector(floorf(middle.x / step) * step, floorf(middle.y / step) * step, floorf(middle.z / step) * step);
        }

        const float before = s_squares.radii[i];
        s_squares.radii[i] = before >= radius && before * (1.0f - SAME_HALF_SIDE) <= radius ? before : radius * (1.0f + SAME_HALF_SIDE * 0.5f);
        s_squares.steps[i] = step;
        s_squares.slopes[i] = map.slopeBias;
        s_squares.nearest[i] = i ? CShadowCache::s_splits[i - 1] * MIX_FROM : 0.0f;
        frame.positions[i] = center;
        const C3Vector moved = center - s_squares.centers[i];
        frame.moves[i] = moved.Mag();
        frame.headings[i] = frame.moves[i] > 0.0f && !jump ? moved * (1.0f / frame.moves[i]) : C3Vector(0.0f, 0.0f, 0.0f);
        s_squares.centers[i] = center;

        CShadowBand& band = Band(i);
        band.m_radius = s_squares.radii[i];
        CShadowCache::s_splits[i] = farthest;
        CShadowCache::s_depthOffsets[i] = DEPTH_OFFSET + DEPTH_OFFSET_TEXELS * 2.0f * band.m_radius / size;
    }

    return true;
}

/**
 * Has the maps a box is in look at their casters on the next frame. One that is being drawn does it once it is complete:
 * the box may be where the gathering has already been.
 */
void SetUrgent(const CAaBox& box) {
    for (ShadowMap& map : s_maps) {
        map.urgent |= map.extents.Intersects(box);
    }

    for (const Gathering& walk : s_far) {
        if (walk.active && walk.map.extents.Intersects(box)) {
            s_maps[walk.index].urgent = true;
        }
    }
}

/// The same for a still doodad, unless it is too far to be drawn.
void SetUrgent(const CMapDoodadDef* doodad) {
    if ((doodad->sphere.c - s_lastView).SquaredMag() <= CWorldScene::s_fadeDistMinSqr[doodad->fadeLevel]) {
        SetUrgent(doodad->bbox);
    }
}

} // namespace

void CShadowMaps::Update(const C3Vector& pos, BOOL useCullFrustum) {
    const C3Vector sunDir = CShadowCache::s_sunDir;
    const bool fitted = CShadowCache::IsFitted();
    const uint32_t count = MapCount();
    const C3Vector turn = sunDir - s_heldSun;

    if (!fitted || Dot(turn, turn) > SUN_STEP * SUN_STEP) {
        s_heldSun = sunDir;
    }

    CShadowCache::s_sunDir = s_heldSun;
    FrameState frame;
    std::fill(std::begin(frame.positions), std::end(frame.positions), pos);
    frame.sunDir = s_heldSun;
    frame.still = CWorldScene::s_activeWorldView == s_lastView;
    // Fitted maps go with the camera, the others with the viewer.
    C3Vector heading = fitted ? CWorldScene::s_activeWorldView - s_lastView : pos - s_lastPos;
    const float moved = heading.Mag();
    // A wall pulls the camera to the player at once, and a fast turn swings it: only the player tells a jump.
    const bool jump = (pos - s_lastPos).Mag() > JUMP;
    const bool isPut = jump || moved > JUMP;
    heading = moved > 0.0f && !isPut ? heading * (1.0f / moved) : C3Vector(0.0f, 0.0f, 0.0f);
    std::fill(std::begin(frame.headings), std::end(frame.headings), heading);
    std::fill(std::begin(frame.moves), std::end(frame.moves), moved);
    s_lastView = CWorldScene::s_activeWorldView;
    s_lastPos = pos;

    SettleEvents(s_events);

    for (ShadowMap& map : s_maps) {
        ApplyEvents(map, s_events);
    }

    for (Gathering& walk : s_far) {
        walk.steps = true;

        if (walk.active) {
            walk.events.insert(walk.events.end(), s_events.begin(), s_events.end());
        }
    }

    s_events.clear();

    if (jump || s_loaded || s_generation != CShadowCache::s_generation) {
        s_generation = CShadowCache::s_generation;
        s_loaded = false;
        s_interiorClear = false;

        for (Gathering& walk : s_far) {
            walk.active = false;
        }

        for (ShadowMap& map : s_maps) {
            map.valid = false;
        }
    }

    if (!fitted) {
        s_squares = Squares();
        CShadowCache::s_extDynShadow.m_dir = C3Vector(1.0f, 0.0f, 0.0f);

        if (!useCullFrustum) {
            CShadowCache::s_extDynShadow.m_lastPos = pos;
            CShadowCache::s_extDynShadow.m_sunDir = sunDir;
        }
    }

    // Nothing of the exterior is seen: its maps stay as they are, and what fitted ones are read with stays too.
    if (!useCullFrustum || (fitted && !PlanSquares(pos, frame, isPut))) {
        DrawInterior(pos);
        CShadowCache::s_sunDir = sunDir;
        return;
    }

    for (uint32_t i = 1; i < CShadowCache::NUM_MAPS && !fitted; i++) {
        frame.positions[i].x = floorf(pos.x / s_steps[i]) * s_steps[i];
        frame.positions[i].y = floorf(pos.y / s_steps[i]) * s_steps[i];
        frame.positions[i].z = floorf(pos.z / s_steps[i]) * s_steps[i];
    }

    UpdateStatic(frame);

    for (uint32_t i = 0; i < CShadowCache::NUM_MAPS; i++) {
        // A map that is not in use is where the last one is: what reads the first map that holds a place never comes to it.
        const uint32_t from = std::min(i, count - 1);
        CShadowBand& band = Band(i);
        band.m_lastPos = s_maps[from].center;
        band.m_pos = s_maps[from].center;
        band.m_sunDir = s_maps[from].sunDir;
        band.m_radius = Band(from).m_radius;
        band.m_dir = Band(from).m_dir;
    }

    CShadowCache::s_sunDir = s_maps[0].sunDir;
    DrawInterior(fitted ? pos : s_maps[0].center);

    const int32_t flags = CShadowCacheQueryData::QUERY_UNITS | CShadowCacheQueryData::QUERY_WORLD_MASK;
    CShadowCacheQueryData detail;
    SetFrustum(detail, 0, s_maps[0].center, s_maps[0].radius, CShadowCache::s_extDynShadow.m_dir);
    detail.m_queryFlags[0] = flags;
    detail.m_lastBand = 0;
    DrawMoving(detail, 0);

    CShadowCacheQueryData bands;
    CFrustum inner = detail.m_frustums[0];

    for (uint32_t i = 0; i + 1 < count; i++) {
        const ShadowMap& map = s_maps[i + 1];
        CShadowCache::s_sunDir = map.sunDir;
        SetFrustum(bands, i, map.center, map.radius, CShadowCache::s_extShadowBands[i].m_dir);
        bands.m_queryFlags[i] = flags;

        // What is all in the map before it casts no shadow out of it. A fitted map is whole: it is read by the distance
        // along the view, and mixed with the one before.
        if (!fitted) {
            inner.InvertPlanes();
            bands.m_cullFrustums[i] = inner;
            bands.m_useCullFrustum[i] = 1;
            inner = bands.m_frustums[i];
        }
    }

    if (count > 1) {
        bands.m_lastBand = static_cast<int32_t>(count) - 2;
        DrawMoving(bands, 1);
    }

    // CShadowQuery::RenderCallback does it for the frames that draw a map.
    CShaderEffect::s_shadowValue = CShadowCache::GetShadowValue();
    CShadowCache::s_sunDir = sunDir;
}

void CShadowMaps::OnMovingCaster(int32_t band, const CAaBox& box) {
    if (!s_gathering) {
        return;
    }

    ShadowMap& map = s_gathering[band];
    const C3Vector center = (box.b + box.t) * 0.5f;
    // An animation may reach out of the box.
    const C3Vector half = (box.t - box.b) * 0.75f;
    const C3Vector offset = center - map.center;
    const float x = Dot(offset, map.right);
    const float y = Dot(offset, map.up);
    const float width = fabsf(map.right.x) * half.x + fabsf(map.right.y) * half.y + fabsf(map.right.z) * half.z;
    const float height = fabsf(map.up.x) * half.x + fabsf(map.up.y) * half.y + fabsf(map.up.z) * half.z;

    // Too large, infinite or not a number: it may be drawn anywhere.
    if (!(fabsf(x) + fabsf(y) + width + height < 1000000.0f)) {
        memset(map.clean, 0, sizeof(map.clean));
        return;
    }

    const auto tile = [&](float yards) { return std::clamp(static_cast<int32_t>((yards + map.radius) * TILES / (2.0f * map.radius)), 0, static_cast<int32_t>(TILES) - 1); };
    const int32_t left = tile(x - width);
    const int32_t right = tile(x + width);
    const int32_t top = tile(-y - height);
    const int32_t bottom = tile(-y + height);
    const uint16_t tiles = static_cast<uint16_t>((2u << right) - (1u << left));

    for (int32_t row = top; row <= bottom; row++) {
        map.clean[row] &= ~tiles;
    }
}

void CShadowMaps::OnMapLoad() {
    s_loaded = true;
}

void CShadowMaps::OnDoodadDefPlace(CMapDoodadDef* doodadDef) {
    if (!CShadowCache::UsesUpdateCallback()) {
        s_events.clear();
    } else if (doodadDef->staticFlags & MAP_STATIC_FLAGS::MAP_STATIC_FLAG_EXTERNAL) {
        s_events.push_back(reinterpret_cast<uintptr_t>(doodadDef));
    } else {
        SetUrgent(doodadDef);
    }
}

void CShadowMaps::OnDoodadDefFree(CMapDoodadDef* doodadDef) {
    // The lists are made again with the textures.
    if (!CShadowCache::UsesUpdateCallback()) {
        s_events.clear();
        return;
    }

    s_events.push_back(reinterpret_cast<uintptr_t>(doodadDef) | FREED);

    if (doodadDef->flags & MAPOBJ_FLAG_PREPARED && !(doodadDef->staticFlags & MAP_STATIC_FLAGS::MAP_STATIC_FLAG_EXTERNAL)) {
        SetUrgent(doodadDef);
    }
}

void CShadowMaps::OnMapObjDefPlace(CMapObjDef* mapObjDef) {
    SetUrgent(mapObjDef->bbox);
}

void CShadowMaps::OnMapObjDefFree(CMapObjDef* mapObjDef) {
    Remove(s_movingDefs, mapObjDef);

    for (ShadowMap& map : s_maps) {
        Remove(map.mapObjDefs, mapObjDef);
        Remove(map.departed, mapObjDef);
    }

    for (Gathering& walk : s_far) {
        SkipMapObjDef(walk, mapObjDef);
        Remove(walk.movingDefs, mapObjDef);
        Remove(walk.map.mapObjDefs, mapObjDef);
        Remove(walk.map.departed, mapObjDef);
    }

    if (mapObjDef->flags & MAPOBJ_FLAG_PREPARED && !(mapObjDef->flags & MAPOBJ_FLAG_NO_DEPTH_SORT)) {
        CShadowMaps::OnMapObjDefPlace(mapObjDef);
    }
}

void CShadowMaps::OnMapObjDefMove(CMapObjDef* mapObjDef) {
    if (mapObjDef->flags & MAPOBJ_FLAG_NO_DEPTH_SORT) {
        return;
    }

    // From now on it is drawn each frame, and the static maps have to lose it.
    s_movingDefs.push_back(mapObjDef);

    for (ShadowMap& map : s_maps) {
        if (Contains(map.mapObjDefs, mapObjDef)) {
            map.stale = true;
            map.departed.push_back(mapObjDef);
        }
    }

    for (Gathering& walk : s_far) {
        if (!walk.active) {
            continue;
        }

        walk.movingDefs.push_back(mapObjDef);

        if (Contains(walk.map.mapObjDefs, mapObjDef)) {
            // The spare is drawn once more after this time. To start again now would never end where many start to move.
            walk.map.departed.push_back(mapObjDef);
        } else {
            SkipMapObjDef(walk, mapObjDef);
            VisitDoodads(mapObjDef, walk);
        }
    }

    // Some of its doodads may have been drawn without it.
    SetUrgent(mapObjDef->bbox);
}
