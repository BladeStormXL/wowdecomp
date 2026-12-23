#include "game/data/records/CharBaseInfoRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

CharBaseInfoRec::CharBaseInfoRec() = default;

CharBaseInfoRec::~CharBaseInfoRec() = default;

const char* CharBaseInfoRec::GetFilename() {
    return "DBFilesClient\\CharBaseInfo.dbc";
}

bool CharBaseInfoRec::Read(SFileImpl* file, const char* stringBuffer) {
    if (!SFileReadTyped(file, &this->m_raceID)
        | !SFileReadTyped(file, &this->m_classID)) {
        return false;
    }

    return true;
}
