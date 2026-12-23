#include "game/data/records/AttackAnimKitsRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

AttackAnimKitsRec::AttackAnimKitsRec() = default;

AttackAnimKitsRec::~AttackAnimKitsRec() = default;

const char* AttackAnimKitsRec::GetFilename() {
    return "DBFilesClient\\AttackAnimKits.dbc";
}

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
