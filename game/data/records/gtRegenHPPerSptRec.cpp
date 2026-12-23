#include "game/data/records/gtRegenHPPerSptRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

gtRegenHPPerSptRec::gtRegenHPPerSptRec() {
}

gtRegenHPPerSptRec::~gtRegenHPPerSptRec() {
}

// VERIFY: 5b46113a auto
// OFFSET: 0x008B0040
const char* gtRegenHPPerSptRec::GetFilename() {
    return "DBFilesClient\\gtRegenHPPerSpt.dbc";
}

bool gtRegenHPPerSptRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_data)) {
        return false;
    }

    return true;
}
