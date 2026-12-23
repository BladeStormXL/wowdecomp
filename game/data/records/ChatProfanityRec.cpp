#include "game/data/records/ChatProfanityRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

ChatProfanityRec::ChatProfanityRec() = default;

ChatProfanityRec::~ChatProfanityRec() = default;

const char* ChatProfanityRec::GetFilename() {
    return "DBFilesClient\\ChatProfanity.dbc";
}

bool ChatProfanityRec::Read(SFileImpl* file, const char* stringBuffer) {
    uint32_t temptextIndices[1];

    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &temptextIndices[0])
        | !SFileReadTyped(file, &this->m_language)) {
        return false;
    }

    if (stringBuffer) {
        this->m_text = &stringBuffer[temptextIndices[0]];
    } else {
        this->m_text = "";
    }

    return true;
}
