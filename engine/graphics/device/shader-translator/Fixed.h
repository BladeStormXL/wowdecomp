#ifndef ENGINE_SOURCE_GX_VULKAN_TRANSLATOR_FIXED_H
#define ENGINE_SOURCE_GX_VULKAN_TRANSLATOR_FIXED_H

// The fixed function pipeline: the twelve words of Push::fixedState (the key) and the two blocks of numbers a fixed stage
// reads by device address. Read by C++ and by Fixed.hlsl.
//
// The vertex half and the pixel half of a draw are each a translated program or a fixed one, in any pairing.
//
//   word 0         the pixel word: alpha test, fog, specular add, point sprite. Every pixel half reads its alpha test,
//                  a translated one too.
//   word 1         the vertex word: lighting, material sources, vertex fog, clip planes, the inputs the vertex format
//                  has, the type of each light.
//   word 2         the input word: the texture coordinate sets present and their component counts.
//   word 3         zero in a key. In the push constants it holds the limits of the point size a translated vertex
//                  program gives, in sixteenths of a pixel: the least in the low 16 bits, the greatest above.
//   words 4 + 2s   texture stage s (0 to 3), colour: operation, arguments, destination, type of the texture.
//   words 5 + 2s   texture stage s, alpha: operation, arguments; then the stage's coordinates: set, generation, transform.
//
// All zero is a valid key: no lighting, no fog, no alpha test, no texture; the pixel is the vertex's diffuse colour.
//
// Not described: per pixel fog, vertex blending, positions already transformed, flat shading. CheckFixed refuses the
// operations and the generation the programs do not have, rather than have them drawn wrong.

#include "engine/graphics/device/shader-translator/Interface.h"

#define GXVK_FIXED_WORDS 12
#define GXVK_FIXED_STAGES 4
#define GXVK_FIXED_LIGHTS 4
#define GXVK_FIXED_CLIP_PLANES 6
#define GXVK_FIXED_TEXCOORD_SETS 8

// A pipeline made for one key has it as specialization constants: constant 0 is 1 (the programs then read the constants,
// not the push constants), constants 1 to 12 are the words.
#define GXVK_FIXED_SPEC_SPECIALIZED 0
#define GXVK_FIXED_SPEC_WORD0 1
#define GXVK_FIXED_SPEC_COUNT 13

#define GXVK_FIXED_WORD_PIXEL 0
#define GXVK_FIXED_WORD_VERTEX 1
#define GXVK_FIXED_WORD_INPUT 2
#define GXVK_FIXED_WORD_POINT_LIMITS 3
#define GXVK_FIXED_WORD_STAGE0 4 // stage s: colour at 4 + 2s, alpha at 5 + 2s

// --- Word 0, the pixel word
#define GXVK_FIXED_ALPHA_TEST 0x1u
#define GXVK_FIXED_ALPHA_FUNC_SHIFT 1 // 3 bits, GXVK_COMPARE_*
#define GXVK_FIXED_ALPHA_REF_SHIFT 4 // 8 bits
// The colour is blended towards the fog colour by the x of the FOG varying.
#define GXVK_FIXED_FOG 0x1000u
// The rgb of COLOR1 is added after the last stage.
#define GXVK_FIXED_SPECULAR_ADD 0x2000u
// Every stage samples at the point's own coordinate.
#define GXVK_FIXED_POINT_SPRITE 0x4000u

