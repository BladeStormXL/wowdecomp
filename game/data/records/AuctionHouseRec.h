#ifndef WOW_SOURCE_DB_REC_AUCTIONHOUSEREC_H
#define WOW_SOURCE_DB_REC_AUCTIONHOUSEREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class AuctionHouseRec {
    public:
    int32_t m_id;
    int32_t m_factionID;
    int32_t m_depositRate;
    int32_t m_consignmentRate;
    const char* m_name;

    AuctionHouseRec();
    ~AuctionHouseRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 21;
    }

    static int32_t GetRowSize() {
        return 84;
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
