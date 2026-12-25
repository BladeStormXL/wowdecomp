#pragma once

#include <cstdint>
#include <optional>
#include "engine/graphics/device/world-programs/Records.h"
#include "engine/models/Types.h"

/**
 * What a batch of a model asks of the program that draws it.
 */
struct ModelSurface {
    /// M2Batch::m_shader and m_textureCount, as CM2Shared leaves them: its special numbers stand for two textures. As in
    /// CM2Shared::GetEffect a count of 0 does too, both of them missing. Those of a newer batch are ModelBatch::effect and stageCount.
    uint16_t shader = 0;
    /// The number is one of a newer client (a ModelBatch without F_STOCK_EFFECT), which gives the same ones another meaning.
    bool newer = false;
    uint32_t textureCount = 1;
    /// Whether the file has its only texture read with other coordinates than the first ones (M2Data::textureCoordCombos). The number
    /// of a newer batch says it.
    bool secondCoordinates = false;
    M2BLEND blend = M2BLEND_OPAQUE;
    /// M2Material::m_flags.
    uint16_t materialFlags = 0;
    /// M2SkinSection::boneInfluences. For 0 the vertices name no bone: ObjectGpu::firstBone is then the one CM2Model::PlaceBones gives
    /// for the section, and the model needs an object of its own for it.
    uint32_t boneInfluences = 4;
    /// Texture words (WorldRenderer::TextureWord), with the wrap of the M2Texture and not that of the texture, which models share. 0 for
    /// one that is missing: the formulas of the models read it as opaque black, which is what the programs of the game get for a
    /// number past the end of the file's textures, for one the model has nothing for, and for one without an image yet.
    uint32_t textures[2] = {};
    /// Whether the file has a matrix for the coordinates of each (M2Data::textureTransformCombos).
    bool moves[2] = {};
};

struct ModelProgram {
    /// GXVK_FORMULA_MODEL_*, for WorldPipeline::formula.
    uint32_t formula = 0;
    /// For WorldPipeline::unread.
    uint32_t unread = 0;
};

/**
 * The part of ModelProgram::unread that follows from ModelSurface::boneInfluences.
 */
uint32_t FindUnreadBones(uint32_t boneInfluences);

/**
 * Finds the formula of a batch, as CM2Shared::GetEffect finds the programs of the game, and writes in its record the textures and
 * the flags the formula reads. GXVK_MODEL_COORDINATES_MOVED says which matrices the parameters have to hold: the programs of the
 * game leave some of the file's out.
 *
 * A newer batch has a formula where one of those the stock models use does what its effect asks.
 *
 * @return nothing for a combiner that none of the game's own files asks for, which is left to the programs of the game, and for a newer
 *         batch no formula draws, which those programs do not draw either
 */
std::optional<ModelProgram> SetModelMaterial(GxVk::MaterialGpu& record, const ModelSurface& surface);

/// How the programs of the game are asked for: GetModelEffect.
struct StockEffect {
    /// ModelBatch::effect with ModelBatch::F_STOCK_EFFECT.
    uint16_t effect = 0;
    uint32_t textureCount = 1;
};

/**
 * Finds the stock effect that does what a newer batch asks, for the programs of the game to draw it where no formula can.
 *
 * @return nothing for a batch without a formula either, and for one whose textures none of these programs reads with the coordinates it
 *         asks for: they give two textures without an environment a set each
 */
std::optional<StockEffect> FindStockEffect(const ModelSurface& surface);
