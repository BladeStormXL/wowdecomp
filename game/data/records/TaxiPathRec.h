#ifndef WOW_SOURCE_DB_REC_TAXIPATHREC_H
#define WOW_SOURCE_DB_REC_TAXIPATHREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class TaxiPathRec {
    public:
    int32_t m_ID;
    int32_t m_FromTaxiNode;
    int32_t m_ToTaxiNode;
    int32_t m_Cost;

    TaxiPathRec();
    ~TaxiPathRec();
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
        return this->m_ID;
    }

    void SetID(int32_t id) {
        STORM_ASSERT(0);
    }
};

#endif
