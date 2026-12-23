#include "game/data/records/LfgDungeonExpansionRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

LfgDungeonExpansionRec::LfgDungeonExpansionRec() = default;

LfgDungeonExpansionRec::~LfgDungeonExpansionRec() = default;

const char* LfgDungeonExpansionRec::GetFilename() {
    return "DBFilesClient\\LfgDungeonExpansion.dbc";
}

bool LfgDungeonExpansionRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_lfgID)
        | !SFileReadTyped(file, &this->m_expansionLevel)
        | !SFileReadTyped(file, &this->m_randomID)
        | !SFileReadTyped(file, &this->m_hardLevelMin)
        | !SFileReadTyped(file, &this->m_hardLevelMax)
        | !SFileReadTyped(file, &this->m_targetLevelMin)
        | !SFileReadTyped(file, &this->m_targetLevelMax)) {
        return false;
    }

    return true;
}
