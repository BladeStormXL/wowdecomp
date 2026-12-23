#include "game/data/records/gtBarberShopCostBaseRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

gtBarberShopCostBaseRec::gtBarberShopCostBaseRec() = default;

gtBarberShopCostBaseRec::~gtBarberShopCostBaseRec() = default;

const char* gtBarberShopCostBaseRec::GetFilename() {
    return "DBFilesClient\\gtBarberShopCostBase.dbc";
}

bool gtBarberShopCostBaseRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_data)) {
        return false;
    }

    return true;
}
