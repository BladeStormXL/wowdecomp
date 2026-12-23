#ifndef WOW_SOURCE_DB_REC_ATTACKANIMKITSREC_H
#define WOW_SOURCE_DB_REC_ATTACKANIMKITSREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class AttackAnimKitsRec {
    public:
    int32_t m_ID;
    int32_t m_ItemSubclassID;
    int32_t m_AnimTypeID;
    int32_t m_AnimFrequency;
    int32_t m_WhichHand;

    AttackAnimKitsRec();
    ~AttackAnimKitsRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 5;
    }

    static int32_t GetRowSize() {
        return 20;
    }

    static bool NeedIDAssigned() {
        return false;
    }

    int32_t GetID() const {
        return this->m_ID;
    }

    void SetID(int32_t id) {
        STORM_ASSERT(0);
    }
};

#endif
