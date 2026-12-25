#include "engine/models/ModelBatchSurfaces.h"
#include <algorithm>
#include "engine/models/ModelSurfaces.h"

ModelSurface MakeBatchSurface(const ModelData& model, const ModelDrawnBatches& drawn, const ModelBatch& batch) {
    const ModelFileMaterial& material = model.materials[batch.material];
    const std::span<const ModelTextureStage> stages = drawn.Stages(batch);
    ModelSurface surface;
    surface.shader = batch.effect;
    surface.newer = !(batch.flags & ModelBatch::F_STOCK_EFFECT);
    surface.textureCount = batch.stageCount;
    surface.secondCoordinates = stages.size() == 1 && stages[0].coordinates == 1;
    surface.blend = static_cast<M2BLEND>(material.blend);
    surface.materialFlags = material.flags;

    for (size_t i = 0; i < std::min<size_t>(stages.size(), 2); i++) {
        surface.moves[i] = stages[i].transform != ModelTextureStage::NONE;
    }

    return surface;
}

std::vector<ModelBatchSurface> FindBatchSurfaces(const ModelData& model, const ModelSkin& skin, const ModelDrawnBatches& drawn, const ModelSkinGeometry& geometry) {
    std::vector<ModelBatchSurface> surfaces;
    surfaces.reserve(drawn.batches.size());
    const std::vector<uint64_t> shared = FindSharedSurfaces(skin.batches, geometry);

    for (const ModelDrawnBatch& one : drawn.batches) {
        const std::span<const ModelTextureStage> stages = drawn.Stages(one.batch);
        ModelBatchSurface& found = surfaces.emplace_back();
        found.surface = MakeBatchSurface(model, drawn, one.batch);
        found.shared = shared[one.place];

        for (size_t i = 0; i < std::min<size_t>(stages.size(), 2); i++) {
            found.textures[i] = stages[i].texture < model.textures.size() ? stages[i].texture : ModelBatchSurface::MISSING;
        }
    }

    return surfaces;
}
