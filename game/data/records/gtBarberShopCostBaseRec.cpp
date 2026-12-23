#include "game/data/records/gtBarberShopCostBaseRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

gtBarberShopCostBaseRec::gtBarberShopCostBaseRec() {
}

gtBarberShopCostBaseRec::~gtBarberShopCostBaseRec() {
}

// VERIFY: f99fb6f7 auto
// OFFSET: 0x008AFF80
const char* gtBarberShopCostBaseRec::GetFilename() {
    return "DBFilesClient\\gtBarberShopCostBase.dbc";
}

bool gtBarberShopCostBaseRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_data)) {
        return false;
    }

    return true;
}
