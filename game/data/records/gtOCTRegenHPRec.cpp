#include "game/data/records/gtOCTRegenHPRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

gtOCTRegenHPRec::gtOCTRegenHPRec() = default;

gtOCTRegenHPRec::~gtOCTRegenHPRec() = default;

const char* gtOCTRegenHPRec::GetFilename() {
    return "DBFilesClient\\gtOCTRegenHP.dbc";
}

bool gtOCTRegenHPRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_data)) {
        return false;
    }

    return true;
}
