#include "game/data/records/gtChanceToSpellCritRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

gtChanceToSpellCritRec::gtChanceToSpellCritRec() = default;

gtChanceToSpellCritRec::~gtChanceToSpellCritRec() = default;

const char* gtChanceToSpellCritRec::GetFilename() {
    return "DBFilesClient\\gtChanceToSpellCrit.dbc";
}

bool gtChanceToSpellCritRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_data)) {
        return false;
    }

    return true;
}
