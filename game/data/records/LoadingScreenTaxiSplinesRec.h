#ifndef WOW_SOURCE_DB_REC_LOADINGSCREENTAXISPLINESREC_H
#define WOW_SOURCE_DB_REC_LOADINGSCREENTAXISPLINESREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class LoadingScreenTaxiSplinesRec {
    public:
    int32_t m_id;
    int32_t m_pathID;
    float m_locx [8];
    float m_locy [8];
    int32_t m_legIndex;

    LoadingScreenTaxiSplinesRec();
    ~LoadingScreenTaxiSplinesRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 19;
    }

    static int32_t GetRowSize() {
        return 76;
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
