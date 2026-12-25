#pragma once

// The blocks and the numbers that the buildings and the models share beyond those of the ground (FrameBlocks.h). Only for
// the sources of this library.

#include <array>
#include <cstddef>
#include <cstdint>
#include "engine/graphics/device/modern-programs/FrameBlocks.h"
#include "engine/graphics/device/modern-programs/Scene.h"

namespace ModernPrograms {

/// Four whole numbers of a block.
struct Words {
    uint32_t x = 0;
    uint32_t y = 0;
    uint32_t z = 0;
    uint32_t w = 0;
};

static_assert(sizeof(Words) == ROW_BYTES);

constexpr size_t SURFACE_ROWS = 28;

/// Pixel stage, register 0. The light of each copy comes after it for models.
struct SurfaceBlock {
    /// x: the number of the first fog to mix; z: that of the fog whose colours all of them take.
    Row firstFog;
    /// w not 0: the fog grid is read here.
    Row grid;
    /// x: one of the two below.
    Row fogUse;
    /// x, y, z: the numbers of the next three fogs; w: how many are mixed.
    Row otherFogs;
    Row unread0;
    /// y: how much of the pixels is drawn, 1 all of them.
    Row fade;
    /// x: multiplies the alpha; y: which pictures of a model mirror the surroundings (ModelMirror).
    Row alpha;
    /// The shares of the pictures of a model, for some of its shaders; for one of them a colour that multiplies.
    Row shares;
    Row unread1[3];
    /// The three colours of a tabard.
    Row tabard[3];
    Row unread2[4];
    /// x multiplies the colour, y the alpha.
    Row colour;
    /// Of buildings, a flat colour; w: its share. Of models, how much red, green and blue weigh in a grey; w: its share.
    Row flat;
    /// The rooms: what stands for the first three rows of the light block, then for the sun.
    Row skyAmbient;
    Row groundAmbient;
    Row horizonAmbient;
    Row sunColour;
    /// The shares of the pictures of a model, for the other shaders.
    Row otherShares;
    /// x and y: how fast a soft edge fades, and the power of it; z: how much of the fog is taken.
    Row fogShare;
    /// x: what the alpha does; y: how the light is made; w: 1 mixes the light of the rooms in.
    Words modes;
    Words dither;
};

static_assert(sizeof(SurfaceBlock) == SURFACE_ROWS * ROW_BYTES);
static_assert(offsetof(SurfaceBlock, fade) == 5 * ROW_BYTES);
static_assert(offsetof(SurfaceBlock, shares) == 7 * ROW_BYTES);
static_assert(offsetof(SurfaceBlock, tabard) == 11 * ROW_BYTES);
static_assert(offsetof(SurfaceBlock, colour) == 18 * ROW_BYTES);
static_assert(offsetof(SurfaceBlock, skyAmbient) == 20 * ROW_BYTES);
static_assert(offsetof(SurfaceBlock, otherShares) == 24 * ROW_BYTES);
static_assert(offsetof(SurfaceBlock, fogShare) == 25 * ROW_BYTES);
static_assert(offsetof(SurfaceBlock, modes) == 26 * ROW_BYTES);

/// SurfaceBlock::fogUse.x. The list of fogs knows two uses: it mixes its colour in, or, for any number but 0, it takes light
/// and alpha away. The grid of lit fog knows all five: it may also lead to white, to the grey whose double is 1, or bring
/// its light times the alpha.
constexpr float FOG_MIXES = 0.0f;
constexpr float FOG_DARKENS = 1.0f;
constexpr float GRID_TO_WHITE = 2.0f;
constexpr float GRID_TO_GREY = 3.0f;
constexpr float FOG_TIMES_ALPHA = 4.0f;
/// SurfaceBlock::modes.x.
constexpr uint32_t ALPHA_OF_TEXTURE = 0;
constexpr uint32_t ALPHA_ONE = 1;
constexpr uint32_t ALPHA_TESTED = 2;
constexpr uint32_t ALPHA_ADDED = 4;
/// SurfaceBlock::modes.y.
constexpr uint32_t LIGHT_NONE = 0;
constexpr uint32_t LIGHT_PLAIN = 1;
constexpr uint32_t LIGHT_WITH_BAKED = 2;

/// Pixel stage, register 4.
struct CellsBlock {
    /// x: where the first slice starts; z: the end of the last one over it.
    Row depth;
    Words counts;
    /// x: 0 for no light at all.
    Words on;
};

static_assert(sizeof(CellsBlock) == LIGHT_CELLS_BYTES);

/// Pixel stage, register 6.
struct ScreenBlock {
    /// For the passes that write motion.
    Row motion;
    /// x and y: 1 / the size of the screen, for the fog grid.
    Row screen;
};

static_assert(sizeof(ScreenBlock) == SCREEN_BYTES);

/// A light of the list: the names say what the programs read of it.
struct LampRecord {
    Row unread0[4];
    /// In view space.
    Row place;
    /// The way a cone shines, in view space.
    Row direction;
    /// The colour far from the light, then near it; w: where the first is whole, and where the second ends.
    Row farColour;
    Row nearColour;
    /// x: where the light starts to fall; z: 1 / the distance over which it does; w: the power of the edge of a cone.
    Row fall;
    Row unread1;
    /// The cosines of a cone: x where its edge starts, y where it ends, z 1 / the difference.
    Row cone;
    /// x: one of the two below; z: flags.
    Words kind;
};

constexpr uint32_t LAMP_ALL_SIDES = 0;
constexpr uint32_t LAMP_CONE = 1;

static_assert(sizeof(LampRecord) == LAMP_BYTES);
static_assert(offsetof(LampRecord, place) == 4 * ROW_BYTES);
static_assert(offsetof(LampRecord, cone) == 10 * ROW_BYTES);
static_assert(offsetof(LampRecord, kind) == 11 * ROW_BYTES);

constexpr uint32_t SHADOW_POINT_ROWS = 16;

struct ShadowMapRows {
    /// From view space to the map; the last row divides.
    Row toMap[4];
    /// The part of the map that is read, in 0 to 1: its first corner, then its last.
    Row part;
    /// x: up to which distance along the view; y: the texels across.
    Row farthestAndSize;
};

/// Pixel stage, register 9.
struct ShadowsBlock {
    ShadowMapRows maps[MAX_SHADOW_MAPS];
    Row unread0[6];
    /// Two points beside the middle one in each row: the first two rows for a read of five points, all of them for the
    /// mask when it reads 32, which it spreads by 4 / (the number of the map + 1).
    Row points[SHADOW_POINT_ROWS];
    /// x: how many maps; y not 0: the last one is for the rooms.
    Words count;
    Row unread2[95];
    /// x: multiplies what the maps let through; as whole numbers, y not 0: the maps are read, z not 0: other maps, which stay.
    float strength;
    uint32_t mapsOn;
    uint32_t stayingMapsOn;
    uint32_t unread3;
};

static_assert(sizeof(ShadowsBlock) == SUN_SHADOWS_BYTES);
static_assert(offsetof(ShadowsBlock, points) == 30 * ROW_BYTES);
static_assert(offsetof(ShadowsBlock, count) == 46 * ROW_BYTES);
static_assert(offsetof(ShadowsBlock, strength) == 142 * ROW_BYTES);

/// The registers of the blocks.
constexpr uint32_t PIXEL_SURFACE_REGISTER = 0;
constexpr uint32_t PIXEL_CELLS_REGISTER = 4;
constexpr uint32_t PIXEL_SCREEN_REGISTER = 6;
constexpr uint32_t PIXEL_SHADOWS_REGISTER = 9;

/// The registers of the pictures that no material has.
constexpr uint32_t LIGHT1_IMAGE = 23;
constexpr uint32_t LIGHT_VOLUME_IMAGE = 24;
constexpr uint32_t SHADOW_MAPS_IMAGE = 6;
constexpr uint32_t SHADOW_MAPS_SAMPLER = 6;

Vector3 Sum(const Vector3& a, const Vector3& b);

/// How many fogs of the scene block are those of the frame: one that draws nothing stands for none.
uint32_t FrameFogs(const SceneFrame& frame);

/// How many it holds with those of the groups. Where there is room, one that draws nothing comes after them.
uint32_t AllFogs(const SceneFrame& frame);

/// The scene block with the fogs of the groups and the far end of the fog grid.
SceneBlock MakeSceneBlock(const SceneFrame& frame);

/// Which fogs a surface mixes.
///
/// @param fogs   places in the scene block, the first @p count of them; with a count of 0 the first fogs of the frame
/// @param share  how much of them it takes; none with 0
void TakeFogs(const SceneFrame& frame, std::array<uint32_t, MIXED_FOGS> fogs, uint32_t count, float share, SurfaceBlock& block);

/// Row @p i of the block for a place that goes through @p first, then @p second.
Row BlockRowThrough(const Matrix& first, const Matrix& second, uint32_t i);

/// The sampler of a picture that repeats along the axes it is not clamped on.
uint32_t PictureSampler(const SceneFrame& frame, bool clampU, bool clampV);

} // namespace ModernPrograms
