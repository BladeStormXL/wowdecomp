#include "engine/models/ModelStockShaders.h"
#include "engine/models/data/ModelData.h"

namespace {

/// A number without EFFECT_BY_NUMBER: how the first texture is combined, then how the second is.
constexpr uint32_t FIRST_SHIFT = 4;
constexpr uint32_t MIRRORED = ModelBatch::EFFECT_ENVIRONMENT << FIRST_SHIFT | ModelBatch::EFFECT_ENVIRONMENT;

enum Operation : uint32_t {
    OPERATION_OPAQUE = 0,
    OPERATION_MOD = 1,
    OPERATION_DECAL = 2,
    OPERATION_ADD = 3,
    OPERATION_MOD2X = 4,
    OPERATION_FADE = 5,
    OPERATION_MOD2X_KEEP = 6,
    OPERATION_ADD_KEEP = 7,
};

/// Of the shaders by number, how many a stock file has: the first draws nothing, the others are the first ones of the newer files.
constexpr uint32_t STOCK_EFFECTS = 4;

} // namespace

StockShaderAnswer FindNewerShader(uint16_t effect, uint32_t textures, ModernPrograms::ModelBlend blend, uint16_t& newer) {
    if (effect & ModelBatch::EFFECT_BY_NUMBER) {
        const uint32_t number = effect & ~ModelBatch::EFFECT_BY_NUMBER;

        if (number == 0) {
            newer = SHADER_OF_MERGED;
            return StockShaderAnswer::Merged;
        }

        if (number >= STOCK_EFFECTS) {
            newer = SHADER_OF_NO_PROGRAM;
            return StockShaderAnswer::NoProgram;
        }

        newer = static_cast<uint16_t>(ModelBatch::EFFECT_BY_NUMBER | (number - 1));
        return StockShaderAnswer::Drawn;
    }

    const uint32_t first = effect >> FIRST_SHIFT & ModelBatch::EFFECT_COMBINER_MASK;
    const uint32_t second = effect & ModelBatch::EFFECT_COMBINER_MASK;
    const uint32_t mirrored = effect & MIRRORED;
    const auto combine = [&](uint32_t a, uint32_t b, uint32_t set) {
        newer = static_cast<uint16_t>(a << FIRST_SHIFT | b | mirrored | set);
        return StockShaderAnswer::Drawn;
    };
    const auto refuse = [&] {
        newer = SHADER_OF_NO_PROGRAM;
        return StockShaderAnswer::NoProgram;
    };

    if (textures == 1) {
        if (first >= OPERATION_DECAL && first <= OPERATION_FADE) {
            return refuse();
        }

        return combine(first == OPERATION_OPAQUE ? OPERATION_OPAQUE : OPERATION_MOD, 0, effect & ModelBatch::EFFECT_SECOND_COORDINATES);
    }

    // Two textures without a mirror have the first set and the second, whatever the file lists.
    const uint32_t set = mirrored ? 0 : ModelBatch::EFFECT_SECOND_COORDINATES;

    if (first == OPERATION_OPAQUE || first == OPERATION_MOD) {
        const bool added = second == OPERATION_ADD || second == OPERATION_ADD_KEEP;

        if (first == OPERATION_OPAQUE && added) {
            // The newer shader for it adds the second texture times its alpha. The one after a first texture with an alpha adds it
            // whole, and its alpha says nothing on an opaque batch.
            return blend == ModernPrograms::ModelBlend::Opaque ? combine(OPERATION_MOD, second, set) : refuse();
        }

        return combine(first, second, set);
    }

    if ((first == OPERATION_ADD && second == OPERATION_MOD) || (first == OPERATION_MOD2X && second == OPERATION_MOD2X)) {
        return refuse();
    }

    if (first == OPERATION_MOD2X && second == OPERATION_MOD) {
        // Twice the first times the second is twice the product.
        return combine(OPERATION_MOD, OPERATION_MOD2X, set);
    }

    // In 3.3.5 every other pair is drawn as a plain product, without its mirrors.
    newer = OPERATION_MOD << FIRST_SHIFT | OPERATION_MOD | ModelBatch::EFFECT_SECOND_COORDINATES;
    return StockShaderAnswer::Drawn;
}
