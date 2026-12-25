#pragma once

#include <cstdint>
#include <span>
#include <vector>
#include "engine/models/data/ModelData.h"

/**
 * A batch of a skin as it is drawn: one of the file, or one that stands for several of it.
 */
struct ModelDrawnBatch {
    /// Its effect, its stages and their count are what it is drawn with. ModelBatch::firstStage is a place in ModelDrawnBatches::stages.
    ModelBatch batch;
    /// The place in ModelSkin::batches of the one it is, which has its section, its material, its colour and its layer.
    uint32_t place = 0;
    /// How the edges of its material fade, when the file says it. Whether they do is for the effect to say: some whose edges do not fade
    /// come with it too. The three numbers are taken for the cosine with the eye where the surface is whole, the one where it is gone, and
    /// the power between them (wholeCosine, goneCosine and power): deduced from their values in the files, and stated by no document. It lives as long
    /// as the ModelData.
    const ModelExtras::EdgeFade* edgeFade = nullptr;
    /// How its material fades near what is behind it, when the file says it. It lives as long as the ModelData.
    const ModelExtras::DepthFade* depthFade = nullptr;
};

struct ModelDrawnBatches {
    std::vector<ModelDrawnBatch> batches;
    std::vector<ModelTextureStage> stages;

    std::span<const ModelTextureStage> Stages(const ModelBatch& batch) const {
        return { this->stages.data() + batch.firstStage, batch.stageCount };
    }
};

/**
 * Finds what is drawn of a skin, in the order of its batches.
 *
 * The stock client draws some batches of a section together: a surface, a texture laid over it by the environment and the same surface
 * again with its alpha are one draw with a number of its own. This does the same to a stock skin: the first of them stands for all, and the
 * others are left out. A newer skin comes with its effects made: each of its batches is drawn as it is, with all of its textures.
 */
ModelDrawnBatches FindDrawnBatches(const ModelData& model, const ModelSkin& skin);

/**
 * Whether a batch may be drawn with one that comes before it, as one: they ask for the same, and the lists of bones of their sections start
 * at the same place.
 *
 * @param sections  of the skin
 */
bool CanBeJoined(const ModelDrawnBatches& drawn, const ModelBatch& a, const ModelBatch& b, std::span<const ModelSection> sections);
