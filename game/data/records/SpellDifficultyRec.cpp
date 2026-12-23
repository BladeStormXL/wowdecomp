#include "game/data/records/SpellDifficultyRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

SpellDifficultyRec::SpellDifficultyRec() = default;

SpellDifficultyRec::~SpellDifficultyRec() = default;

const char* SpellDifficultyRec::GetFilename() {
    return "DBFilesClient\\SpellDifficulty.dbc";
}

bool SpellDifficultyRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_difficultySpellID)) {
        return false;
    }

    return true;
}
