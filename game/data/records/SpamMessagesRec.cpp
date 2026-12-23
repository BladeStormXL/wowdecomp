#include "game/data/records/SpamMessagesRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

SpamMessagesRec::SpamMessagesRec() = default;

SpamMessagesRec::~SpamMessagesRec() = default;

const char* SpamMessagesRec::GetFilename() {
    return "DBFilesClient\\SpamMessages.dbc";
}

bool SpamMessagesRec::Read(SFileImpl* file, const char* stringBuffer) {
    uint32_t temptextIndices[1];

    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &temptextIndices[0])) {
        return false;
    }

    if (stringBuffer) {
        this->m_text = &stringBuffer[temptextIndices[0]];
    } else {
        this->m_text = "";
    }

    return true;
}
