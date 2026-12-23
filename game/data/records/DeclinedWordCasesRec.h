#ifndef WOW_SOURCE_DB_REC_DECLINEDWORDCASESREC_H
#define WOW_SOURCE_DB_REC_DECLINEDWORDCASESREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class DeclinedWordCasesRec {
    public:
    int32_t m_id;
    int32_t m_declinedWordID;
    int32_t m_caseIndex;
    const char* m_declinedWord;

    DeclinedWordCasesRec();
    ~DeclinedWordCasesRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 4;
    }

    static int32_t GetRowSize() {
        return 16;
    }

    static bool NeedIDAssigned() {
        return false;
    }

    int32_t GetID() const {
        return this->m_id;
    }

    void SetID(int32_t id) {
        STORM_ASSERT(0);
    }
};

#endif
