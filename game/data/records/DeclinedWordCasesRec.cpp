#include "game/data/records/DeclinedWordCasesRec.h"
#include "engine/blizzard-core/files/SFile2-Core.h"

DeclinedWordCasesRec::DeclinedWordCasesRec() = default;

DeclinedWordCasesRec::~DeclinedWordCasesRec() = default;

const char* DeclinedWordCasesRec::GetFilename() {
    return "DBFilesClient\\DeclinedWordCases.dbc";
}

bool DeclinedWordCasesRec::Read(SFileImpl* file, const char* stringBuffer) {
    uint32_t tempdeclinedWordIndices[1];

    if (!SFileReadTyped(file, &this->m_id)
        | !SFileReadTyped(file, &this->m_declinedWordID)
        | !SFileReadTyped(file, &this->m_caseIndex)
        | !SFileReadTyped(file, &tempdeclinedWordIndices[0])) {
        return false;
    }

    if (stringBuffer) {
        this->m_declinedWord = &stringBuffer[tempdeclinedWordIndices[0]];
    } else {
        this->m_declinedWord = "";
    }

    return true;
}
