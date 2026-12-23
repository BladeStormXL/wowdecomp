#include "game/data/records/BannedAddOnsRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

BannedAddOnsRec::BannedAddOnsRec() = default;

BannedAddOnsRec::~BannedAddOnsRec() = default;

const char* BannedAddOnsRec::GetFilename() {
    return "DBFilesClient\\BannedAddOns.dbc";
}

bool BannedAddOnsRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_nameMd5)
        | !SFileReadTyped(file, &this->m_versionMd5)
        | !SFileReadTyped(file, &this->m_lastModified)
        | !SFileReadTyped(file, &this->m_flags)) {
        return false;
    }

    return true;
}
