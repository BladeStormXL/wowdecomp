// Reads one record of each table, member by member, and writes the members one after the other: what comes out is the record as
// the CPU wrote it, if both see the same members at the same places.

#include "engine/graphics/device/world-programs/Records.h"

struct ReadPush {
    GPU_RECORD(TablesGpu, 8) tables;
    uint view;
    uint pass;
    GPU_TABLE(uint, GXVK_TABLE_ROWS, 4) results;
    uint shadow;
    uint light;
    uint local;
    uint instance;
    uint textureWord;
    uint boneRow;
    uint particle;
    uint emitter;
};

[[vk::push_constant]] ReadPush g_push;

#include "engine/graphics/device/world-programs/Tables.hlsli"
#include "engine/graphics/device/world-programs/Particle.hlsli"

static uint g_written = 0;

void Put(uint value) {
    g_push.results.Get().at[g_written++] = value;
}

void Put(float value) {
    Put(asuint(value));
}

void Put(float2 value) {
    Put(value.x);
    Put(value.y);
}

void Put(float3 value) {
    Put(value.x);
    Put(value.y);
    Put(value.z);
}

void Put(float4 value) {
    Put(value.xyz);
    Put(value.w);
}

void Put(float3x4 rows) {
    Put(rows[0]);
    Put(rows[1]);
    Put(rows[2]);
}

void PutView(ViewGpu view) {
    for (uint row = 0; row < 4; row++) {
        Put(view.viewProjection[row]);
    }

    Put(view.toView);
    Put(view.eye);
    Put(view.time);
    Put(view.fogGrid);
    Put(view.fogSampler);
    Put(view.fogFarEnd);
    Put(view.spare);
}

void PutShadow(ShadowGpu shadow) {
    for (uint map = 0; map < 4; map++) {
        Put(shadow.toMap[map]);
    }

    for (uint word = 0; word < 4; word++) {
        Put(shadow.maps[word]);
    }

    Put(shadow.cutoff);
    Put(shadow.mapDirection);
    Put(shadow.texelSize);
    Put(shadow.rule);
    Put(shadow.fitted);

    Put(shadow.softRadius);
    Put(shadow.spare);
}

void PutLight(LightGpu light) {
    Put(light.sunDirection);
    Put(light.rule);
    Put(light.sunColor);
    Put(light.shadow);

    Put(light.ambient);
    Put(light.inside);
    Put(light.ambientBelow[0]);
    Put(light.ambientBelow[1]);

    Put(light.specular);
    Put(light.fogColor);
    Put(light.fogDensity);
    Put(light.fogScale);
    Put(light.fogOffset);
    Put(light.firstLocal);
    Put(light.localCount);
}

void PutLocalLight(LocalLightGpu light) {
    Put(light.position);
    Put(light.range);
    Put(light.color);
    Put(light.kind);
    Put(light.direction);
    Put(light.cone);
    Put(light.attenuation);
    Put(light.texture);
}

void PutObject(ObjectGpu object) {
    Put(object.toWorld);
    Put(object.scale);
    Put(object.color);
    Put(object.firstBone);
    Put(object.flags);
}

void PutInstance(InstanceGpu instance) {
    Put(instance.object);
    Put(instance.light);
    Put(instance.material);
    Put(instance.parameters);
}

void PutMaterial(MaterialGpu material) {
    Put(material.flags);
    Put(material.alphaTest);
    Put(material.spare);

    for (uint i = 0; i < 9; i++) {
        Put(material.textures[i]);
    }

    for (uint color = 0; color < 3; color++) {
        Put(material.colors[color]);
    }
}

void PutParticle(ParticleGpu particle) {
    Put(particle.age);
    Put(particle.position);
    Put(particle.velocity);
    Put(particle.seeds);
}

void PutEmitter(ParticleEmitterGpu emitter) {
    Put(emitter.toView);
    Put(emitter.firstParticle);
    Put(emitter.style);
    Put(emitter.light);
    Put(emitter.flags);
    Put(emitter.texture);
    Put(emitter.planeScale);
    Put(emitter.life);
    Put(emitter.alphaScale);
    Put(emitter.sizeScale);
    Put(emitter.alphaTest);
    Put(emitter.spare.x);
    Put(emitter.spare.y);
}

void PutStyle(ParticleStyleGpu style) {
    Put(style.flags);
    Put(style.columns);
    Put(style.cellShift);
    Put(style.cells);
    Put(style.cellSize);
    Put(style.sizeVariation);
    Put(style.spin);
    Put(style.spinRate);
    Put(style.twinkleRate);
    Put(style.twinkleOn);
    Put(style.twinkleBase);
    Put(style.twinkleSpan);
    Put(style.tailLength);
    Put(style.lifeVariation);
    Put(style.midTime);
    Put(style.tailKeys);
    Put(style.colorKeys);
    Put(style.alphaKeys);
    Put(style.sizeKeys);
    Put(style.headKeys);
}

[numthreads(1, 1, 1)]
void ReadTables() {
    const InstanceGpu instance = GetInstance(g_push.instance);
    PutView(GetView());
    PutShadow(GetShadow(g_push.shadow));
    PutLight(GetLight(g_push.light));
    PutLocalLight(GetLocalLight(g_push.local));
    PutObject(GetObject(instance.object));
    PutInstance(instance);
    PutMaterial(GetMaterial(instance.material));
    Put(GetParameter(instance.parameters));
    Put(GetBoneRow(g_push.boneRow));
    const ParticleEmitterGpu emitter = GetParticleEmitter(g_push.emitter);
    PutParticle(GetParticle(g_push.particle));
    PutEmitter(emitter);
    PutStyle(GetParticleStyle(emitter.style));
    Put(GetImageSlot(g_push.textureWord));
    Put(GetSamplerSlot(g_push.textureWord));
    Put(GetTextureSlots(g_push.textureWord));
}
