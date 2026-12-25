#pragma once

// What a program of the ground reads, whoever wrote it. Read by C++ and by HLSL.
//
// All chunks that share a pipeline are drawn with one indirect call. The number of a chunk's record is a push constant, the first word
// of them, plus the number of the draw in the call; the vertex program gives it to the pixels on location 0, flat. Record k of the
// vertex programs, record k of the pixel programs and draw k belong together.
//
// A record says where the constant blocks of its draw are and which slots its pictures and samplers have. What each block holds is
// between the program and whoever fills it (GroundPrograms.h); after the record come the blocks of our own programs.

#include "engine/graphics/device/world-programs/Records.h"
#ifdef __cplusplus
#include <cstddef>
#endif

// The set with the records, after the one of all images and samplers. Each a storage buffer.
#define GXVK_RECORDS_SET 1
#define GXVK_PIXEL_RECORDS_BINDING 0
#define GXVK_VERTEX_RECORDS_BINDING 200

#define GXVK_RECORD_BYTES 576
#define GXVK_RECORD_BLOCKS 16
#define GXVK_RECORD_IMAGES 64
#define GXVK_RECORD_SAMPLERS 16

// The pictures of a chunk have slots that follow each other: a square with the weights of layers 1 to 3 in the red, green and blue and
// the baked shadow in the alpha, the colors of layers 0 to 3, then their heights. Layers 4 to 7 have the same three groups further on,
// the red, green and blue of their square being the weights of layers 5 to 7 and its alpha those of layer 4.
#define GXVK_GROUND_WEIGHTS_SLOT 0
#define GXVK_GROUND_COLORS_SLOT 1
#define GXVK_GROUND_HEIGHTS_SLOT 5
#define GXVK_GROUND_SECOND_SET_SLOT 17
#define GXVK_GROUND_SLOTS_FEW_LAYERS 9
#define GXVK_GROUND_SLOTS_MANY_LAYERS 26
#define GXVK_GROUND_LAYERS_PER_SET 4
#define GXVK_GROUND_LAYERS 8

// The locations of what a vertex has. The heights of a coarser ground (2 numbers, at 3) are not there yet: they read as zero.
#define GXVK_GROUND_POSITION 0
#define GXVK_GROUND_NORMAL 1
#define GXVK_GROUND_COLOR 2

// A chunk has 145 vertices, then 9 for each of its sides that lie on the border of a tile, at most two: the foot of a short wall
// under the edge, which hides what a rounding leaves open between two tiles.
#define GXVK_GROUND_VERTICES 145
#define GXVK_GROUND_SIDE_VERTICES 9
#define GXVK_GROUND_VERTEX_ROOM (GXVK_GROUND_VERTICES + 2 * GXVK_GROUND_SIDE_VERTICES)
// A row of corners and the row of centres that follows it.
#define GXVK_GROUND_VERTEX_STRIDE 17
// The sides, a bit each, in the order of their vertices: x is highest in the north, y in the west.
#define GXVK_GROUND_NORTH 0x1u
#define GXVK_GROUND_SOUTH 0x2u
#define GXVK_GROUND_WEST 0x4u
#define GXVK_GROUND_EAST 0x8u
#define GXVK_GROUND_SIDES 0xFu
// From a corner to the centre beside it.
#define GXVK_GROUND_HALF_CELL 2.0833333f
#define GXVK_GROUND_CHUNK_SIDE 33.333332f
/// The most lamps one chunk may receive.
#define GXVK_GROUND_MOST_LAMPS 8

// The constants of our programs.
#define GXVK_GROUND_CONSTANT_LAYERS 0 // the most layers a chunk of the pipeline has: 4 or 8
#define GXVK_GROUND_CONSTANT_MIX 1
#define GXVK_GROUND_CONSTANTS 2

// How the layers are mixed, as GroundMix.
#define GXVK_GROUND_MIX_OVER 0
#define GXVK_GROUND_MIX_WEIGHTS 1
#define GXVK_GROUND_MIX_HEIGHTS 2

