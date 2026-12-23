#include "game/data/records/CreatureMovementInfoRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

CreatureMovementInfoRec::CreatureMovementInfoRec() {
}

CreatureMovementInfoRec::~CreatureMovementInfoRec() {
}

const char* CreatureMovementInfoRec::GetFilename() {
    return "DBFilesClient\\CreatureMovementInfo.dbc";
}

bool CreatureMovementInfoRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_smoothFacingChaseRate)) {
        return false;
    }

    return true;
}
