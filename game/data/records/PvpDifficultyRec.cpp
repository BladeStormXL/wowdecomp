#include "game/data/records/PvpDifficultyRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

PvpDifficultyRec::PvpDifficultyRec() = default;

PvpDifficultyRec::~PvpDifficultyRec() = default;

const char* PvpDifficultyRec::GetFilename() {
    return "DBFilesClient\\PvpDifficulty.dbc";
}

bool PvpDifficultyRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_mapID)
        | !SFileReadTyped(file, &this->m_rangeIndex)
        | !SFileReadTyped(file, &this->m_minLevel)
        | !SFileReadTyped(file, &this->m_maxLevel)
        | !SFileReadTyped(file, &this->m_difficulty)) {
        return false;
    }

    return true;
}
