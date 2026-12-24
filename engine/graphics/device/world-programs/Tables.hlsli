// The records of a draw, for the programs that read them. The program declares g_push before it includes this: a WorldPush, or
// for a test a structure that starts as it does.
//
// The root is always read whole, then a table through the copy. A pointer read as a member of what another pointer names would be
// loaded with the alignment of what it points to, which is more than its place in the root has.

#include "engine/graphics/device/shader-translator/Interface.h"
#include "engine/graphics/device/world-programs/Records.h"

[[vk::binding(0, 0)]] Texture2D g_images[];
[[vk::binding(1, 0)]] SamplerState g_samplers[];
[[vk::binding(1, 0)]] SamplerComparisonState g_comparisonSamplers[];

TablesGpu GetTables() {
    return g_push.tables.Get();
}

ViewGpu GetView() {
    const TablesGpu tables = GetTables();
    return tables.views.Get().at[g_push.view];
}

ShadowGpu GetShadow(uint number) {
    const TablesGpu tables = GetTables();
    return tables.shadows.Get().at[number];
}

LightGpu GetLight(uint number) {
    const TablesGpu tables = GetTables();
    return tables.lights.Get().at[number];
}

LocalLightGpu GetLocalLight(uint number) {
    const TablesGpu tables = GetTables();
    return tables.locals.Get().at[number];
}

ObjectGpu GetObject(uint number) {
    const TablesGpu tables = GetTables();
    return tables.objects.Get().at[number];
}

/// SV_InstanceID counts from the draw's firstInstance.
InstanceGpu GetInstance(uint instanceId) {
    const TablesGpu tables = GetTables();
    return tables.instances.Get().at[instanceId];
}

MaterialGpu GetMaterial(uint number) {
    const TablesGpu tables = GetTables();
    return tables.materials.Get().at[number];
}

float4 GetParameter(uint row) {
    const TablesGpu tables = GetTables();
    return tables.parameters.Get().at[row];
}

float4 GetBoneRow(uint row) {
    const TablesGpu tables = GetTables();
    return tables.boneRows.Get().at[row];
}

/// The matrix of a bone, by its number in the table.
float3x4 GetBone(uint number) {
    const TablesGpu tables = GetTables();
    const uint row = number * GXVK_BONE_ROWS;
    return float3x4(tables.boneRows.Get().at[row], tables.boneRows.Get().at[row + 1], tables.boneRows.Get().at[row + 2]);
}

ParticleGpu GetParticle(uint number) {
    const TablesGpu tables = GetTables();
    return tables.particles.Get().at[number];
}

ParticleEmitterGpu GetParticleEmitter(uint number) {
    const TablesGpu tables = GetTables();
    return tables.emitters.Get().at[number];
}

uint4 GetStyleRow(uint row) {
    const TablesGpu tables = GetTables();
    return tables.styles.Get().at[row].words;
}

/// ObjectGpu::color, each from 0 to 1.
float4 UnpackColor(uint color) {
    return float4(uint4(color, color >> 8, color >> 16, color >> 24) & 0xFF) / 255.0;
}

uint PackColor(float4 color) {
    const uint4 channels = uint4(round(saturate(color) * 255.0));
    return channels.x | channels.y << 8 | channels.z << 16 | channels.w << 24;
}

uint GetImageSlot(uint textureWord) {
    const TablesGpu tables = GetTables();
    return tables.textures.Get().at[textureWord & GXVK_TEXTURE_NUMBER_MASK];
}

uint GetSamplerSlot(uint textureWord) {
    return g_push.tables.Get().samplers[(textureWord >> GXVK_TEXTURE_SAMPLER_SHIFT) & GXVK_TEXTURE_SAMPLER_MASK];
}

/// The slots of a texture's image and of its sampler, packed as those of a stage (Interface.h). They are the same for a whole
/// triangle: the vertex program finds them, and the pixels do not go through the tables one by one.
/// @param missing  the image for a texture without one, or for no texture: white, or GXVK_BLACK_SLOT
uint GetTextureSlots(uint textureWord, uint missing = 0) {
    const uint image = GetImageSlot(textureWord);
    // What stands for a missing one is a color, which the hardware must not compare.
    const uint word = image ? textureWord : 0;
    const bool compared = (word >> GXVK_TEXTURE_SAMPLER_SHIFT) & GXVK_SAMPLER_COMPARE;
    return (image ? image : missing) | GetSamplerSlot(word) << GXVK_STAGE_SAMPLER_SHIFT | (compared ? GXVK_STAGE_COMPARE : 0);
}

uint ImageOf(uint slots) {
    return slots & ((1u << GXVK_STAGE_SAMPLER_SHIFT) - 1);
}

uint SamplerOf(uint slots) {
    return (slots & ~GXVK_STAGE_COMPARE) >> GXVK_STAGE_SAMPLER_SHIFT;
}

/// The instances of one draw may have different materials, so the slots may differ within it. NonUniformResourceIndex has to be
/// written in the index itself: through a variable the compiler loses it.
float4 SampleSlots(uint slots, float2 coordinates) {
    return g_images[NonUniformResourceIndex(ImageOf(slots))].Sample(g_samplers[NonUniformResourceIndex(SamplerOf(slots))], coordinates);
}
