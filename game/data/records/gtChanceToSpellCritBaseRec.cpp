#include "game/data/records/gtChanceToSpellCritBaseRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

gtChanceToSpellCritBaseRec::gtChanceToSpellCritBaseRec() = default;

gtChanceToSpellCritBaseRec::~gtChanceToSpellCritBaseRec() = default;

const char* gtChanceToSpellCritBaseRec::GetFilename() {
    return "DBFilesClient\\gtChanceToSpellCritBase.dbc";
}

bool gtChanceToSpellCritBaseRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_data)) {
        return false;
    }

    return true;
}
