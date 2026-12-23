#include "game/data/records/gtChanceToSpellCritRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

gtChanceToSpellCritRec::gtChanceToSpellCritRec() {
}

gtChanceToSpellCritRec::~gtChanceToSpellCritRec() {
}

const char* gtChanceToSpellCritRec::GetFilename() {
    return "DBFilesClient\\gtChanceToSpellCrit.dbc";
}

bool gtChanceToSpellCritRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_data)) {
        return false;
    }

    return true;
}
