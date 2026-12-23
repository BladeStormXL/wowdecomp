#include "game/data/records/EmotesTextDataRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "game/app/Client.h"

EmotesTextDataRec::EmotesTextDataRec() = default;

EmotesTextDataRec::~EmotesTextDataRec() = default;

const char* EmotesTextDataRec::GetFilename() {
    return "DBFilesClient\\EmotesTextData.dbc";
}

bool EmotesTextDataRec::Read(SFileImpl* file, const char* stringBuffer) {
    uint32_t temptext_langIndices[16];
    uint32_t temptext_flag;

    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &temptext_langIndices[0])
        | !SFileReadTyped(file, &temptext_langIndices[1])
        | !SFileReadTyped(file, &temptext_langIndices[2])
        | !SFileReadTyped(file, &temptext_langIndices[3])
        | !SFileReadTyped(file, &temptext_langIndices[4])
        | !SFileReadTyped(file, &temptext_langIndices[5])
        | !SFileReadTyped(file, &temptext_langIndices[6])
        | !SFileReadTyped(file, &temptext_langIndices[7])
        | !SFileReadTyped(file, &temptext_langIndices[8])
        | !SFileReadTyped(file, &temptext_langIndices[9])
        | !SFileReadTyped(file, &temptext_langIndices[10])
        | !SFileReadTyped(file, &temptext_langIndices[11])
        | !SFileReadTyped(file, &temptext_langIndices[12])
        | !SFileReadTyped(file, &temptext_langIndices[13])
        | !SFileReadTyped(file, &temptext_langIndices[14])
        | !SFileReadTyped(file, &temptext_langIndices[15])
        | !SFileReadTyped(file, &temptext_flag)) {
        return false;
    }

    if (stringBuffer) {
        this->m_text_lang = &stringBuffer[temptext_langIndices[s_locale]];
    } else {
        this->m_text_lang = "";
    }

    return true;
}
