#include "game/data/records/EmotesTextRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

EmotesTextRec::EmotesTextRec() = default;

EmotesTextRec::~EmotesTextRec() = default;

const char* EmotesTextRec::GetFilename() {
    return "DBFilesClient\\EmotesText.dbc";
}

bool EmotesTextRec::Read(SFileImpl* file, const char* stringBuffer) {
    uint32_t tempnameIndices[1];

    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &tempnameIndices[0])
        | !SFileReadTyped(file, &this->m_emoteID)
        | !SFileReadTyped(file, &this->m_emoteText)) {
        return false;
    }

    if (stringBuffer) {
        this->m_name = &stringBuffer[tempnameIndices[0]];
    } else {
        this->m_name = "";
    }

    return true;
}
