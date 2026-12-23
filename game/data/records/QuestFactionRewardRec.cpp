#include "game/data/records/QuestFactionRewardRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

QuestFactionRewardRec::QuestFactionRewardRec() = default;

QuestFactionRewardRec::~QuestFactionRewardRec() = default;

const char* QuestFactionRewardRec::GetFilename() {
    return "DBFilesClient\\QuestFactionReward.dbc";
}

bool QuestFactionRewardRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_difficulty)) {
        return false;
    }

    return true;
}
