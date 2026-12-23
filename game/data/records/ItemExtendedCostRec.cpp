#include "game/data/records/ItemExtendedCostRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

ItemExtendedCostRec::ItemExtendedCostRec() = default;

ItemExtendedCostRec::~ItemExtendedCostRec() = default;

const char* ItemExtendedCostRec::GetFilename() {
    return "DBFilesClient\\ItemExtendedCost.dbc";
}

bool ItemExtendedCostRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_honorPoints)
        | !SFileReadTyped(file, &this->m_arenaPoints)
        | !SFileReadTyped(file, &this->m_arenaBracket)
        | !SFileReadTyped(file, &this->m_itemID)
        | !SFileReadTyped(file, &this->m_itemCount)
        | !SFileReadTyped(file, &this->m_requiredArenaRating)
        | !SFileReadTyped(file, &this->m_itemPurchaseGroup)) {
        return false;
    }

    return true;
}