#ifdef __cplusplus
namespace GxVk {
#endif

/// A vertex as the card holds it: the programs read the normal and the color as numbers.
struct GroundVertexGpu {
    /// Relative to the origin of the ground.
    float x;
    float y;
    float z;
    /// Three signed bytes.
    uint normal;
    /// Blue in the low byte, then green, red and alpha.
    uint color;
};

/// The block of a view: one for all of its chunks.
struct GroundViewGpu {
    /// From the origin of the ground to that of the view and of the lights.
    float3 shift;
    /// The number of a LightGpu.
    uint light;
};

/// What of a chunk depends neither on where the ground's origin is nor on the time.
struct GroundLayersGpu {
    /// A number a layer: how many times the picture repeats over the chunk, and what makes a height of the picture's.
    float4 repeats[2];
    float4 heightScale[2];
    float4 heightOffset[2];
    uint layers;
    /// The layers the light does not darken, a bit each.
    uint overbright;
    /// Whether the alpha of the first square is a shadow: without this nobody reads it.
    uint bakedShadow;
    uint spare;
};

/// Where a chunk is and how far its layers have moved.
struct GroundPlacementGpu {
    /// The north west corner in xy and the height of the middle in z, relative to the origin of the ground: the one row that changes
    /// with it.
    float4 corner;
    /// In repeats, two a layer: along the columns, then along the rows.
    float4 shifts[4];
};

/// The record of our programs, for either stage.
struct GroundRecordGpu {
    GPU_RECORD(GroundViewGpu, 16) view;
    GPU_RECORD(GroundLayersGpu, 16) layers;
    GPU_RECORD(GroundPlacementGpu, 16) placement;
    uint2 otherBlocks[GXVK_RECORD_BLOCKS - 3];
    uint4 spare[8];
    /// Slots. Ours read the first alone, where the pictures of the chunk start.
    uint images[GXVK_RECORD_IMAGES];
    /// Slots: one that repeats, for the layers, and one that holds the edge, for the weights.
    uint samplers[GXVK_RECORD_SAMPLERS];
};

/// The push constants of a draw of the ground. Every program reads the first word; ours read those a WorldPush has too.
struct GroundPush {
    uint firstRecord;
    uint view;
    GPU_RECORD(TablesGpu, 8) tables;
    /// How many a chunk receives, GXVK_GROUND_MOST_LAMPS at most.
    uint lampsOfChunk;
    uint spare[27];
};

/// A chunk in the pictures of GroundLighting.hlsl.
struct GroundLightingDraw {
    /// Of the box around it, relative to the origin of the ground.
    float3 middle;
    uint spare;
};

/// The push constants of these pictures. The third and the fourth word are those of a WorldPush.
struct GroundLightingPush {
    /// In `draws`: that of the first draw of a call.
    uint firstDraw;
    uint view;
    GPU_RECORD(TablesGpu, 8) tables;
    GPU_TABLE(GroundLightingDraw, GXVK_TABLE_RECORDS, 16) draws;
    /// GroundViewGpu::light.
    uint light;
    uint lampsOfChunk;
    /// GroundViewGpu::shift. The programs read three numbers together at a multiple of 16 bytes only.
    float3 shift;
    uint spare[21];
};

/// The corner of a chunk alone, to write it in place.
struct GroundCornerGpu {
    float4 row;
};

/// There is a `placement`: a chunk no view has shown yet has none.
#define GXVK_GROUND_MOVE_PLACEMENT 0x10u

/// A chunk whose vertices get another origin (GroundMove.hlsl).
struct GroundMoveGpu {
    /// The first and the last line of the chunk, relative to the new origin: in x, then in y.
    float2 linesX;
    float2 linesY;
    /// What goes to `placement`.
    float4 corner;
    GPU_RECORD(GroundCornerGpu, 16) placement;
    uint firstVertex;
    /// GXVK_GROUND_NORTH..., and GXVK_GROUND_MOVE_PLACEMENT.
    uint flags;
};

struct GroundMovePush {
    GPU_TABLE(GroundMoveGpu, GXVK_TABLE_RECORDS, 16) moves;
    GPU_TABLE(GroundVertexGpu, GXVK_TABLE_ROWS, 4) vertices;
    uint spare[28];
};

#ifdef __cplusplus

static_assert(sizeof(GroundVertexGpu) == 20);
static_assert(sizeof(GroundViewGpu) == 16);
static_assert(sizeof(GroundLayersGpu) == 112);
static_assert(sizeof(GroundPlacementGpu) == 80);
static_assert(sizeof(GroundRecordGpu) == GXVK_RECORD_BYTES);
static_assert(offsetof(GroundRecordGpu, images) == 256);
static_assert(offsetof(GroundRecordGpu, samplers) == 512);
static_assert(sizeof(GroundPush) == 128);
static_assert(sizeof(GroundLightingDraw) == 16);
static_assert(sizeof(GroundLightingPush) == 128);
static_assert(offsetof(GroundLightingPush, shift) == 32);
static_assert(offsetof(GroundPush, firstRecord) == 0);
static_assert(sizeof(GroundMoveGpu) == 48);
static_assert(sizeof(GroundMovePush) == 128);

} // namespace GxVk

#endif
