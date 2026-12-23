#include "game/data/records/ItemCondExtCostsRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

ItemCondExtCostsRec::ItemCondExtCostsRec() = default;

ItemCondExtCostsRec::~ItemCondExtCostsRec() = default;

const char* ItemCondExtCostsRec::GetFilename() {
    return "DBFilesClient\\ItemCondExtCosts.dbc";
}

bool ItemCondExtCostsRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_condExtendedCost)
        | !SFileReadTyped(file, &this->m_itemExtendedCostEntry)
        | !SFileReadTyped(file, &this->m_arenaSeason)) {
        return false;
    }

    return true;
}
