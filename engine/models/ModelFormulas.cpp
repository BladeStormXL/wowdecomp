#include "engine/models/ModelFormulas.h"
#include "engine/graphics/device/shader-translator/Interface.h"
#include "engine/graphics/device/world-programs/Formulas.h"
#include "engine/models/M2Data.h"
#include "engine/models/data/ModelData.h"

namespace {

struct CombinerFormula {
    uint32_t first;
    uint32_t second;
    uint32_t formula;
};

constexpr CombinerFormula TWO_TEXTURES[] = {
    { M2COMBINER_OPAQUE, M2COMBINER_OPAQUE, GXVK_FORMULA_MODEL_OPAQUE_OPAQUE },
    { M2COMBINER_OPAQUE, M2COMBINER_ADD, GXVK_FORMULA_MODEL_OPAQUE_ADD },
    { M2COMBINER_OPAQUE, M2COMBINER_MOD2X, GXVK_FORMULA_MODEL_OPAQUE_MOD2X },
    { M2COMBINER_OPAQUE, M2COMBINER_MOD2X_NA, GXVK_FORMULA_MODEL_OPAQUE_MOD2X_NA },
    { M2COMBINER_OPAQUE, M2COMBINER_ADD_NA, GXVK_FORMULA_MODEL_OPAQUE_ADD_NA },
    { M2COMBINER_MOD, M2COMBINER_OPAQUE, GXVK_FORMULA_MODEL_MOD_OPAQUE },
    { M2COMBINER_MOD, M2COMBINER_ADD, GXVK_FORMULA_MODEL_MOD_ADD },
    { M2COMBINER_MOD, M2COMBINER_MOD2X, GXVK_FORMULA_MODEL_MOD_MOD2X },
    { M2COMBINER_MOD, M2COMBINER_MOD2X_NA, GXVK_FORMULA_MODEL_MOD_MOD2X_NA },
    { M2COMBINER_MOD, M2COMBINER_ADD_NA, GXVK_FORMULA_MODEL_MOD_ADD_NA },
    { M2COMBINER_ADD, M2COMBINER_MOD, GXVK_FORMULA_MODEL_ADD_MOD },
    { M2COMBINER_MOD2X, M2COMBINER_MOD, GXVK_FORMULA_MODEL_MOD_MOD2X },
    { M2COMBINER_MOD2X, M2COMBINER_MOD2X, GXVK_FORMULA_MODEL_MOD2X_MOD2X },
};

std::optional<uint32_t> FindFormula(const ModelSurface& surface) {
    if (surface.shader & M2Batch::SHADER_ID::SPECIAL) {
        switch (surface.shader) {
            case M2Batch::SHADER_ID::SPECIAL_OPAQUE_MOD2XNA_ALPHA: return GXVK_FORMULA_MODEL_OPAQUE_MOD2X_NA_ALPHA;
            case M2Batch::SHADER_ID::SPECIAL_OPAQUE_ADDALPHA: return GXVK_FORMULA_MODEL_OPAQUE_ADD_ALPHA;
            case M2Batch::SHADER_ID::SPECIAL_OPAQUE_ADDALPHA_ALPHA: return GXVK_FORMULA_MODEL_OPAQUE_ADD_ALPHA_ALPHA;
            default: return std::nullopt;
        }
    }

    const uint32_t first = surface.shader >> 4 & M2COMBINER_OP_MASK;
    const uint32_t second = surface.shader & M2COMBINER_OP_MASK;

    if (surface.textureCount == 1) {
        switch (first) {
            case M2COMBINER_OPAQUE: return GXVK_FORMULA_MODEL_OPAQUE;
            case M2COMBINER_MOD2X: return GXVK_FORMULA_MODEL_MOD2X;
            case M2COMBINER_DECAL:
            case M2COMBINER_ADD:
            case M2COMBINER_FADE: return std::nullopt;
            default: return GXVK_FORMULA_MODEL_MOD;
        }
    }

    for (const CombinerFormula& combiner : TWO_TEXTURES) {
        if (combiner.first == first && combiner.second == second) {
            return combiner.formula;
        }
    }

    switch (first) {
        case M2COMBINER_OPAQUE: return GXVK_FORMULA_MODEL_OPAQUE_MOD;
        case M2COMBINER_MOD: return GXVK_FORMULA_MODEL_MOD_MOD;
        default: return std::nullopt;
    }
}

uint32_t FindFog(const ModelSurface& surface) {
    if (surface.materialFlags & M2Material::FLAGS::UNFOGGED) {
        return GXVK_MODEL_FOG_NONE;
    }

    switch (surface.blend) {
        case M2BLEND_NO_ALPHA_ADD:
        case M2BLEND_ADD: return GXVK_MODEL_FOG_BLACK;
        case M2BLEND_MOD: return GXVK_MODEL_FOG_WHITE;
        case M2BLEND_MOD2X: return GXVK_MODEL_FOG_GRAY;
        default: return GXVK_MODEL_FOG_LIGHT;
    }
}

/// GXVK_MODEL_COORDINATES_* of both textures.
uint32_t FindCoordinates(const ModelSurface& surface) {
    const bool special = surface.shader & M2Batch::SHADER_ID::SPECIAL;
    const bool firstSphere = !special && surface.shader & M2COMBINER_ENVMAP << 4;
    const uint32_t firstMoved = surface.moves[0] ? GXVK_MODEL_COORDINATES_MOVED : 0;

    if (surface.textureCount == 1 && !special) {
        return firstSphere ? GXVK_MODEL_COORDINATES_SPHERE : firstMoved;
    }

    const bool secondSphere = special || surface.shader & M2COMBINER_ENVMAP;
    // After a sphere map, the program of the game reads the second texture with the matrix of the first, which a sphere map has none of.
    const uint32_t second = secondSphere ? GXVK_MODEL_COORDINATES_SPHERE : surface.moves[1] && !firstSphere ? GXVK_MODEL_COORDINATES_MOVED : 0;
    return (firstSphere ? GXVK_MODEL_COORDINATES_SPHERE : firstMoved) | second << GXVK_MODEL_COORDINATES_BITS;
}

/// GXVK_INPUT_* the batch has no use for, a bit each.
uint32_t FindUnread(const ModelSurface& surface, uint32_t formula) {
    // Two textures have two sets of coordinates, unless one of them is a sphere map: the other then has the first set. With one
    // texture, what the number says of a second is nothing.
    const bool two = formula >= GXVK_FORMULA_MODELS_TWO_TEXTURES;
    const uint32_t spheres = two ? M2Batch::SHADER_ID::SPECIAL | M2COMBINER_ENVMAP << 4 | M2COMBINER_ENVMAP : M2COMBINER_ENVMAP << 4;
    const bool second = !(surface.shader & spheres) && (two || surface.secondCoordinates);
    return FindUnreadBones(surface.boneInfluences) | (second ? 0 : 1u << (GXVK_INPUT_TEXCOORD0 + 1));
}

/// The formula for the effect of a newer batch. Of its numbers, few are those of the stock client under another name.
std::optional<uint32_t> FindNewerFormula(const ModelSurface& surface) {
    // The game has no such blend.
    if (surface.blend >= M2BLEND_COUNT) {
        return std::nullopt;
    }

    if (surface.shader & ModelBatch::EFFECT_BY_NUMBER) {
        switch (surface.shader & ~ModelBatch::EFFECT_BY_NUMBER) {
            case 0: return GXVK_FORMULA_MODEL_OPAQUE_MOD2X_NA_ALPHA;
            case 1:
            case 5: return GXVK_FORMULA_MODEL_OPAQUE_ADD_ALPHA;
            case 2: return GXVK_FORMULA_MODEL_OPAQUE_ADD_ALPHA_ALPHA;
            case 32: return GXVK_FORMULA_MODEL_OPAQUE;
            default: return std::nullopt;
        }
    }

    const bool opaque = !(surface.shader >> 4 & ModelBatch::EFFECT_COMBINER_MASK);

    if (surface.textureCount <= 1) {
        return opaque ? GXVK_FORMULA_MODEL_OPAQUE : GXVK_FORMULA_MODEL_MOD;
    }

    switch (surface.shader & ModelBatch::EFFECT_COMBINER_MASK) {
        case M2COMBINER_OPAQUE: return opaque ? GXVK_FORMULA_MODEL_OPAQUE_OPAQUE : GXVK_FORMULA_MODEL_MOD_OPAQUE;
        case M2COMBINER_ADD: return opaque ? GXVK_FORMULA_MODEL_OPAQUE_ADD_ALPHA : GXVK_FORMULA_MODEL_MOD_ADD;
        case M2COMBINER_MOD2X: return opaque ? GXVK_FORMULA_MODEL_OPAQUE_MOD2X : GXVK_FORMULA_MODEL_MOD_MOD2X;
        case M2COMBINER_MOD2X_NA: return opaque ? GXVK_FORMULA_MODEL_OPAQUE_MOD2X_NA : GXVK_FORMULA_MODEL_MOD_MOD2X_NA;
        case M2COMBINER_ADD_NA: return opaque ? GXVK_FORMULA_MODEL_OPAQUE_ADD_ALPHA : GXVK_FORMULA_MODEL_MOD_ADD_NA;
        default: return opaque ? GXVK_FORMULA_MODEL_OPAQUE_MOD : GXVK_FORMULA_MODEL_MOD_MOD;
    }
}

/// What a formula reads of the vertices and of the matrices.
struct Reading {
    uint32_t formula = 0;
    /// GXVK_MODEL_COORDINATES_* of both textures.
    uint32_t coordinates = 0;
    /// GXVK_INPUT_* the batch has no use for, a bit each.
    uint32_t unread = 0;
};

std::optional<Reading> FindReading(const ModelSurface& surface) {
    const std::optional<uint32_t> formula = FindFormula(surface);
    return formula ? std::optional(Reading{ *formula, FindCoordinates(surface), FindUnread(surface, *formula) }) : std::nullopt;
}

/// Each texture has a set of coordinates and a matrix of its own, or a sphere map, which no matrix moves.
std::optional<Reading> FindNewerReading(const ModelSurface& surface) {
    const std::optional<uint32_t> formula = FindNewerFormula(surface);

    if (!formula) {
        return std::nullopt;
    }

    const bool two = *formula >= GXVK_FORMULA_MODELS_TWO_TEXTURES;
    const bool numbered = surface.shader & ModelBatch::EFFECT_BY_NUMBER;
    const bool firstSphere = !numbered && surface.shader & ModelBatch::EFFECT_ENVIRONMENT << 4;
    const bool secondSphere = two && (numbered ? surface.shader != (ModelBatch::EFFECT_BY_NUMBER | 5) : (surface.shader & ModelBatch::EFFECT_ENVIRONMENT) != 0);
    const bool secondSet = !numbered && !firstSphere && !secondSphere && surface.shader & ModelBatch::EFFECT_SECOND_COORDINATES;

    // The second texture is read with the first set, whose matrix is the one of the first texture or of the second: nothing tells which.
    if (two && !secondSphere && !secondSet && (surface.moves[0] || surface.moves[1])) {
        return std::nullopt;
    }

    const uint32_t first = firstSphere ? GXVK_MODEL_COORDINATES_SPHERE : surface.moves[0] ? GXVK_MODEL_COORDINATES_MOVED : 0;
    const uint32_t second = secondSphere ? GXVK_MODEL_COORDINATES_SPHERE : two && secondSet && surface.moves[1] ? GXVK_MODEL_COORDINATES_MOVED : 0;
    return Reading{ *formula, first | second << GXVK_MODEL_COORDINATES_BITS, FindUnreadBones(surface.boneInfluences) | (secondSet ? 0 : 1u << (GXVK_INPUT_TEXCOORD0 + 1)) };
}

} // namespace

