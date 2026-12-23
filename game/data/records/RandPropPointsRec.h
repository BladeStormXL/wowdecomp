#ifndef WOW_SOURCE_DB_REC_RANDPROPPOINTSREC_H
#define WOW_SOURCE_DB_REC_RANDPROPPOINTSREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

// Inferred name: points per quality of a RandPropPoints.dbc record.
constexpr int32_t NUM_RAND_PROP_POINTS = 5;

class RandPropPointsRec {
    public:
    int32_t m_id;
    int32_t m_epic [NUM_RAND_PROP_POINTS];
    int32_t m_superior [NUM_RAND_PROP_POINTS];
    int32_t m_good [NUM_RAND_PROP_POINTS];

    RandPropPointsRec();
    ~RandPropPointsRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 16;
    }

    static int32_t GetRowSize() {
        return 64;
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
