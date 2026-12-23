#include "game/data/records/gtRegenHPPerSptRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

gtRegenHPPerSptRec::gtRegenHPPerSptRec() = default;

gtRegenHPPerSptRec::~gtRegenHPPerSptRec() = default;

const char* gtRegenHPPerSptRec::GetFilename() {
    return "DBFilesClient\\gtRegenHPPerSpt.dbc";
}

bool gtRegenHPPerSptRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_data)) {
        return false;
    }

    return true;
}