uint32_t FindUnreadBones(uint32_t boneInfluences) {
    return boneInfluences > 1 ? 0 : 1u << GXVK_INPUT_BLENDWEIGHT | (boneInfluences ? 0 : 1u << GXVK_INPUT_BLENDINDICES);
}

std::optional<ModelProgram> SetModelMaterial(GxVk::MaterialGpu& record, const ModelSurface& surface) {
    const std::optional<Reading> reading = surface.newer ? FindNewerReading(surface) : FindReading(surface);

    if (!reading) {
        return std::nullopt;
    }

    const bool unlit = surface.materialFlags & M2Material::FLAGS::UNLIT;
    // These take what the blend makes of the picture below, whose light it is. They are in the shadow all the same.
    const bool unlitByBlend = surface.blend == M2BLEND_MOD || surface.blend == M2BLEND_MOD2X;
    record.flags = FindFog(surface) | reading->coordinates << GXVK_MODEL_COORDINATES_SHIFT;
    record.flags |= unlit || unlitByBlend ? GXVK_MODEL_UNLIT : 0;
    record.flags |= unlit || surface.materialFlags & M2Material::FLAGS::NO_SHADOW_RECEIVE ? GXVK_MODEL_SHADOWLESS : 0;
    record.textures[0] = surface.textures[0];
    record.textures[1] = reading->formula >= GXVK_FORMULA_MODELS_TWO_TEXTURES ? surface.textures[1] : 0;
    return ModelProgram{ reading->formula, reading->unread };
}

