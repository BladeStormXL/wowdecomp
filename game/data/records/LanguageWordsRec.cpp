#include "game/data/records/LanguageWordsRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

LanguageWordsRec::LanguageWordsRec() = default;

LanguageWordsRec::~LanguageWordsRec() = default;

const char* LanguageWordsRec::GetFilename() {
    return "DBFilesClient\\LanguageWords.dbc";
}

bool LanguageWordsRec::Read(SFileImpl* file, const char* stringBuffer) {
    uint32_t tempwordIndices[1];

    if (!SFileReadTyped(file, &this->m_ID)
        | !SFileReadTyped(file, &this->m_languageID)
        | !SFileReadTyped(file, &tempwordIndices[0])) {
        return false;
    }

    if (stringBuffer) {
        this->m_word = &stringBuffer[tempwordIndices[0]];
    } else {
        this->m_word = "";
    }

    return true;
}
