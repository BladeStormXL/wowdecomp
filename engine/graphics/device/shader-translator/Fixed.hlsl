// The two programs of the fixed function pipeline, which read the key of Fixed.h:
//
//   FixedVs  writes every varying of Interface.h, so it pairs with a translated pixel program too.
//   FixedPs  reads the varyings of Interface.h, so it pairs with a translated vertex program too.
//
// The same SPIR-V has the key in one of two ways: as specialization constants (FixedSpecialization), for a pipeline made for
// one key, whose branches the driver folds away; else from the push constants, for the pipeline that serves every key. A draw
// pushes its key either way.
//
// Rules where the hardware decided ("inferred" where it was not confirmed against the client):
//   - specular light is added only where N.L > 0. Inferred.
//   - without a local viewer, the direction to the eye is (0, 0, -1) in camera space. Inferred.
//   - the alpha of the lit specular colour is its source's. Inferred.
//   - a light whose attenuation is divided by 0 is not attenuated. Inferred.
//   - fog goes by |z| in camera space, or by the distance to the eye with range fog; without a mode its factor is 1. Inferred.
//   - the reflection vector uses the normal made unit length, whatever the key says. Inferred.
//   - the alpha test compares the alpha rounded to 8 bits. Inferred.
//   - a disabled alpha operation under an enabled colour one keeps the current alpha. Inferred.
//   - a maximum point size of 0 or less sets none. Inferred.
//   - a vertex without COLOR0 is opaque white, without COLOR1 transparent black; a material source that names a colour the
//     vertex lacks takes the material's.
//
// A pipeline binds every input FixedVs reads; one the vertex format lacks may point at any buffer, since the key says so and
// it is not read.

#include "engine/graphics/device/shader-translator/Fixed.h"

// Push of Interface.h.
struct PushConstants {
    uint64_t vertexRegisters;
    uint64_t pixelRegisters;
    uint stages[GXVK_STAGES];
    uint fixedState[GXVK_FIXED_WORDS];
};

[[vk::push_constant]] PushConstants g_push;
[[vk::binding(0, 0)]] Texture2D g_images2d[];
[[vk::binding(0, 0)]] TextureCube g_imagesCube[];
[[vk::binding(0, 0)]] Texture3D g_images3d[];
[[vk::binding(1, 0)]] SamplerState g_samplers[];

// --- The key

[[vk::constant_id(GXVK_FIXED_SPEC_SPECIALIZED)]] const bool kSpecialized = false;
[[vk::constant_id(GXVK_FIXED_SPEC_WORD0 + 0)]] const uint kWord0 = 0;
[[vk::constant_id(GXVK_FIXED_SPEC_WORD0 + 1)]] const uint kWord1 = 0;
[[vk::constant_id(GXVK_FIXED_SPEC_WORD0 + 2)]] const uint kWord2 = 0;
[[vk::constant_id(GXVK_FIXED_SPEC_WORD0 + 3)]] const uint kWord3 = 0;
[[vk::constant_id(GXVK_FIXED_SPEC_WORD0 + 4)]] const uint kWord4 = 0;
[[vk::constant_id(GXVK_FIXED_SPEC_WORD0 + 5)]] const uint kWord5 = 0;
[[vk::constant_id(GXVK_FIXED_SPEC_WORD0 + 6)]] const uint kWord6 = 0;
[[vk::constant_id(GXVK_FIXED_SPEC_WORD0 + 7)]] const uint kWord7 = 0;
[[vk::constant_id(GXVK_FIXED_SPEC_WORD0 + 8)]] const uint kWord8 = 0;
[[vk::constant_id(GXVK_FIXED_SPEC_WORD0 + 9)]] const uint kWord9 = 0;
[[vk::constant_id(GXVK_FIXED_SPEC_WORD0 + 10)]] const uint kWord10 = 0;
[[vk::constant_id(GXVK_FIXED_SPEC_WORD0 + 11)]] const uint kWord11 = 0;

// Every call passes a word index known when the shader is compiled (the stage loops are unrolled), so
// this selection folds to one constant or one push constant load.
uint KeyWord(uint i) {
    if (!kSpecialized) {
        return g_push.fixedState[i];
    }

    const uint words[GXVK_FIXED_WORDS] = { kWord0, kWord1, kWord2, kWord3, kWord4, kWord5, kWord6, kWord7, kWord8, kWord9, kWord10, kWord11 };
    return words[i];
}

uint Field(uint word, uint shift, uint mask) {
    return (word >> shift) & mask;
}

bool Has(uint word, uint flag) {
    return (word & flag) != 0;
}

uint StageColorWord(uint s) {
    return KeyWord(GXVK_FIXED_WORD_STAGE0 + 2 * s);
}

uint StageAlphaWord(uint s) {
    return KeyWord(GXVK_FIXED_WORD_STAGE0 + 2 * s + 1);
}

// --- The blocks, read by device address

float4 Load4(uint64_t base, uint offset) {
    return vk::RawBufferLoad<float4>(base + offset, 16);
}

float4x4 LoadMatrix(uint64_t base, uint offset) {
    return float4x4(Load4(base, offset), Load4(base, offset + 16), Load4(base, offset + 32), Load4(base, offset + 48));
}

#include "engine/graphics/device/shader-translator/FixedVertex.hlsli"
#include "engine/graphics/device/shader-translator/FixedPixel.hlsli"
