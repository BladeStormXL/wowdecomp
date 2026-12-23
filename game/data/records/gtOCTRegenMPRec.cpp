#include "game/data/records/gtOCTRegenMPRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

gtOCTRegenMPRec::gtOCTRegenMPRec() = default;

gtOCTRegenMPRec::~gtOCTRegenMPRec() = default;

const char* gtOCTRegenMPRec::GetFilename() {
    return "DBFilesClient\\gtOCTRegenMP.dbc";
}

bool gtOCTRegenMPRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_data)) {
        return false;
    }

    return true;
}
