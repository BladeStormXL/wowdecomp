#pragma once

#include <vector>
#include "engine/models/ModelDrawnBatches.h"
#include "engine/models/ModelMaterials.h"
#include "engine/models/data/ModelRead.h"

/// What a batch of ModelDrawnBatches asks, without the words of its textures and the influences of its section.
ModelSurface MakeBatchSurface(const ModelData& model, const ModelDrawnBatches& drawn, const ModelBatch& batch);

/**
 * What the batches of a skin ask of the programs that draw them, one for each of ModelDrawnBatches::batches.
 *
 * @param geometry  of the skin
 */
std::vector<ModelBatchSurface> FindBatchSurfaces(const ModelData& model, const ModelSkin& skin, const ModelDrawnBatches& drawn, const ModelSkinGeometry& geometry);
