#pragma once

// The records our own programs draw the world with, in tables the GPU reads by address. Read by C++ and by HLSL.
//
//   the root (TablesGpu)   where each table is. One a frame.
//   a draw (WorldPush)     the root and the view. The instances it draws start at its firstInstance.
//   an instance            the numbers of an object, a light, a material and its parameters.
//
// Record 0 of every table is zero and belongs to nobody: 0 means "none" wherever a number is stored.
//
// A view and the objects drawn with it are relative to one origin, near what is seen, so that a float is precise enough. The
// programs do not know it: whoever writes the records has subtracted it.
//
// A matrix of three rows multiplies a column vector: the translation is in the w of each row (SetRows, WorldRenderer.h, makes
// one of a C44Matrix). ViewGpu::viewProjection is a C44Matrix as it is in memory: the row vector is on its left.
//
// Every size is a multiple of 16 and no member crosses one, so that both languages place the members alike; a vector is an
// array in C++. The layouts are compared by a test.

// The most a table holds. A pointer in HLSL is to an array of a length known when the program is compiled, and to read past
// it is undefined whatever the size of the buffer: no table grows over these.
#define GXVK_TABLE_RECORDS (1 << 20)
#define GXVK_TABLE_ROWS (1 << 24) // of the tables of plain vectors and numbers

#ifdef __cplusplus

#include <cstdint>

