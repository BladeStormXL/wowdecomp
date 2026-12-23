#include "game/data/records/StableSlotPricesRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

StableSlotPricesRec::StableSlotPricesRec() = default;

StableSlotPricesRec::~StableSlotPricesRec() = default;

const char* StableSlotPricesRec::GetFilename() {
    return "DBFilesClient\\StableSlotPrices.dbc";
}

bool StableSlotPricesRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_cost)) {
        return false;
    }

    return true;
}
