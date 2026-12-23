#include "game/data/records/ZoneMusicRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

ZoneMusicRec::ZoneMusicRec() = default;

ZoneMusicRec::~ZoneMusicRec() = default;

const char* ZoneMusicRec::GetFilename() {
    return "DBFilesClient\\ZoneMusic.dbc";
}

bool ZoneMusicRec::Read(SFileImpl* file, const char* stringBuffer) {
    uint32_t tempsetNameIndices[1];

    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &tempsetNameIndices[0])
        | !SFileReadTyped(file, &this->m_SilenceIntervalMin)
        | !SFileReadTyped(file, &this->m_SilenceIntervalMax)
        | !SFileReadTyped(file, &this->m_Sounds)) {
        return false;
    }

    if (stringBuffer) {
        this->m_setName = &stringBuffer[tempsetNameIndices[0]];
    } else {
        this->m_setName = "";
    }

    return true;
}
