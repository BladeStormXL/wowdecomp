#ifndef WOW_SOURCE_DB_REC_GMSURVEYCURRENTSURVEYREC_H
#define WOW_SOURCE_DB_REC_GMSURVEYCURRENTSURVEYREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class GMSurveyCurrentSurveyRec {
    public:
    int32_t m_id;
    int32_t m_gmsurveyID;

    GMSurveyCurrentSurveyRec();
    ~GMSurveyCurrentSurveyRec();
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
        return this->m_id;
    }

    void SetID(int32_t id) {
        STORM_ASSERT(0);
    }
};

#endif
