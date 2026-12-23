#include "game/data/records/gtOCTRegenHPRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

gtOCTRegenHPRec::gtOCTRegenHPRec() {
}

gtOCTRegenHPRec::~gtOCTRegenHPRec() {
}

// VERIFY: 9f30403d auto
// OFFSET: 0x008B0020
const char* gtOCTRegenHPRec::GetFilename() {
    return "DBFilesClient\\gtOCTRegenHP.dbc";
}

bool gtOCTRegenHPRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_data)) {
        return false;
    }

    return true;
}
