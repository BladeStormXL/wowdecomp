#include <utility>
#include "engine/graphics/device/shader-translator/Fixed.h"
#include "Shaders/FixedPs.h"
#include "Shaders/FixedVs.h"

namespace GxVk {

namespace {
    // --- Encoding: one function per word of the key

    uint32_t Flag(bool on, uint32_t flag) {
        return on ? flag : 0;
    }

    uint32_t Operation(uint32_t op, uint32_t arg1, uint32_t arg2, uint32_t arg0) {
        return (op & GXVK_FIXED_OP_MASK) | ((arg1 & GXVK_FIXED_ARG_MASK) << GXVK_FIXED_ARG1_SHIFT) | ((arg2 & GXVK_FIXED_ARG_MASK) << GXVK_FIXED_ARG2_SHIFT) |
               ((arg0 & GXVK_FIXED_ARG_MASK) << GXVK_FIXED_ARG0_SHIFT);
    }

    uint32_t PixelWord(const FixedDesc& desc) {
        uint32_t word = Flag(desc.fog, GXVK_FIXED_FOG) | Flag(desc.specularAdd, GXVK_FIXED_SPECULAR_ADD) | Flag(desc.pointSprite, GXVK_FIXED_POINT_SPRITE);

        if (desc.alphaTest) {
            // An unknown function keeps every pixel.
            const uint32_t func = desc.alphaFunc <= GXVK_COMPARE_ALWAYS ? desc.alphaFunc : GXVK_COMPARE_ALWAYS;
            word |= GXVK_FIXED_ALPHA_TEST | (func << GXVK_FIXED_ALPHA_FUNC_SHIFT) | ((desc.alphaRef & 0xFF) << GXVK_FIXED_ALPHA_REF_SHIFT);
        }

        return word;
    }

    uint32_t VertexWord(const FixedDesc& desc) {
        uint32_t word = Flag(desc.lighting, GXVK_FIXED_LIGHTING) | Flag(desc.specular, GXVK_FIXED_SPECULAR) |
                        Flag(desc.localViewer, GXVK_FIXED_LOCAL_VIEWER) | Flag(desc.normalizeNormals, GXVK_FIXED_NORMALIZE) |
                        Flag(desc.rangeFog, GXVK_FIXED_RANGE_FOG) | Flag(desc.hasNormal, GXVK_FIXED_HAS_NORMAL) |
                        Flag(desc.hasColor0, GXVK_FIXED_HAS_COLOR0) | Flag(desc.hasColor1, GXVK_FIXED_HAS_COLOR1);
        word |= (desc.diffuseSource & 3) << GXVK_FIXED_DIFFUSE_SOURCE_SHIFT;
        word |= (desc.ambientSource & 3) << GXVK_FIXED_AMBIENT_SOURCE_SHIFT;
        word |= (desc.specularSource & 3) << GXVK_FIXED_SPECULAR_SOURCE_SHIFT;
        word |= (desc.emissiveSource & 3) << GXVK_FIXED_EMISSIVE_SOURCE_SHIFT;
        word |= (desc.fogVertexMode & 3) << GXVK_FIXED_FOG_MODE_SHIFT;
        word |= (desc.clipPlanes & 0x3F) << GXVK_FIXED_CLIP_SHIFT;

        for (uint32_t i = 0; i < GXVK_FIXED_LIGHTS; i++) {
            word |= (desc.lights[i] & 3) << (GXVK_FIXED_LIGHT_SHIFT + 2 * i);
        }

        return word;
    }

    uint32_t InputWord(const FixedDesc& desc) {
        uint32_t word = (desc.texcoordSets & 0xFF) | Flag(desc.pointScale, GXVK_FIXED_POINT_SCALE);

        for (uint32_t t = 0; t < GXVK_FIXED_TEXCOORD_SETS; t++) {
            const uint32_t components = desc.texcoordComponents[t] >= 1 && desc.texcoordComponents[t] <= 4 ? desc.texcoordComponents[t] : 4;
            word |= (components - 1) << (GXVK_FIXED_TEXCOORD_COUNT_SHIFT + 2 * t);
        }

        return word;
    }

    uint32_t StageColorWord(const FixedStage& stage) {
        return Operation(stage.colorOp, stage.colorArg1, stage.colorArg2, stage.colorArg0) | Flag(stage.resultTemp, GXVK_FIXED_RESULT_TEMP) |
               ((stage.textureType & 3) << GXVK_FIXED_TEXTURE_TYPE_SHIFT);
    }

    uint32_t StageAlphaWord(const FixedStage& stage) {
        return Operation(stage.alphaOp, stage.alphaArg1, stage.alphaArg2, stage.alphaArg0) | ((stage.texcoordSet & 7) << GXVK_FIXED_TEXCOORD_SET_SHIFT) |
               ((stage.generation & 7) << GXVK_FIXED_TEXCOORD_GEN_SHIFT) | ((stage.transformCount & 7) << GXVK_FIXED_TRANSFORM_COUNT_SHIFT) |
               Flag(stage.projected, GXVK_FIXED_PROJECTED);
    }

    // --- Checking: what each word may hold

    bool Refuse(std::string* why, std::string reason) {
        if (why) {
            *why = std::move(reason);
        }

        return false;
    }

    std::string Where(uint32_t stage, const char* what) {
        return "stage " + std::to_string(stage) + " " + what;
    }

