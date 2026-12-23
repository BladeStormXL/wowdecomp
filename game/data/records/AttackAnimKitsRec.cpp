#include "game/data/records/AttackAnimKitsRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

AttackAnimKitsRec::AttackAnimKitsRec() {
}

AttackAnimKitsRec::~AttackAnimKitsRec() {
}

// VERIFY: 8fad52a4 auto
// OFFSET: 0x008AA0F0
const char* AttackAnimKitsRec::GetFilename() {
    return "DBFilesClient\\AttackAnimKits.dbc";
}

// VERIFY: 72abedab manual
// OFFSET: 0x008B8BA0
bool AttackAnimKitsRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &this->m_ItemSubclassID)
        | !SFileReadTyped(file, &this->m_AnimTypeID)
        | !SFileReadTyped(file, &this->m_AnimFrequency)
        | !SFileReadTyped(file, &this->m_WhichHand)) {
        return false;
    }

    return true;
}