std::optional<StockEffect> FindStockEffect(const ModelSurface& surface) {
    const std::optional<Reading> reading = FindNewerReading(surface);

    if (!reading) {
        return std::nullopt;
    }

    const bool firstSphere = reading->coordinates & GXVK_MODEL_COORDINATES_SPHERE;
    const bool secondSphere = reading->coordinates >> GXVK_MODEL_COORDINATES_BITS & GXVK_MODEL_COORDINATES_SPHERE;
    const bool secondSet = !(reading->unread & 1u << (GXVK_INPUT_TEXCOORD0 + 1));

    switch (reading->formula) {
        case GXVK_FORMULA_MODEL_OPAQUE_MOD2X_NA_ALPHA: return StockEffect{ M2Batch::SHADER_ID::SPECIAL_OPAQUE_MOD2XNA_ALPHA, 2 };
        case GXVK_FORMULA_MODEL_OPAQUE_ADD_ALPHA: return secondSphere && !firstSphere ? std::optional(StockEffect{ M2Batch::SHADER_ID::SPECIAL_OPAQUE_ADDALPHA, 2 }) : std::nullopt;
        case GXVK_FORMULA_MODEL_OPAQUE_ADD_ALPHA_ALPHA: return StockEffect{ M2Batch::SHADER_ID::SPECIAL_OPAQUE_ADDALPHA_ALPHA, 2 };
        default: break;
    }

    // The combiners that are left have one meaning for both clients, but that the first is a Mod for any number but 0.
    const bool numbered = surface.shader & ModelBatch::EFFECT_BY_NUMBER;
    uint16_t effect = !numbered && surface.shader >> 4 & ModelBatch::EFFECT_COMBINER_MASK ? M2COMBINER_MOD << 4 : M2COMBINER_OPAQUE << 4;
    effect |= firstSphere ? ModelBatch::EFFECT_ENVIRONMENT << 4 : 0;
    effect |= secondSet ? ModelBatch::EFFECT_SECOND_COORDINATES : 0;

    if (reading->formula < GXVK_FORMULA_MODELS_TWO_TEXTURES) {
        return StockEffect{ effect, 1 };
    }

    if (!firstSphere && !secondSphere && !secondSet) {
        return std::nullopt;
    }

    effect |= surface.shader & ModelBatch::EFFECT_COMBINER_MASK;
    effect |= secondSphere ? ModelBatch::EFFECT_ENVIRONMENT : 0;
    return StockEffect{ effect, 2 };
}
