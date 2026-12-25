#include "engine/models/ModelBatchSurfaces.h"
#include <algorithm>
#include "engine/models/ModelSurfaces.h"

std::vector<ModelBatchSurface> FindBatchSurfaces(const ModelData& model, const ModelSkin& skin, const ModelDrawnBatches& drawn, const ModelSkinGeometry& geometry) {
    std::vector<ModelBatchSurface> surfaces;
    surfaces.reserve(drawn.batches.size());
    const std::vector<uint64_t> shared = FindSharedSurfaces(skin.batches, geometry);

    for (const ModelDrawnBatch& one : drawn.batches) {
        const ModelFileMaterial& material = model.materials[one.batch.material];
        const std::span<const ModelTextureStage> stages = drawn.Stages(one.batch);
        ModelBatchSurface& found = surfaces.emplace_back();
        found.surface.shader = one.batch.effect;
        found.surface.newer = !(one.batch.flags & ModelBatch::F_STOCK_EFFECT);
        found.surface.textureCount = one.batch.stageCount;
        found.surface.secondCoordinates = stages.size() == 1 && stages[0].coordinates == 1;
        found.surface.blend = static_cast<M2BLEND>(material.blend);
        found.surface.materialFlags = material.flags;
        found.shared = shared[one.place];

        for (size_t i = 0; i < std::min<size_t>(stages.size(), 2); i++) {
            found.textures[i] = stages[i].texture < model.textures.size() ? stages[i].texture : ModelBatchSurface::MISSING;
            found.surface.moves[i] = stages[i].transform != ModelTextureStage::NONE;
        }
    }

    return surfaces;
}