// --- Word 1, the vertex word
#define GXVK_FIXED_LIGHTING 0x1u
#define GXVK_FIXED_SPECULAR 0x2u
#define GXVK_FIXED_LOCAL_VIEWER 0x4u
#define GXVK_FIXED_NORMALIZE 0x8u
// GXVK_FIXED_SOURCE_*, 2 bits each.
#define GXVK_FIXED_DIFFUSE_SOURCE_SHIFT 4
#define GXVK_FIXED_AMBIENT_SOURCE_SHIFT 6
#define GXVK_FIXED_SPECULAR_SOURCE_SHIFT 8
#define GXVK_FIXED_EMISSIVE_SOURCE_SHIFT 10
#define GXVK_FIXED_FOG_MODE_SHIFT 12 // 2 bits, GXVK_FOG_*
#define GXVK_FIXED_RANGE_FOG 0x4000u // by the distance to the eye, not by its depth
#define GXVK_FIXED_CLIP_SHIFT 15 // a bit for each of the 6 planes, which are in world space
#define GXVK_FIXED_HAS_NORMAL 0x200000u
#define GXVK_FIXED_HAS_COLOR0 0x400000u
#define GXVK_FIXED_HAS_COLOR1 0x800000u
#define GXVK_FIXED_LIGHT_SHIFT 24 // light i: GXVK_FIXED_LIGHT_*, 2 bits at 24 + 2i

#define GXVK_FIXED_SOURCE_MATERIAL 0u
#define GXVK_FIXED_SOURCE_COLOR0 1u
#define GXVK_FIXED_SOURCE_COLOR1 2u

#define GXVK_FIXED_LIGHT_OFF 0u
#define GXVK_FIXED_LIGHT_POINT 1u
#define GXVK_FIXED_LIGHT_SPOT 2u
#define GXVK_FIXED_LIGHT_DIRECTIONAL 3u

// --- Word 2, the input word: bit t for texture coordinate set t, its component count minus 1 at bits 8 + 2t
#define GXVK_FIXED_TEXCOORD_COUNT_SHIFT 8
// The point size shrinks with the distance to the eye.
#define GXVK_FIXED_POINT_SCALE 0x1000000u

// --- Words 4 + 2s and 5 + 2s, a texture stage
// Both start with the operation (GXVK_OP_*, 0 is read as disabled) and its three arguments (GXVK_ARG_*), 5 bits each.
#define GXVK_FIXED_OP_MASK 0x1Fu
#define GXVK_FIXED_ARG1_SHIFT 5
#define GXVK_FIXED_ARG2_SHIFT 10
#define GXVK_FIXED_ARG0_SHIFT 15
#define GXVK_FIXED_ARG_MASK 0x1Fu
// The colour word: the result goes to TEMP rather than CURRENT; the type of the stage's texture, 2 bits.
#define GXVK_FIXED_RESULT_TEMP 0x100000u
#define GXVK_FIXED_TEXTURE_TYPE_SHIFT 21
// The alpha word: the coordinate set and the generation, 3 bits each; the components the stage's matrix gives (0 for no
// matrix, else 1 to 4), and whether the last of them divides the others.
#define GXVK_FIXED_TEXCOORD_SET_SHIFT 20
#define GXVK_FIXED_TEXCOORD_GEN_SHIFT 23
#define GXVK_FIXED_TRANSFORM_COUNT_SHIFT 26
#define GXVK_FIXED_PROJECTED 0x20000000u

#define GXVK_FIXED_TEXTURE_2D 0u
#define GXVK_FIXED_TEXTURE_CUBE 1u
#define GXVK_FIXED_TEXTURE_3D 2u

// Where a stage's coordinate comes from: the vertex, else a vector in camera space.
#define GXVK_FIXED_GEN_PASSTHRU 0u
#define GXVK_FIXED_GEN_NORMAL 1u
#define GXVK_FIXED_GEN_POSITION 2u
#define GXVK_FIXED_GEN_REFLECTION 3u
#define GXVK_FIXED_GEN_SPHEREMAP 4u // CheckFixed refuses it

