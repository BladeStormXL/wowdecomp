#ifndef WOW_SOURCE_DB_REC_TAXINODESREC_H
#define WOW_SOURCE_DB_REC_TAXINODESREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class TaxiNodesRec {
    public:
    int32_t m_ID;
    int32_t m_ContinentID;
    float m_pos [3];
    const char* m_Name_lang;
    int32_t m_mountCreatureID [2];

    TaxiNodesRec();
    ~TaxiNodesRec();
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
        return this->m_ID;
    }

    void SetID(int32_t id) {
        STORM_ASSERT(0);
    }
};

#endif
