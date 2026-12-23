#include "game/data/records/gtRegenMPPerSptRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

gtRegenMPPerSptRec::gtRegenMPPerSptRec() = default;

gtRegenMPPerSptRec::~gtRegenMPPerSptRec() = default;

const char* gtRegenMPPerSptRec::GetFilename() {
    return "DBFilesClient\\gtRegenMPPerSpt.dbc";
}

bool gtRegenMPPerSptRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_data)) {
        return false;
    }

    return true;
}