// What a stage does with its arguments.
#define GXVK_OP_DISABLE 1u
#define GXVK_OP_SELECTARG1 2u
#define GXVK_OP_SELECTARG2 3u
#define GXVK_OP_MODULATE 4u
#define GXVK_OP_MODULATE2X 5u
#define GXVK_OP_MODULATE4X 6u
#define GXVK_OP_ADD 7u
#define GXVK_OP_ADDSIGNED 8u
#define GXVK_OP_ADDSIGNED2X 9u
#define GXVK_OP_SUBTRACT 10u
#define GXVK_OP_ADDSMOOTH 11u
#define GXVK_OP_BLENDDIFFUSEALPHA 12u
#define GXVK_OP_BLENDTEXTUREALPHA 13u
#define GXVK_OP_BLENDFACTORALPHA 14u
#define GXVK_OP_BLENDTEXTUREALPHAPM 15u
#define GXVK_OP_BLENDCURRENTALPHA 16u
#define GXVK_OP_PREMODULATE 17u // CheckFixed refuses it
#define GXVK_OP_MODULATEALPHA_ADDCOLOR 18u
#define GXVK_OP_MODULATECOLOR_ADDALPHA 19u
#define GXVK_OP_MODULATEINVALPHA_ADDCOLOR 20u
#define GXVK_OP_MODULATEINVCOLOR_ADDALPHA 21u
#define GXVK_OP_BUMPENVMAP 22u // CheckFixed refuses it
#define GXVK_OP_BUMPENVMAPLUMINANCE 23u // CheckFixed refuses it
#define GXVK_OP_DOTPRODUCT3 24u
#define GXVK_OP_MULTIPLYADD 25u
#define GXVK_OP_LERP 26u

// An argument: a source in 3 bits and two modifiers, or'ed.
#define GXVK_ARG_DIFFUSE 0u
#define GXVK_ARG_CURRENT 1u
#define GXVK_ARG_TEXTURE 2u
#define GXVK_ARG_TFACTOR 3u
#define GXVK_ARG_SPECULAR 4u
#define GXVK_ARG_TEMP 5u
#define GXVK_ARG_CONSTANT 6u
#define GXVK_ARG_COMPLEMENT 0x8u
#define GXVK_ARG_ALPHAREPLICATE 0x10u

// The alpha test's comparison, in the order of VkCompareOp. A value is a mask of the outcomes that pass: 1 less, 2 equal,
// 4 greater.
#define GXVK_COMPARE_NEVER 0u
#define GXVK_COMPARE_LESS 1u
#define GXVK_COMPARE_EQUAL 2u
#define GXVK_COMPARE_LESS_EQUAL 3u
#define GXVK_COMPARE_GREATER 4u
#define GXVK_COMPARE_NOT_EQUAL 5u
#define GXVK_COMPARE_GREATER_EQUAL 6u
#define GXVK_COMPARE_ALWAYS 7u

#define GXVK_FOG_NONE 0u
#define GXVK_FOG_EXP 1u
#define GXVK_FOG_EXP2 2u
#define GXVK_FOG_LINEAR 3u

// --- FixedVertex, byte offsets
// A matrix is 16 floats, row-major, with the row vector on its left: p' = p * M, the translation in the last row. The
// lights and the clip planes are in world space; lighting is done in camera space.
#define GXVK_FV_WORLD 0
#define GXVK_FV_VIEW 64
#define GXVK_FV_PROJECTION 128
#define GXVK_FV_TEXTURE 192 // stages 0 to 3, 64 bytes each
#define GXVK_FV_DIFFUSE 448 // the material, rgba each
#define GXVK_FV_AMBIENT 464
#define GXVK_FV_SPECULAR 480
#define GXVK_FV_EMISSIVE 496
#define GXVK_FV_POWER 512 // x: the material's specular exponent
#define GXVK_FV_GLOBAL_AMBIENT 528
#define GXVK_FV_FOG 544 // start, end, density, 0
#define GXVK_FV_POINT 560 // size, minimum, maximum, viewport height in pixels
#define GXVK_FV_POINT_SCALE 576 // the constant, linear and quadratic terms, 0
#define GXVK_FV_CLIP_PLANES 592 // 6 planes (a, b, c, d): a*x + b*y + c*z + d >= 0 is kept
#define GXVK_FV_LIGHTS 688 // 4 lights, GXVK_FV_LIGHT_BYTES each
#define GXVK_FV_BYTES 1136