    bool CheckOperation(uint32_t word, uint32_t stage, const char* which, std::string* why) {
        const uint32_t op = word & GXVK_FIXED_OP_MASK;

        if (op == GXVK_OP_PREMODULATE || op == GXVK_OP_BUMPENVMAP || op == GXVK_OP_BUMPENVMAPLUMINANCE) {
            return Refuse(why, Where(stage, which) + ": operation " + std::to_string(op) + " (premodulate or bump mapping) is not described");
        }

        if (op > GXVK_OP_LERP) {
            return Refuse(why, Where(stage, which) + ": operation " + std::to_string(op) + " does not exist");
        }

        for (uint32_t shift : { GXVK_FIXED_ARG1_SHIFT, GXVK_FIXED_ARG2_SHIFT, GXVK_FIXED_ARG0_SHIFT }) {
            if (((word >> shift) & 7) == 7) {
                return Refuse(why, Where(stage, which) + ": argument source 7 does not exist");
            }
        }

        return true;
    }

    bool CheckGlobalWords(const uint32_t words[GXVK_FIXED_WORDS], std::string* why) {
        if (words[3] != 0) {
            return Refuse(why, "word 3 is reserved and must be zero");
        }

        if (words[GXVK_FIXED_WORD_PIXEL] >> 15) {
            return Refuse(why, "the pixel word has bits above 14");
        }

        if (words[GXVK_FIXED_WORD_INPUT] >> 25) {
            return Refuse(why, "the input word has bits above 24");
        }

        for (uint32_t shift : { GXVK_FIXED_DIFFUSE_SOURCE_SHIFT, GXVK_FIXED_AMBIENT_SOURCE_SHIFT, GXVK_FIXED_SPECULAR_SOURCE_SHIFT,
                 GXVK_FIXED_EMISSIVE_SOURCE_SHIFT }) {
            if (((words[GXVK_FIXED_WORD_VERTEX] >> shift) & 3) == 3) {
                return Refuse(why, "a material source of 3 does not exist");
            }
        }

        return true;
    }

    bool CheckStage(uint32_t color, uint32_t alpha, uint32_t s, std::string* why) {
        if (!CheckOperation(color, s, "colour", why) || !CheckOperation(alpha, s, "alpha", why)) {
            return false;
        }

        if (color >> 23) {
            return Refuse(why, Where(s, "colour") + ": bits above 22");
        }

        if (((color >> GXVK_FIXED_TEXTURE_TYPE_SHIFT) & 3) == 3) {
            return Refuse(why, Where(s, "colour") + ": texture type 3 does not exist");
        }

        const uint32_t generation = (alpha >> GXVK_FIXED_TEXCOORD_GEN_SHIFT) & 7;

        if (generation == GXVK_FIXED_GEN_SPHEREMAP) {
            return Refuse(why, Where(s, "alpha") + ": the generated sphere map is not described");
        }

        if (generation > GXVK_FIXED_GEN_SPHEREMAP) {
            return Refuse(why, Where(s, "alpha") + ": texture coordinate generation " + std::to_string(generation) + " does not exist");
        }

        if (((alpha >> GXVK_FIXED_TRANSFORM_COUNT_SHIFT) & 7) > 4) {
            return Refuse(why, Where(s, "alpha") + ": a transform count above 4");
        }

        if (alpha >> 30) {
            return Refuse(why, Where(s, "alpha") + ": bits above 29");
        }

        return true;
    }
}

void EncodeFixed(const FixedDesc& desc, uint32_t words[GXVK_FIXED_WORDS]) {
    words[GXVK_FIXED_WORD_PIXEL] = PixelWord(desc);
    words[GXVK_FIXED_WORD_VERTEX] = VertexWord(desc);
    words[GXVK_FIXED_WORD_INPUT] = InputWord(desc);
    words[3] = 0;

    for (uint32_t s = 0; s < GXVK_FIXED_STAGES; s++) {
        words[GXVK_FIXED_WORD_STAGE0 + 2 * s] = StageColorWord(desc.stages[s]);
        words[GXVK_FIXED_WORD_STAGE0 + 2 * s + 1] = StageAlphaWord(desc.stages[s]);
    }
}

bool CheckFixed(const uint32_t words[GXVK_FIXED_WORDS], std::string* why) {
    if (!CheckGlobalWords(words, why)) {
        return false;
    }

    // The halves stop at the first disabled colour operation: what follows it is never read.
    for (uint32_t s = 0; s < GXVK_FIXED_STAGES; s++) {
        const uint32_t color = words[GXVK_FIXED_WORD_STAGE0 + 2 * s];

        if ((color & GXVK_FIXED_OP_MASK) <= GXVK_OP_DISABLE) {
            break;
        }

        if (!CheckStage(color, words[GXVK_FIXED_WORD_STAGE0 + 2 * s + 1], s, why)) {
            return false;
        }
    }

    return true;
}

void FixedSpecialization(const uint32_t words[GXVK_FIXED_WORDS], uint32_t constants[GXVK_FIXED_SPEC_COUNT]) {
    constants[GXVK_FIXED_SPEC_SPECIALIZED] = 1;

    for (uint32_t i = 0; i < GXVK_FIXED_WORDS; i++) {
        constants[GXVK_FIXED_SPEC_WORD0 + i] = words[i];
    }
}

std::span<const uint32_t> FixedVertexProgram() {
    return Shaders::FixedVs;
}

std::span<const uint32_t> FixedPixelProgram() {
    return Shaders::FixedPs;
}

} // namespace GxVk
