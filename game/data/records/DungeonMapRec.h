#ifndef WOW_SOURCE_DB_REC_DUNGEONMAPREC_H
#define WOW_SOURCE_DB_REC_DUNGEONMAPREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"
#include "engine/math/CRange.h"

class SFileImpl;

class DungeonMapRec {
    public:
    int32_t m_id;
    int32_t m_mapID;
    int32_t m_floorIndex;
    CRange m_boundsX;
    CRange m_boundsY;
    int32_t m_parentWorldMapID;

    DungeonMapRec();
    ~DungeonMapRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 8;
    }

    static int32_t GetRowSize() {
        return 32;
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