// One light, offsets within it.
#define GXVK_FL_DIFFUSE 0
#define GXVK_FL_SPECULAR 16
#define GXVK_FL_AMBIENT 32
#define GXVK_FL_POSITION 48 // xyz
#define GXVK_FL_DIRECTION 64 // xyz, where the light shines to
#define GXVK_FL_ATTENUATION 80 // the constant, linear and quadratic terms, the range
#define GXVK_FL_SPOT 96 // falloff, cosine of half the inner angle, cosine of half the outer angle, 0
#define GXVK_FV_LIGHT_BYTES 112

// --- FixedPixel, byte offsets
#define GXVK_FP_TFACTOR 0
#define GXVK_FP_FOG_COLOR 16
#define GXVK_FP_CONSTANT 32 // stages 0 to 3, rgba each
#define GXVK_FP_BYTES 96

#ifdef __cplusplus

#include <cstddef>
#include <span>
#include <string>

namespace GxVk {

struct Float4 {
    float x;
    float y;
    float z;
    float w;
};

struct FixedMatrix {
    float m[16];
};

struct FixedLight {
    Float4 diffuse;
    Float4 specular;
    Float4 ambient;
    Float4 position;
    Float4 direction;
    Float4 attenuation;
    Float4 spot;
};

/**
 * What FixedVs reads at Push::vertexRegisters, aligned to 16 bytes.
 */
struct FixedVertex {
    FixedMatrix world;
    FixedMatrix view;
    FixedMatrix projection;
    FixedMatrix texture[GXVK_FIXED_STAGES];
    Float4 diffuse;
    Float4 ambient;
    Float4 specular;
    Float4 emissive;
    Float4 power;
    Float4 globalAmbient;
    Float4 fog;
    Float4 point;
    Float4 pointScale;
    Float4 clipPlanes[GXVK_FIXED_CLIP_PLANES];
    FixedLight lights[GXVK_FIXED_LIGHTS];
};

/**
 * What FixedPs reads at Push::pixelRegisters, aligned to 16 bytes.
 */
struct FixedPixel {
    Float4 textureFactor;
    Float4 fogColor;
    Float4 constants[GXVK_FIXED_STAGES];
};

static_assert(sizeof(FixedLight) == GXVK_FV_LIGHT_BYTES);
static_assert(offsetof(FixedLight, direction) == GXVK_FL_DIRECTION);
static_assert(offsetof(FixedLight, attenuation) == GXVK_FL_ATTENUATION);
static_assert(offsetof(FixedLight, spot) == GXVK_FL_SPOT);
static_assert(offsetof(FixedVertex, texture) == GXVK_FV_TEXTURE);
static_assert(offsetof(FixedVertex, diffuse) == GXVK_FV_DIFFUSE);
static_assert(offsetof(FixedVertex, power) == GXVK_FV_POWER);
static_assert(offsetof(FixedVertex, fog) == GXVK_FV_FOG);
static_assert(offsetof(FixedVertex, pointScale) == GXVK_FV_POINT_SCALE);
static_assert(offsetof(FixedVertex, clipPlanes) == GXVK_FV_CLIP_PLANES);
static_assert(offsetof(FixedVertex, lights) == GXVK_FV_LIGHTS);
static_assert(sizeof(FixedVertex) == GXVK_FV_BYTES);
static_assert(offsetof(FixedPixel, fogColor) == GXVK_FP_FOG_COLOR);
static_assert(offsetof(FixedPixel, constants) == GXVK_FP_CONSTANT);
static_assert(sizeof(FixedPixel) == GXVK_FP_BYTES);
static_assert(offsetof(Push, fixedState) == 80);
static_assert(sizeof(Push::fixedState) == GXVK_FIXED_WORDS * 4);

/**
 * One texture stage. The defaults are a disabled stage.
 */
struct FixedStage {
    uint32_t colorOp = GXVK_OP_DISABLE;
    uint32_t colorArg1 = GXVK_ARG_TEXTURE;
    uint32_t colorArg2 = GXVK_ARG_CURRENT;
    uint32_t colorArg0 = GXVK_ARG_CURRENT;
    uint32_t alphaOp = GXVK_OP_DISABLE;
    uint32_t alphaArg1 = GXVK_ARG_TEXTURE;
    uint32_t alphaArg2 = GXVK_ARG_CURRENT;
    uint32_t alphaArg0 = GXVK_ARG_CURRENT;
    /// The result goes to TEMP rather than CURRENT.
    bool resultTemp = false;
    uint32_t textureType = GXVK_FIXED_TEXTURE_2D;
    uint32_t texcoordSet = 0;
    uint32_t generation = GXVK_FIXED_GEN_PASSTHRU;
    /// The components the stage's matrix gives, 1 to 4; 0 for no matrix.
    uint32_t transformCount = 0;
    /// The last of those components divides the others.
    bool projected = false;
};

/**
 * The fixed function states of one draw.
 */
struct FixedDesc {
    // The pixel word.
    bool alphaTest = false;
    uint32_t alphaFunc = GXVK_COMPARE_ALWAYS;
    uint32_t alphaRef = 0;
    bool fog = false;
    /// The pixel's part of specular lighting: COLOR1 is added after the last stage.
    bool specularAdd = false;
    bool pointSprite = false;

