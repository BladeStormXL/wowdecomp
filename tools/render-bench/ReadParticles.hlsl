// Writes the corners that the program of the particles makes of the records of one emitter: what the bench compares with the
// vertices of the game.

#include "engine/graphics/device/world-programs/Records.h"

/// 12 words a corner.
struct ParticleCornerRow {
    float4 positionU;
    float4 vSpare;
    float4 color;
};

struct ReadParticlesPush {
    GPU_RECORD(TablesGpu, 8) tables;
    uint view;
    uint pass;
    GPU_TABLE(ParticleCornerRow, GXVK_TABLE_ROWS, 16) corners;
    /// The row of its first corner.
    uint first;
    uint emitter;
    uint count;
};

[[vk::push_constant]] ReadParticlesPush g_push;

#include "engine/graphics/device/world-programs/Tables.hlsli"
#include "engine/graphics/device/world-programs/Particle.hlsli"

[numthreads(64, 1, 1)]
void ReadParticles(uint3 id : SV_DispatchThreadID) {
    if (id.x >= g_push.count) {
        return;
    }

    const ParticleCorner corner = GetParticleCorner(GetParticleEmitter(g_push.emitter), id.x);
    ParticleCornerRow row;
    row.positionU = float4(corner.position, corner.texcoord.x);
    row.vSpare = float4(corner.texcoord.y, 0.0, 0.0, 0.0);
    row.color = corner.color;
    g_push.corners.Get().at[g_push.first + id.x] = row;
}
