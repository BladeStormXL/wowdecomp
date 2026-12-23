#include "game/data/records/gtCombatRatingsRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

gtCombatRatingsRec::gtCombatRatingsRec() = default;

gtCombatRatingsRec::~gtCombatRatingsRec() = default;

const char* gtCombatRatingsRec::GetFilename() {
    return "DBFilesClient\\gtCombatRatings.dbc";
}

bool gtCombatRatingsRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_data)) {
        return false;
    }

    return true;
}
