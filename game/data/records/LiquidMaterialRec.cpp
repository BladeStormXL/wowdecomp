#include "game/data/records/LiquidMaterialRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

LiquidMaterialRec::LiquidMaterialRec() = default;

LiquidMaterialRec::~LiquidMaterialRec() = default;

const char* LiquidMaterialRec::GetFilename() {
    return "DBFilesClient\\LiquidMaterial.dbc";
}

bool LiquidMaterialRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_lvf)
        | !SFileReadTyped(file, &this->m_flags)) {
        return false;
    }

    return true;
}
