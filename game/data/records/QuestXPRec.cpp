#include "game/data/records/QuestXPRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

QuestXPRec::QuestXPRec() {
}

QuestXPRec::~QuestXPRec() {
}

const char* QuestXPRec::GetFilename() {
    return "DBFilesClient\\QuestXP.dbc";
}

bool QuestXPRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_difficulty)) {
        return false;
    }

    return true;
}
