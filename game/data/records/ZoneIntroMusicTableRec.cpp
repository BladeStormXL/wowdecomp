#include "game/data/records/ZoneIntroMusicTableRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

ZoneIntroMusicTableRec::ZoneIntroMusicTableRec() = default;

ZoneIntroMusicTableRec::~ZoneIntroMusicTableRec() = default;

const char* ZoneIntroMusicTableRec::GetFilename() {
    return "DBFilesClient\\ZoneIntroMusicTable.dbc";
}

bool ZoneIntroMusicTableRec::Read(SFileImpl* file, const char* stringBuffer) {
    uint32_t tempnameIndices[1];

    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &tempnameIndices[0])
        | !SFileReadTyped(file, &this->m_soundID)
        | !SFileReadTyped(file, &this->m_priority)
        | !SFileReadTyped(file, &this->m_minDelayMinutes)) {
        return false;
    }

    if (stringBuffer) {
        this->m_name = &stringBuffer[tempnameIndices[0]];
    } else {
        this->m_name = "";
    }

    return true;
}
