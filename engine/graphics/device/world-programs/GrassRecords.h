#pragma once

// What the programs that choose the plants of a view read and write (GrassCull.hlsl). Read by C++ and by HLSL.
//
// The plants of a view come in slices of one model and one chunk. The slices of a model follow each other, and are counted by blocks: a
// block never has two models. So the place of a plant among those that are drawn does not depend on which slice the card is done with
// first, and the same view always gives the same picture.

#include "engine/graphics/device/world-programs/Records.h"
#ifdef __cplusplus
#include <cstddef>
#endif

/// The most plants of a slice, and the most slices of a block.
#define GXVK_GRASS_SLICE 64
#define GXVK_GRASS_BLOCK 64
/// How far the wind and who walks by may move a plant from where it stands.
#define GXVK_GRASS_SWAY 1.0f

#ifdef __cplusplus
namespace GxVk {
#endif

/// ModernPrograms::GrassInstance: the place is in the first three words, half the size in the lowest byte of the last.
struct GrassPlantGpu {
    uint words[7];
};

struct GrassSliceGpu {
    /// Its plants, among those of all chunks.
    uint first;
    uint count;
    uint chunk;
    uint block;
};

struct GrassBlockGpu {
    uint firstSlice;
    uint sliceCount;
    uint model;
    /// Written by GrassCount: the plants that are drawn.
    uint count;
    /// Written by GrassBegin: where they go.
    uint first;
    uint spare[3];
};

struct GrassChunkGpu {
    /// Relative to the origin of the view.
    float3 corner;
    uint spare;
};

struct GrassModelGpu {
    /// How far its farthest vertex is from where it stands, at the size 1.
    float reach;
    uint firstBlock;
    uint blockCount;
    /// Where its plants start among those that are drawn.
    uint first;
    uint indexCount;
    uint firstIndex;
    int firstVertex;
    uint spare;
};

/// VkDrawIndexedIndirectCommand.
struct GrassDrawGpu {
    uint indexCount;
    uint instanceCount;
    uint firstIndex;
    int vertexOffset;
    uint firstInstance;
};

/// Which plants of a slice are drawn, a bit each.
struct GrassMaskGpu {
    uint bits[2];
};

struct GrassSightGpu {
    /// The left, the right, the lower and the upper side of the view: what is on the inner side is above 0. The last one is that of the eye.
    float4 sides[5];
    float3 eye;
    /// Past it no plant is seen.
    float farthest;
};

/// The push constants of all four programs.
struct GrassCullPush {
    GPU_TABLE(GrassPlantGpu, GXVK_TABLE_ROWS, 4) plants;
    GPU_TABLE(GrassSliceGpu, GXVK_TABLE_RECORDS, 16) slices;
    GPU_TABLE(GrassBlockGpu, GXVK_TABLE_RECORDS, 16) blocks;
    GPU_TABLE(GrassChunkGpu, GXVK_TABLE_RECORDS, 16) chunks;
    GPU_TABLE(GrassModelGpu, GXVK_TABLE_RECORDS, 16) models;
    GPU_TABLE(GrassMaskGpu, GXVK_TABLE_RECORDS, 8) masks;
    GPU_TABLE(GrassPlantGpu, GXVK_TABLE_ROWS, 4) drawn;
    GPU_TABLE(GrassDrawGpu, GXVK_TABLE_RECORDS, 4) draws;
    GPU_RECORD(GrassSightGpu, 16) sight;
    /// The first slice, block or model of the call, and the end of them.
    uint first;
    uint end;
    uint spare[12];
};

#ifdef __cplusplus

static_assert(sizeof(GrassPlantGpu) == 28);
static_assert(sizeof(GrassSliceGpu) == 16);
static_assert(sizeof(GrassBlockGpu) == 32);
static_assert(sizeof(GrassChunkGpu) == 16);
static_assert(sizeof(GrassModelGpu) == 32);
static_assert(sizeof(GrassDrawGpu) == 20);
static_assert(sizeof(GrassSightGpu) == 96);
static_assert(offsetof(GrassCullPush, first) == 72);
static_assert(sizeof(GrassCullPush) == 128);

} // namespace GxVk

#endif
