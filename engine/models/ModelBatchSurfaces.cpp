#include "engine/models/ModelBatchSurfaces.h"
#include <algorithm>
#include "engine/models/M2Data.h"
#include "engine/models/ModelSurfaces.h"

std::vector<ModelBatchSurface> FindBatchSurfaces(const M2Data& data, const M2SkinProfile& skin) {
    std::vector<ModelBatchSurface> surfaces(skin.batches.count);
    const std::vector<uint64_t> shared = FindSharedSurfaces({ { skin.batches.Data(), skin.batches.count }, { skin.skinSections.Data(), skin.skinSections.count }, { skin.indices.Data(), skin.indices.count },
        { skin.vertices.Data(), skin.vertices.count }, { data.vertices.Data(), data.vertices.count } });
    // Past the end of a list the game reads what comes after it.
    const auto at = [](const M2Array<uint16_t>& list, uint32_t index) { return index < list.count ? list[index] : UINT16_MAX; };

    for (uint32_t i = 0; i < skin.batches.count; i++) {
        const M2Batch& batch = skin.batches[i];
        const M2Material& material = data.materials[batch.m_materialIndex];
        ModelSurface& surface = surfaces[i].surface;
        surface.shader = batch.m_shader;
        surface.textureCount = batch.m_textureCount;
        surface.secondCoordinates = batch.m_textureCount == 1 && at(data.textureCoordCombos, batch.m_textureCoordComboIndex) != 0;
        surface.blend = static_cast<M2BLEND>(material.m_blendMode);
        surface.materialFlags = material.m_flags;
        surfaces[i].shared = shared[i];

        // As CM2SceneRender::SetupTextures.
        for (uint32_t texture = 0; texture < std::min<uint32_t>(batch.m_textureCount, 2); texture++) {
            const uint32_t place = at(data.textureCombos, batch.m_textureComboIndex + texture);
            surfaces[i].textures[texture] = place < data.textures.count ? place : ModelBatchSurface::MISSING;
            surface.moves[texture] = at(data.textureTransformCombos, batch.m_textureTransformComboIndex + texture) < data.textureTransforms.count;
        }
    }

    return surfaces;
}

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
