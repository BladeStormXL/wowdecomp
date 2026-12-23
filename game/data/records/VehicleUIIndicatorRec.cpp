#include "game/data/records/VehicleUIIndicatorRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

VehicleUIIndicatorRec::VehicleUIIndicatorRec() = default;

VehicleUIIndicatorRec::~VehicleUIIndicatorRec() = default;

const char* VehicleUIIndicatorRec::GetFilename() {
    return "DBFilesClient\\VehicleUIIndicator.dbc";
}

bool VehicleUIIndicatorRec::Read(SFileImpl* file, const char* stringBuffer) {
    uint32_t tempbackgroundTextureIndices[1];

    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &tempbackgroundTextureIndices[0])) {
        return false;
    }

    if (stringBuffer) {
        this->m_backgroundTexture = &stringBuffer[tempbackgroundTextureIndices[0]];
    } else {
        this->m_backgroundTexture = "";
    }

    return true;
}
