#include "engine/models/data/ModelReadParts.h"

// The reader of the stock files of a model: version 264, a model block alone, its files named by their paths.

namespace ModelReading {

std::unique_ptr<ModelData> ReadStockModel(const Source& source, const ModelReadContext& context, ModelReadNotes& notes) {
    BlockLayout layout;
    layout.version = Formats::Models::STOCK_VERSION;
    return ReadModelBlock(source, layout, nullptr, context, notes);
}

} // namespace ModelReading
