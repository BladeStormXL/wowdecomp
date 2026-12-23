#ifndef WOW_SOURCE_DB_REC_TALENTTABREC_H
#define WOW_SOURCE_DB_REC_TALENTTABREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class TalentTabRec {
    public:
    int32_t m_id;
    const char* m_name;
    int32_t m_spellIconID;
    int32_t m_raceMask;
    int32_t m_classMask;
    int32_t m_categoryEnumID;
    int32_t m_orderIndex;
    const char* m_backgroundFile;

    TalentTabRec();
    ~TalentTabRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 24;
    }

    static int32_t GetRowSize() {
        return 96;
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
