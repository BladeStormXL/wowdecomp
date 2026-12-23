#ifndef WOW_SOURCE_DB_REC_SCALINGSTATDISTRIBUTIONREC_H
#define WOW_SOURCE_DB_REC_SCALINGSTATDISTRIBUTIONREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

// Inferred name: length of ScalingStatDistributionRec::m_statID and m_bonus.
constexpr int32_t NUM_SCALING_STAT_DISTRIBUTION_STATS = 10;

class ScalingStatDistributionRec {
    public:
    int32_t m_id;
    int32_t m_statID [NUM_SCALING_STAT_DISTRIBUTION_STATS];
    int32_t m_bonus [NUM_SCALING_STAT_DISTRIBUTION_STATS];
    int32_t m_maxlevel;

    ScalingStatDistributionRec();
    ~ScalingStatDistributionRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 22;
    }

    static int32_t GetRowSize() {
        return 88;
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
