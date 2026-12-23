#ifndef WOW_SOURCE_DB_REC_BANKBAGSLOTPRICESREC_H
#define WOW_SOURCE_DB_REC_BANKBAGSLOTPRICESREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class BankBagSlotPricesRec {
    public:
    int32_t m_ID;
    int32_t m_Cost;

    BankBagSlotPricesRec();
    ~BankBagSlotPricesRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 2;
    }

    static int32_t GetRowSize() {
        return 8;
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
