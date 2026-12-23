#include "game/data/records/gtChanceToMeleeCritRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

gtChanceToMeleeCritRec::gtChanceToMeleeCritRec() = default;

gtChanceToMeleeCritRec::~gtChanceToMeleeCritRec() = default;

const char* gtChanceToMeleeCritRec::GetFilename() {
    return "DBFilesClient\\gtChanceToMeleeCrit.dbc";
}

bool gtChanceToMeleeCritRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_data)) {
        return false;
    }

    return true;
}
