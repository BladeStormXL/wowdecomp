#pragma once

#include <vector>
#include "engine/models/ModelDrawnBatches.h"
#include "engine/models/ModelMaterials.h"
#include "engine/models/data/ModelRead.h"

/**
 * What the batches of a skin ask of the programs that draw them, one for each of ModelDrawnBatches::batches.
 *
 * @param geometry  of the skin
 */
std::vector<ModelBatchSurface> FindBatchSurfaces(const ModelData& model, const ModelSkin& skin, const ModelDrawnBatches& drawn, const ModelSkinGeometry& geometry);
