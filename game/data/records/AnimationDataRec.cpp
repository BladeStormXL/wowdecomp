#include "game/data/records/AnimationDataRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

AnimationDataRec::AnimationDataRec() = default;

AnimationDataRec::~AnimationDataRec() = default;

const char* AnimationDataRec::GetFilename() {
    return "DBFilesClient\\AnimationData.dbc";
}

bool AnimationDataRec::Read(SFileImpl* file, const char* stringBuffer) {
    uint32_t tempnameIndices[1];

    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &tempnameIndices[0])
        | !SFileReadTyped(file, &this->m_weaponflags)
        | !SFileReadTyped(file, &this->m_bodyflags)
        | !SFileReadTyped(file, &this->m_flags)
        | !SFileReadTyped(file, &this->m_fallback)
        | !SFileReadTyped(file, &this->m_behaviorID)
        | !SFileReadTyped(file, &this->m_behaviorTier)) {
        return false;
    }

    if (stringBuffer) {
        this->m_name = &stringBuffer[tempnameIndices[0]];
    } else {
        this->m_name = "";
    }

    return true;
}
