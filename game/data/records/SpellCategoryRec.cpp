#include "game/data/records/SpellCategoryRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

SpellCategoryRec::SpellCategoryRec() = default;

SpellCategoryRec::~SpellCategoryRec() = default;

const char* SpellCategoryRec::GetFilename() {
    return "DBFilesClient\\SpellCategory.dbc";
}

bool SpellCategoryRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_flags)) {
        return false;
    }

    return true;
}
