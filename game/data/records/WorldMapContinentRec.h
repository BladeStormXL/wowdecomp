#ifndef WOW_SOURCE_DB_REC_WORLDMAPCONTINENTREC_H
#define WOW_SOURCE_DB_REC_WORLDMAPCONTINENTREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class WorldMapContinentRec {
    public:
    int32_t m_ID;
    int32_t m_mapID;
    int32_t m_leftBoundary;
    int32_t m_rightBoundary;
    int32_t m_topBoundary;
    int32_t m_bottomBoundary;
    float m_continentOffset [2];
    float m_scale;
    float m_taxiMin [2];
    float m_taxiMax [2];
    int32_t m_worldMapID;

    WorldMapContinentRec();
    ~WorldMapContinentRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 14;
    }

    static int32_t GetRowSize() {
        return 56;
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
