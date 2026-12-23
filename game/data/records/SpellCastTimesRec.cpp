#include "game/data/records/SpellCastTimesRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

SpellCastTimesRec::SpellCastTimesRec() = default;

SpellCastTimesRec::~SpellCastTimesRec() = default;

const char* SpellCastTimesRec::GetFilename() {
    return "DBFilesClient\\SpellCastTimes.dbc";
}

bool SpellCastTimesRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &this->m_base)
        | !SFileReadTyped(file, &this->m_perLevel)
        | !SFileReadTyped(file, &this->m_minimum)) {
        return false;
    }

    return true;
}
