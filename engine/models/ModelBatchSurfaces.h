#pragma once

#include <vector>
#include "engine/models/ModelDrawnBatches.h"
#include "engine/models/ModelMaterials.h"
#include "engine/models/data/ModelRead.h"

class M2Data;
class M2SkinProfile;

/**
 * What the batches of a skin ask of the programs that draw them, one for each of M2SkinProfile::batches.
 *
 * @param skin  as CM2Shared::SubstituteSpecializedShaders leaves it
 */
std::vector<ModelBatchSurface> FindBatchSurfaces(const M2Data& data, const M2SkinProfile& skin);

/// What a batch of ModelDrawnBatches asks, without the words of its textures and the influences of its section.
ModelSurface MakeBatchSurface(const ModelData& model, const ModelDrawnBatches& drawn, const ModelBatch& batch);

/**
 * The same from the structures the readers make, one for each of ModelDrawnBatches::batches.
 *
 * @param geometry  of the skin
 */
std::vector<ModelBatchSurface> FindBatchSurfaces(const ModelData& model, const ModelSkin& skin, const ModelDrawnBatches& drawn, const ModelSkinGeometry& geometry);
