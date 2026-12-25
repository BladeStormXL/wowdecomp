#pragma once

#include <cstdint>
#include "engine/graphics/device/modern-programs/Model.h"

/** What draws a batch of a stock file with the programs of the newer files. */
enum class StockShaderAnswer : uint8_t {
    /// A shader of the newer files.
    Drawn,
    /// The number 0x8000, which marks a batch that another one draws with its own. Nothing is drawn for it.
    Merged,
    /// A way to combine that no newer shader has: one texture that is a decal, added, doubled or faded; two where the second is
    /// added whole on a batch that is not opaque, or that go by Add_Mod or Mod2x_Mod2x. Or a number past those of the stock files.
    NoProgram,
};

/// In place of a number, for a batch that nothing draws: no file has them, and ModernPrograms::ChooseModelPrograms refuses them.
constexpr uint16_t SHADER_OF_MERGED = 0xFFFE;
constexpr uint16_t SHADER_OF_NO_PROGRAM = 0xFFFF;

/**
 * The number a newer file would have for a batch of a stock one. The two number their shaders alike but do not mean the same by them:
 * a stock number is made from a blend, a combiner for each texture and its coordinates.
 *
 * @param effect      ModelBatch::effect, with ModelBatch::F_STOCK_EFFECT
 * @param textures    how many the batch has, 1 or more
 * @param[out] newer  SHADER_OF_MERGED or SHADER_OF_NO_PROGRAM where nothing draws it
 */
StockShaderAnswer FindNewerShader(uint16_t effect, uint32_t textures, ModernPrograms::ModelBlend blend, uint16_t& newer);

/// Whether a number is one of the two that stand for a batch nothing draws.
constexpr bool IsRefusedShader(uint16_t shader) {
    return shader >= SHADER_OF_MERGED;
}
