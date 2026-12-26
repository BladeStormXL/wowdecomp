// Leaves out the plants a view does not show and puts the others one after the other, model by model, with the draw of each model:
//
//   GrassTest    a group a slice    which of its plants are in sight
//   GrassCount   a thread a block   how many its slices keep
//   GrassBegin   a thread a model   where the plants of its blocks go, and the draw
//   GrassPlace   a group a slice    the plants
#include "engine/graphics/device/world-programs/GrassRecords.h"

[[vk::push_constant]] GrassCullPush g_push;

groupshared uint g_kept[2];

float3 PlaceOf(GrassPlantGpu plant, uint chunk) {
    return asfloat(uint3(plant.words[0], plant.words[1], plant.words[2])) + g_push.chunks.Get().at[chunk].corner;
}

[numthreads(GXVK_GRASS_SLICE, 1, 1)]
void GrassTest(uint3 group : SV_GroupID, uint thread : SV_GroupIndex) {
    const uint number = g_push.first + group.x;
    const GrassSliceGpu slice = g_push.slices.Get().at[number];

    if (thread < 2) {
        g_kept[thread] = 0;
    }

    GroupMemoryBarrierWithGroupSync();

    if (thread < slice.count) {
        const GrassPlantGpu plant = g_push.plants.Get().at[slice.first + thread];
        const GrassSightGpu sight = g_push.sight.Get();
        const float3 place = PlaceOf(plant, slice.chunk);
        const float size = float(plant.words[6] & 0xFF) * (2.0f / 255.0f);
        const float reach = g_push.models.Get().at[g_push.blocks.Get().at[slice.block].model].reach * size + GXVK_GRASS_SWAY;
        bool isSeen = distance(place, sight.eye) < sight.farthest + reach;

        for (uint side = 0; side < 5; side++) {
            isSeen = isSeen && dot(sight.sides[side].xyz, place) + sight.sides[side].w > -reach;
        }

        if (isSeen) {
            uint before;
            InterlockedOr(g_kept[thread >> 5], 1u << (thread & 31), before);
        }
    }

    GroupMemoryBarrierWithGroupSync();

    if (thread < 2) {
        g_push.masks.Get().at[number].bits[thread] = g_kept[thread];
    }
}

uint CountOf(uint slice) {
    const GrassMaskGpu mask = g_push.masks.Get().at[slice];
    return countbits(mask.bits[0]) + countbits(mask.bits[1]);
}

[numthreads(64, 1, 1)]
void GrassCount(uint3 thread : SV_DispatchThreadID) {
    const uint number = g_push.first + thread.x;

    if (number >= g_push.end) {
        return;
    }

    const uint first = g_push.blocks.Get().at[number].firstSlice;
    const uint slices = g_push.blocks.Get().at[number].sliceCount;
    uint count = 0;

    for (uint i = 0; i < slices; i++) {
        count += CountOf(first + i);
    }

    g_push.blocks.Get().at[number].count = count;
}

[numthreads(64, 1, 1)]
void GrassBegin(uint3 thread : SV_DispatchThreadID) {
    const uint number = g_push.first + thread.x;

    if (number >= g_push.end) {
        return;
    }

    const GrassModelGpu model = g_push.models.Get().at[number];
    uint next = model.first;

    for (uint i = 0; i < model.blockCount; i++) {
        g_push.blocks.Get().at[model.firstBlock + i].first = next;
        next += g_push.blocks.Get().at[model.firstBlock + i].count;
    }

    GrassDrawGpu draw;
    draw.indexCount = model.indexCount;
    draw.instanceCount = next - model.first;
    draw.firstIndex = model.firstIndex;
    draw.vertexOffset = model.firstVertex;
    draw.firstInstance = model.first;
    g_push.draws.Get().at[number] = draw;
}

groupshared uint g_first;

[numthreads(GXVK_GRASS_SLICE, 1, 1)]
void GrassPlace(uint3 group : SV_GroupID, uint thread : SV_GroupIndex) {
    const uint number = g_push.first + group.x;
    const GrassSliceGpu slice = g_push.slices.Get().at[number];

    if (thread == 0) {
        uint first = g_push.blocks.Get().at[slice.block].first;

        for (uint i = g_push.blocks.Get().at[slice.block].firstSlice; i < number; i++) {
            first += CountOf(i);
        }

        g_first = first;
    }

    GroupMemoryBarrierWithGroupSync();
    const GrassMaskGpu mask = g_push.masks.Get().at[number];
    const uint bit = 1u << (thread & 31);

    if (mask.bits[thread >> 5] & bit) {
        const uint before = countbits(mask.bits[thread >> 5] & (bit - 1)) + (thread < 32 ? 0 : countbits(mask.bits[0]));
        GrassPlantGpu plant = g_push.plants.Get().at[slice.first + thread];
        const float3 place = PlaceOf(plant, slice.chunk);
        plant.words[0] = asuint(place.x);
        plant.words[1] = asuint(place.y);
        plant.words[2] = asuint(place.z);
        g_push.drawn.Get().at[g_first + before] = plant;
    }
}