    // The vertex word.
    bool lighting = false;
    /// The vertex's part of specular lighting: the lights give COLOR1.
    bool specular = false;
    bool localViewer = true;
    bool normalizeNormals = false;
    uint32_t diffuseSource = GXVK_FIXED_SOURCE_COLOR0;
    uint32_t ambientSource = GXVK_FIXED_SOURCE_MATERIAL;
    uint32_t specularSource = GXVK_FIXED_SOURCE_COLOR1;
    uint32_t emissiveSource = GXVK_FIXED_SOURCE_MATERIAL;
    uint32_t fogVertexMode = GXVK_FOG_NONE;
    bool rangeFog = false;
    /// The planes enabled, a bit each.
    uint32_t clipPlanes = 0;
    bool hasNormal = false;
    bool hasColor0 = false;
    bool hasColor1 = false;
    uint32_t lights[GXVK_FIXED_LIGHTS] = {};

    // The input word.
    /// The texture coordinate sets the vertex format has, a bit each.
    uint32_t texcoordSets = 0;
    uint32_t texcoordComponents[GXVK_FIXED_TEXCOORD_SETS] = { 2, 2, 2, 2, 2, 2, 2, 2 };
    bool pointScale = false;

    FixedStage stages[GXVK_FIXED_STAGES];
};

/**
 * Writes the key of @p desc. A field out of range is cut to its width; CheckFixed says why a key cannot be drawn.
 */
void EncodeFixed(const FixedDesc& desc, uint32_t words[GXVK_FIXED_WORDS]);

/**
 * @return false for a key the programs do not describe, with the reason in @p why
 */
bool CheckFixed(const uint32_t words[GXVK_FIXED_WORDS], std::string* why);

/**
 * The specialization constants of a pipeline made for @p words alone: the driver folds every branch on the key. A
 * pipeline made without constants serves every key, and reads the draw's from the push constants.
 */
void FixedSpecialization(const uint32_t words[GXVK_FIXED_WORDS], uint32_t constants[GXVK_FIXED_SPEC_COUNT]);

constexpr const char* FIXED_VERTEX_ENTRY = "FixedVs";
constexpr const char* FIXED_PIXEL_ENTRY = "FixedPs";

/**
 * The SPIR-V of the two programs, compiled from Fixed.hlsl with the client. The vertex one writes clip distances: the
 * device needs shaderClipDistance.
 */
std::span<const uint32_t> FixedVertexProgram();
std::span<const uint32_t> FixedPixelProgram();

} // namespace GxVk

#endif

#endif
