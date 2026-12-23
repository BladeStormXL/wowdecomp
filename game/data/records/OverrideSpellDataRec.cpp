#include "game/data/records/OverrideSpellDataRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

OverrideSpellDataRec::OverrideSpellDataRec() {
}

OverrideSpellDataRec::~OverrideSpellDataRec() {
}

// VERIFY: af8274c4 auto
// OFFSET: 0x008B4940
const char* OverrideSpellDataRec::GetFilename() {
    return "DBFilesClient\\OverrideSpellData.dbc";
}

// VERIFY: bcc600b2 manual
// OFFSET: 0x008B4950
bool OverrideSpellDataRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_spells)
        | !SFileReadTyped(file, &this->m_flags)) {
        return false;
    }

    return true;
}
