#include "game/data/records/DeclinedWordRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

DeclinedWordRec::DeclinedWordRec() = default;

DeclinedWordRec::~DeclinedWordRec() = default;

const char* DeclinedWordRec::GetFilename() {
    return "DBFilesClient\\DeclinedWord.dbc";
}

bool DeclinedWordRec::Read(SFileImpl* file, const char* stringBuffer) {
    uint32_t tempwordIndices[1];

    if (!SFileReadTyped(file, &this->m_id)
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
