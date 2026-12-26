#pragma once

// The blocks that are laid the same whatever is drawn, row by row, and what fills them. Only for the sources of this
// library: its callers have the sizes and the functions of the headers beside it.

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <type_traits>
#include "engine/graphics/device/modern-programs/Frame.h"
#include "engine/graphics/device/modern-programs/Layout.h"

namespace ModernPrograms {

/// Four numbers of a block. The names of the rows say what the programs do with them.
struct Row {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 0.0f;
};

constexpr size_t ROW_BYTES = 16;
static_assert(sizeof(Row) == ROW_BYTES);

struct FogRecord {
    /// start, end, density, offset.
    Row range;
    /// x not 0: an older fog, clamp((y - distance) * z, 0, 1) ^ w, which reads neither the row before nor the heights.
    Row older;
    /// The plane of the height, in view space: the height of a place over it is its dot with (place, 1).
    Row plane;
    /// The near colour; w: 1 / the thickness of the band over the plane.
    Row nearColourAndRange;
    /// x: the density over the band; y, z, w: the far colour.
    Row lowDensityAndFarColour;
    /// x: the cosine at which the sun's cone starts; y, z, w: the sun's colour in the fog.
    Row sunConeAndColour;
    /// The near colour over the band; w: the distance from the near colour to the far one.
    Row lowNearColourAndDistance;
    /// x: the strength of the sun in the fog.
    Row sunStrength;
    /// Toward the sun, in view space; w: the slack of the height.
    Row towardSunAndSlack;
    /// A cubic of 1 - the height in the band: 1 minus its result is the share of what is over the band.
    Row heightCurve;
    /// The end fog on the plane, and over the band.
    Row endCurve;
    Row endLowCurve;
    /// The far and the near distance of the end fog, the share of the ordinary fog that is kept, the weight.
    Row endAndWeight;
    /// The far colour over the band; w: where the colours start to change.
    Row lowFarColourAndStart;
};

constexpr size_t FOG_RECORD_ROWS = 14;
static_assert(sizeof(FogRecord) == FOG_RECORD_ROWS * ROW_BYTES);
static_assert(offsetof(FogRecord, endAndWeight) == 12 * ROW_BYTES);

/// Pixel stage, register 5.
struct SceneBlock {
    FogRecord fogs[MAX_FOGS];
    /// x: the far end of the fog grid; y not 0: no fog of the list is drawn.
    Row gridAndSwitch;
    /// x and y: 1 / the size of the screen, for the lights, then for the mask.
    Row lightScreen;
    Row maskScreen;
    Row unread0;
    /// y above 0: the light is added up in linear space; z multiplies the light baked in the vertices of buildings.
    Row lightMode;
    /// The world's up, in view space.
    Row up;
    Row unread1[4];
    /// x: the near end of the lights kept in a volume; z: what its depth is divided by.
    Row volume;
    /// y: the saturation of that volume.
    Row volumeColour;
};

static_assert(sizeof(SceneBlock) == SCENE_BYTES);
static_assert(offsetof(SceneBlock, gridAndSwitch) == 168 * ROW_BYTES);
static_assert(offsetof(SceneBlock, lightMode) == 172 * ROW_BYTES);
static_assert(offsetof(SceneBlock, up) == 173 * ROW_BYTES);
static_assert(offsetof(SceneBlock, volume) == 178 * ROW_BYTES);

/// Pixel stage, register 7.
struct ExtraLightBlock {
    /// The direction, in the axes of the light block; w: the strength, 0 for none.
    Row directionAndStrength;
    Row colour;
};

static_assert(sizeof(ExtraLightBlock) == EXTRA_LIGHT_BYTES);

/// Pixel stage, register 8. Its two directions are in the axes of the normals the program lights: those of view space, but
/// those of ground space for the ground seen from far.
struct LightBlock {
    Row skyAmbient;
    Row horizonAmbient;
    Row groundAmbient;
    /// The way the sunlight travels.
    Row sunDirection;
    /// Where the sunlight fades around, then x: where the fade starts, y: 1 / its length, z: its strength, 0 for none.
    Row fadeCentre;
    Row fade;
    Row sunColour;
    Row highlightColour;
    /// x not 0: the edges of the triangles are darkened; y: the strength of the highlight; w: that of the light baked in the
    /// vertices of buildings.
    Row edgesAndHighlight;
    /// Added to the light by the programs with the simple light alone: 0 here.
    Row added;
    /// The world's up.
    Row up;
};

static_assert(sizeof(LightBlock) == LIGHT_BYTES);
static_assert(offsetof(LightBlock, sunColour) == 6 * ROW_BYTES);
static_assert(offsetof(LightBlock, up) == 10 * ROW_BYTES);

/// Vertex stage, register 4.
struct ProjectionBlock {
    Row toClip[4];
    /// The frame before, for the passes that write motion.
    Row unread[12];
};

static_assert(sizeof(ProjectionBlock) == PROJECTION_BYTES);

/// The record of a draw, as Layout.h describes it.
constexpr uint32_t RECORD_IMAGE_REGISTERS = 64;
constexpr uint32_t RECORD_SAMPLER_REGISTERS = 16;

struct Record {
    uint64_t blocks[RECORD_BLOCK_ADDRESSES];
    uint32_t unused[RECORD_FIRST_IMAGE_WORD];
    uint32_t images[RECORD_IMAGE_REGISTERS];
    uint32_t samplers[RECORD_SAMPLER_REGISTERS];
};

static_assert(sizeof(Record) == RECORD_BYTES);
static_assert(offsetof(Record, images) == sizeof(uint64_t) * RECORD_BLOCK_ADDRESSES + sizeof(uint32_t) * RECORD_FIRST_IMAGE_WORD);
static_assert(offsetof(Record, samplers) == sizeof(uint64_t) * RECORD_BLOCK_ADDRESSES + sizeof(uint32_t) * RECORD_FIRST_SAMPLER_WORD);

/// The registers of these blocks.
constexpr uint32_t PIXEL_SCENE_REGISTER = 5;
constexpr uint32_t PIXEL_EXTRA_LIGHT_REGISTER = 7;
constexpr uint32_t PIXEL_LIGHT_REGISTER = 8;
constexpr uint32_t VERTEX_PROJECTION_REGISTER = 4;

/// The registers of the pictures that are the same for all things.
constexpr uint32_t LIGHT0_IMAGE = 11;
constexpr uint32_t SHADOW_MASK_IMAGE = 12;
constexpr uint32_t FOG_GRID_IMAGE = 16;

constexpr float SWITCH_ON = 1.0f;

/// The numbers of a matrix, as Matrix lays them.
constexpr uint32_t MATRIX_SIDE = 4;
constexpr uint32_t MATRIX_UP_ROW = 2;
constexpr uint32_t MATRIX_MOVE_ROW = 3;

/// Number @p column of row @p row.
float At(const Matrix& matrix, uint32_t row, uint32_t column);

/// Row @p i of a block: what gives number i of the result when it is multiplied with (place, 1).
Row BlockRow(const Matrix& matrix, uint32_t i);

Row WithW(const Vector3& v, float w);

/// 1 / the size of the screen, in x and y.
Row ScreenScale(const Frame& frame);

/// How many fogs a pixel mixes.
uint32_t MixedFogs(const Frame& frame);

/// The record of a fog, with every value that could break the picture brought back to one that cannot.
///
/// @param weight  its share, the shares of the mixed fogs already summing to 1
FogRecord MakeFogRecord(const Fog& given, float weight, const Frame& frame);

/// The fogs in view space, and the switches of the picture.
SceneBlock MakeSceneBlock(const Frame& frame);

/// The sun and the three ambient colours.
///
/// @param toNormals  from ground space to the space of the normals: Frame::groundToView where they are in view space, the
///                   identity where they are in ground space
LightBlock MakeLightBlock(const Matrix& toNormals, const Light& light);

/// From view space to the screen.
ProjectionBlock MakeProjectionBlock(const Frame& frame);

/// A record whose registers all name what the programs may be given without reading it.
Record MakeUnreadRecord(uint64_t block, uint32_t image, uint32_t sampler);

/// Copies a block over the memory of the caller, once.
template <typename Block>
bool Give(const Block& block, std::span<std::byte> to) {
    static_assert(std::is_trivially_copyable_v<Block>);

    if (to.size() < sizeof(Block)) {
        return false;
    }

    std::memcpy(to.data(), &block, sizeof(Block));
    return true;
}

} // namespace ModernPrograms
