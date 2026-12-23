#include "game/data/records/BankBagSlotPricesRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

BankBagSlotPricesRec::BankBagSlotPricesRec() = default;

BankBagSlotPricesRec::~BankBagSlotPricesRec() = default;

const char* BankBagSlotPricesRec::GetFilename() {
    return "DBFilesClient\\BankBagSlotPrices.dbc";
}

bool BankBagSlotPricesRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &this->m_Cost)) {
        return false;
    }

    return true;
}
