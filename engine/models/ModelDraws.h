#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <vector>
#include "engine/models/ModelDrawnBatches.h"

class CShaderEffect;
struct CGxBuf;
struct CGxPool;

/**
 * What the models of a file are drawn with, beside its vertices and its indices. All of them share it, and it never changes once it is
 * made: any thread may read it.
 */
struct ModelDraws {
    static constexpr uint32_t NONE = UINT32_MAX;

    ModelDrawnBatches drawn;
    /// The programs of the game for each of drawn.batches. Null for one they do not draw: a formula may do it (CM2Model::GetMaterial).
    std::vector<CShaderEffect*> effects;
    /// For each of drawn.batches, whether nothing draws it: no formula and no program, or none for what is transparent.
    std::vector<bool> leftOut;
    /// For each of ModelSkin::batches, its number in drawn.batches, or NONE for one that is drawn as a part of another.
    std::vector<uint32_t> numbers;
    /// The emitters and the ribbons its models have. No ribbon of a newer file is drawn yet: it has none here.
    std::span<const ModelEmitter> emitters;
    std::span<const ModelRibbon> ribbons;

    /// A number of ModelData::textures, or ModelTextureStage::NONE. For one of drawn.batches, or of M2ModelOptGeo.
    uint16_t FirstTexture(const ModelBatch& batch) const {
        return batch.stageCount ? this->drawn.stages[batch.firstStage].texture : ModelTextureStage::NONE;
    }

    /// The material of a ribbon is its first one. A file that lists none has the plainest there is.
    static const ModelFileMaterial& RibbonMaterial(const ModelData& model, const ModelRibbon& ribbon);
};

/// Numbers of ModelDraws::drawn: from the first to the last, that one too.
struct M2BatchRange {
    uint32_t m_first = 0;
    uint32_t m_last = 0;
};

/**
 * The batches of a model that draws the parts of its file that ask for the same as one: CM2Model::OptimizeVisibleGeometry.
 */
struct M2ModelOptGeo {
    /// Each is the first of those it joins, with a section of its own: ModelBatch::section is a place in m_skinSections.
    std::vector<ModelDrawnBatch> m_batches;
    std::vector<ModelSection> m_skinSections;
    /// What each joins. The parts that are not seen are among them.
    std::vector<M2BatchRange> m_batchRanges;
    CGxPool* m_indexPool = nullptr;
    CGxBuf* m_indexBuf = nullptr;
};

/**
 * On the main thread: it makes the programs that no other file asked for before.
 *
 * @param model  must live as long as what is returned
 * @param name   of its file, for the line the log has of what is not drawn of it; null for no line
 */
std::unique_ptr<const ModelDraws> MakeModelDraws(const ModelData& model, const ModelSkin& skin, const char* name);

/**
 * The programs of the game for a batch, as the stock client numbers its effects.
 *
 * @param effect             ModelBatch::effect with ModelBatch::F_STOCK_EFFECT
 * @param secondCoordinates  whether the only texture of the batch reads anything but the first coordinates
 * @return null for a number no program has, and for a batch that is drawn as a part of another
 */
CShaderEffect* GetModelEffect(uint32_t textureCount, uint16_t effect, bool secondCoordinates);
