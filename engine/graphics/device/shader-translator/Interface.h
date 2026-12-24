#pragma once

// What a translated program, the fixed function programs and a draw agree on. Read by C++ and by HLSL.
//
// The game pairs any vertex program with any pixel program by meaning (a usage and its index), so the interface is fixed
// by meaning too.

#ifdef __cplusplus
#include <cstdint>
#endif

// Vertex input locations.
#define GXVK_INPUT_POSITION 0
#define GXVK_INPUT_BLENDWEIGHT 1
#define GXVK_INPUT_BLENDINDICES 2
#define GXVK_INPUT_NORMAL 3
#define GXVK_INPUT_COLOR0 4 // and COLOR1 at 5
#define GXVK_INPUT_TANGENT 6
#define GXVK_INPUT_BINORMAL 7
#define GXVK_INPUT_TEXCOORD0 8 // to TEXCOORD7 at 15
#define GXVK_INPUT_LAYERS 12 // in a program of the world, which has no TEXCOORD4
#define GXVK_INPUTS 16

// Varying locations: one vec4 each, all written by every vertex program.
#define GXVK_VARYING_COLOR0 0 // and COLOR1 at 1
#define GXVK_VARYING_TEXCOORD0 2 // to TEXCOORD9 at 11
#define GXVK_VARYING_FOG 12
#define GXVK_VARYINGS 13

// The register file of one stage: c0 to c255. The client sets no i# nor b#: those a program does not define are 0.
#define GXVK_FLOAT_REGISTERS 256
#define GXVK_REGISTER_BYTES 4096
// After the vertex stage's file, for a program translated to clip: its planes in clip space, y up.
#define GXVK_CLIP_PLANES 6
#define GXVK_CLIPPED_REGISTER_BYTES (GXVK_REGISTER_BYTES + 16 * GXVK_CLIP_PLANES)

// A vertex program translated for the bone buffer (TranslateOptions::bones) reads its registers from this one up to the end
// there, not in its file: they are the rows of its model's bones, three a matrix. The file of such a program holds the
// addresses of BonePlaces in the first of them, and what is above the end as always (the shadow matrices, from c224).
#define GXVK_BONE_REGISTER 31
#define GXVK_BONE_REGISTERS_END 224
#define GXVK_BONE_ROWS 3
// The bones a vertex can name: its indices have a byte each.
#define GXVK_BONES 256

#define GXVK_STAGES 16

// In a stage's word: the image's slot in the low 16 bits, the sampler's slot above it, and this bit when the texture is
// a depth texture read through a comparison.
#define GXVK_STAGE_SAMPLER_SHIFT 16
#define GXVK_STAGE_COMPARE 0x80000000u
// The image of a stage without a texture, opaque black, where a pixel program reads it. Slot 0 is a white one.
#define GXVK_BLACK_SLOT 1

#ifdef __cplusplus
namespace GxVk {

/**
 * The push constants of every draw, 128 bytes, visible to both stages.
 */
struct Push {
    /// The device address of each stage's register file; a fixed function stage reads its block there instead.
    uint64_t vertexRegisters;
    uint64_t pixelRegisters;
    uint32_t stages[GXVK_STAGES];
    /// The fixed function key (Fixed.h). Word 0 also holds the alpha test of a translated pixel program, word 3 the
    /// limits of the point size of a translated vertex program.
    uint32_t fixedState[12];
};

static_assert(sizeof(Push) == 128);

/**
 * What c31 of the register file holds for a vertex program that reads the bone buffer.
 */
struct BonePlaces {
    /// The device address of the rows of all bones: a float4 each.
    uint64_t rows;
    /// The device address of the instance table: for each instance, the number of its model's first matrix. A draw's own
    /// start is its firstInstance.
    uint64_t instances;
};

static_assert(sizeof(BonePlaces) == 16);

} // namespace GxVk
#endif