namespace GxVk {

using uint = uint32_t;
using uint2 = uint32_t[2];
using uint4 = uint32_t[4];
using float2 = float[2];
using float3 = float[3];
using float4 = float[4];
using float3x4 = float[12];
using float4x4 = float[16];

/**
 * The address of a table in the GPU's memory: the program sees a pointer to its records.
 */
template<typename Record>
struct GpuPointer {
    uint64_t address = 0;
};

#define GPU_TABLE(record, count, alignment) GpuPointer<record>
#define GPU_RECORD(record, alignment) GpuPointer<record>

#else

template<typename Record, uint count>
struct TableOf {
    Record at[count];
};

#define GPU_TABLE(record, count, alignment) vk::BufferPointer<TableOf<record, count>, alignment>
#define GPU_RECORD(record, alignment) vk::BufferPointer<record, alignment>

#endif

// --- A texture word: the texture's number, 0 for white, and how it is sampled.
#define GXVK_TEXTURE_NUMBER_MASK 0xFFFFFFu
#define GXVK_TEXTURE_SAMPLER_SHIFT 24
#define GXVK_TEXTURE_SAMPLER_MASK 0xFu
#define GXVK_SAMPLER_WRAP_U 0x1u
#define GXVK_SAMPLER_WRAP_V 0x2u
#define GXVK_SAMPLER_COMPARE 0x4u // a depth texture, read through a comparison
#define GXVK_SAMPLER_NUMBERS 0x8u // texels that are not colours: the nearest one, never a mix
#define GXVK_SAMPLER_KINDS 16

// --- ParticleEmitterGpu::flags.
#define GXVK_PARTICLES_LIT 0x1u
#define GXVK_PARTICLES_FOG_SHIFT 1
#define GXVK_PARTICLES_FOG_MASK 0x7u
#define GXVK_PARTICLES_FOG_NONE 0u
#define GXVK_PARTICLES_FOG_LIGHT 1u // the colour of the light setting; the others are what the blend makes invisible
#define GXVK_PARTICLES_FOG_BLACK 2u
#define GXVK_PARTICLES_FOG_WHITE 3u
#define GXVK_PARTICLES_FOG_GRAY 4u
#define GXVK_PARTICLES_ADDS 0x10u // it hides nothing of what is below: read by GXVK_FORMULA_PARTICLES_JOINED alone

// --- ParticleStyleGpu::flags. A particle has a head, a tail or both: a quad each, the head first.
#define GXVK_STYLE_HEAD 0x1u
#define GXVK_STYLE_TAIL 0x2u
#define GXVK_STYLE_ALONG_VELOCITY 0x4u // the head points where the particle comes from
#define GXVK_STYLE_TILTED 0x8u // the head lies in the plane of the emitter, not in that of the picture
#define GXVK_STYLE_SPINS 0x10u
#define GXVK_STYLE_SPINS_BOTH_WAYS 0x20u
#define GXVK_STYLE_YOUNG_TAIL_SHORT 0x40u // no tail is older than its particle
#define GXVK_STYLE_SHORT_CURVES 0x80u
#define GXVK_STYLE_RANDOM_CELL 0x100u
#define GXVK_STYLE_SIZES_APART 0x200u // the width and the height vary each on its own
#define GXVK_STYLE_TWINKLES 0x400u

// The rows a style starts with, those of a twinkle, which follow them, and those of a key of the short curves.
#define GXVK_STYLE_ROWS 6
#define GXVK_TWINKLE_ROWS 32
#define GXVK_SHORT_KEY_ROWS 4

/// A camera, a portrait, or a band of the shadow maps.
struct ViewGpu {
    /// To the clip space, y up.
    float4x4 viewProjection;
    float3x4 toView;
    float3 eye;
    float time;
    /// The grid of the lit fog, for what blends (ScreenFogGrid): its slot, that of its sampler, and the distance of its end, 0 for none.
    uint fogGrid;
    uint fogSampler;
    float fogFarEnd;
    float spare;
};

/// What a surface looks its shadow up in: the map of what moves, then the three bands of what does not.
struct ShadowGpu {
    /// To -1 to 1 across the map, y down, and to the depth the map holds, less by what keeps a surface from shading itself.
    float3x4 toMap[4];
    /// Texture words: depth textures, or ones whose red holds the depth.
    uint maps[4];
    /// A plane, its normal up: from its height to one unit over it, the near map stops giving a shadow. All zero for none.
    /// With GXVK_SHADOW_FITTED, which cuts nothing: the distance along the view up to which each map is read.
    float4 cutoff;
    /// The one the maps were drawn along, of length 1. Not that of the light: the game keeps the shadows from getting too long.
    float3 mapDirection;
    /// Of a texel, a map being 1 wide: the offsets of the filter are made from it.
    float texelSize;
    /// GXVK_SHADOW_*: which maps are read, and how.
    uint rule;
    /// With GXVK_SHADOW_FITTED: how many maps there are, then 8 for a soft edge and 16 for two maps mixed where they meet. With
    /// GXVK_SHADOW_NEAR: 1 for the map of inside that is beside fitted ones, whose toMap[1] gives a place in it from a place in
    /// the first of those.
    uint fitted;
    /// With a soft edge of GXVK_SHADOW_FITTED: the radius of the disc that is read, in yards. The same in every map, so that an
    /// edge is as wide on both sides of where two maps meet.
    float softRadius;
    float spare;
};

/// A light setting: a frame has many.
struct LightGpu {
    float3 sunDirection;
    /// How the light is computed.
    uint rule;
    float3 sunColor;
    /// The number of a ShadowGpu: 0 for a surface that receives no shadow. AddShadow gives 0 too when it has no room, and nothing
    /// can tell the two apart here: the caller checks what it got.
    uint shadow;
    /// From the sky, or from everywhere where the rule knows one.
    float3 ambient;
    /// GXVK_LIGHT_BETWEEN: the number of the light of inside. 0 for none: it is dark there. AddLight gives 0 too when it has no
    /// room, and nothing can tell the two apart here: the caller checks what it got.
    uint inside;
    /// From the horizon and from the ground; the same as the first where the rule knows one.
    float4 ambientBelow[2];
    /// The colour, and the power in w.
    float4 specular;
    /// Of 8 bits for each channel in the end, as the target.
    float3 fogColor;
    float fogDensity;
    /// The fog's factor is distance * fogScale + fogOffset: -1 / (end - start) and end / (end - start).
    float fogScale;
    float fogOffset;
    /// In the table of local lights.
    uint firstLocal;
    uint localCount;
};

/// A point light or a spot.
struct LocalLightGpu {
    float3 position;
    float range;
    float3 color;
    uint kind;
    float3 direction;
    /// The cosines of the inner and the outer angle, 16 bits each.
    uint cone;
    float3 attenuation;
    /// A texture word.
    uint texture;
};

/// A thing placed in the world.
struct ObjectGpu {
    float3x4 toWorld;
    /// Of the placement, the same on every axis: normals are divided by it.
    float scale;
    /// A tint and the opacity, 8 bits each, red in the low ones. All ones change nothing; 0, what a record left empty has, is black
    /// and transparent.
    uint color;
    /// From CGxDevice::PlaceBones: good until the end of the frame, as every number here. A matrix is GXVK_BONE_ROWS rows.
    uint firstBone;
    uint flags;
};

struct InstanceGpu {
    uint object;
    uint light;
    /// In the table the draw's formula reads its materials from.
    uint material;
    /// Where its rows start in the table of parameters; the formula says what they are.
    uint parameters;
};

struct MaterialGpu {
    uint flags;
    /// The alpha a pixel needs, from 0 to 1. GxBlend_Opaque does not test it.
    float alphaTest;
    uint spare;
    /// Texture words.
    uint textures[9];
    float4 colors[3];
};

/// A particle as the game moves it: this is a CParticle2.
struct ParticleGpu {
    float age;
    float3 position;
    float3 velocity;
    /// 16 bits each: how long it lives, signed, in the low ones, and what else varies from one to the next.
    uint seeds;
};

/// What the particles of one emitter share in one frame. Each emitter is an instance of its draw.
struct ParticleEmitterGpu {
    /// From the space of the particles to that of the view.
    float3x4 toView;
    uint firstParticle;
    /// The first row of a ParticleStyleGpu.
    uint style;
    /// In the space of the view too.
    uint light;
    /// GXVK_PARTICLES_*.
    uint flags;
    /// A texture word.
    uint texture;
    /// The axes of a tilted head are those of toView times this.
    float planeScale;
    float life;
    float alphaScale;
    float sizeScale;
    /// The alpha a pixel needs, 0 to 255.
    uint alphaTest;
    uint2 spare;
};

/// What the particles of an emitter look like all along their life: made from the file, and shared by all that look alike. It is
/// the first rows of a style, the others being its curves.
struct ParticleStyleGpu {
    /// GXVK_STYLE_*.
    uint flags;
    /// Of the texture, a power of 2, and its logarithm.
    uint columns;
    uint cellShift;
    uint cells;
    float2 cellSize;
    float2 sizeVariation;
    /// The angle at birth and by the second, each with how much it varies.
    float2 spin;
    float2 spinRate;
    float twinkleRate;
    /// The share of the time a particle shows.
    float twinkleOn;
    float twinkleBase;
    float twinkleSpan;
    float tailLength;
    float lifeVariation;
    /// The age between the two keys of the short curves, a life being 1.
    float midTime;
    /// The keys of a curve: the first one's row in the style, and their count in the high 16 bits. One row a key, its time first.
    /// The short curves are together: their rows start at colorKeys.
    uint tailKeys;
    uint colorKeys;
    uint alphaKeys;
    uint sizeKeys;
    uint headKeys;
};

/// A row of a style: numbers of either kind.
struct ParticleRowGpu {
    uint4 words;
};

/// The root: where the tables are.
struct TablesGpu {
    GPU_TABLE(ViewGpu, GXVK_TABLE_RECORDS, 16) views;
    GPU_TABLE(ShadowGpu, GXVK_TABLE_RECORDS, 16) shadows;
    GPU_TABLE(LightGpu, GXVK_TABLE_RECORDS, 16) lights;
    GPU_TABLE(LocalLightGpu, GXVK_TABLE_RECORDS, 16) locals;
    GPU_TABLE(ObjectGpu, GXVK_TABLE_RECORDS, 16) objects;
    GPU_TABLE(InstanceGpu, GXVK_TABLE_RECORDS, 16) instances;
    GPU_TABLE(MaterialGpu, GXVK_TABLE_RECORDS, 16) materials;
    GPU_TABLE(float4, GXVK_TABLE_ROWS, 16) parameters;
    /// The slot of each texture, by its number.
    GPU_TABLE(uint, GXVK_TABLE_ROWS, 4) textures;
    GPU_TABLE(float4, GXVK_TABLE_ROWS, 16) boneRows;
    GPU_TABLE(ParticleGpu, GXVK_TABLE_RECORDS, 16) particles;
    GPU_TABLE(ParticleEmitterGpu, GXVK_TABLE_RECORDS, 16) emitters;
    GPU_TABLE(ParticleRowGpu, GXVK_TABLE_ROWS, 16) styles;
    /// Addresses to come. Two numbers each: a 64 bit integer would ask the card for more than a pointer does.
    uint2 spare[3];
    /// The slot of each kind of sampler.
    uint samplers[GXVK_SAMPLER_KINDS];
};

/// The push constants of a draw, in the range every program shares.
struct WorldPush {
    GPU_RECORD(TablesGpu, 8) tables;
    uint view;
    /// What the draw is for; the formula says.
    uint pass;
    uint spare[28];
};

#ifdef __cplusplus

static_assert(sizeof(ViewGpu) == 144);
static_assert(sizeof(ShadowGpu) == 256);
static_assert(sizeof(LightGpu) == 128);
static_assert(sizeof(LocalLightGpu) == 64);
static_assert(sizeof(ObjectGpu) == 64);
static_assert(sizeof(InstanceGpu) == 16);
static_assert(sizeof(MaterialGpu) == 96);
static_assert(sizeof(ParticleGpu) == 32);
static_assert(sizeof(ParticleEmitterGpu) == 96);
static_assert(sizeof(ParticleStyleGpu) == GXVK_STYLE_ROWS * sizeof(ParticleRowGpu));
static_assert(sizeof(TablesGpu) == 192);
static_assert(sizeof(WorldPush) == 128);

} // namespace GxVk

#endif
