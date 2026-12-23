#include "game/data/records/gtChanceToMeleeCritBaseRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

gtChanceToMeleeCritBaseRec::gtChanceToMeleeCritBaseRec() = default;

gtChanceToMeleeCritBaseRec::~gtChanceToMeleeCritBaseRec() = default;

const char* gtChanceToMeleeCritBaseRec::GetFilename() {
    return "DBFilesClient\\gtChanceToMeleeCritBase.dbc";
}

bool gtChanceToMeleeCritBaseRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_data)) {
        return false;
    }

    return true;
}
