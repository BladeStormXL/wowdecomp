#include "game/data/records/OverrideSpellDataRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

OverrideSpellDataRec::OverrideSpellDataRec() = default;

OverrideSpellDataRec::~OverrideSpellDataRec() = default;

const char* OverrideSpellDataRec::GetFilename() {
    return "DBFilesClient\\OverrideSpellData.dbc";
}

bool OverrideSpellDataRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_spells)
        | !SFileReadTyped(file, &this->m_flags)) {
        return false;
    }

    return true;
}
