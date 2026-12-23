#include "game/data/records/PageTextMaterialRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

PageTextMaterialRec::PageTextMaterialRec() = default;

PageTextMaterialRec::~PageTextMaterialRec() = default;

const char* PageTextMaterialRec::GetFilename() {
    return "DBFilesClient\\PageTextMaterial.dbc";
}

bool PageTextMaterialRec::Read(SFileImpl* file, const char* stringBuffer) {
    uint32_t tempnameIndices[1];

    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &tempnameIndices[0])) {
        return false;
    }

    if (stringBuffer) {
        this->m_name = &stringBuffer[tempnameIndices[0]];
    } else {
        this->m_name = "";
    }

    return true;
}
