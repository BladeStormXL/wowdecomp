#include "game/data/records/LockRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

LockRec::LockRec() = default;

LockRec::~LockRec() = default;

const char* LockRec::GetFilename() {
    return "DBFilesClient\\Lock.dbc";
}

bool LockRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &this->m_type)
        | !SFileReadTyped(file, &this->m_Index)
        | !SFileReadTyped(file, &this->m_Skill)
        | !SFileReadTyped(file, &this->m_Action)) {
        return false;
    }

    return true;
}
