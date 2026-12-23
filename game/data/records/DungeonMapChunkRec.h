#ifndef WOW_SOURCE_DB_REC_DUNGEONMAPCHUNKREC_H
#define WOW_SOURCE_DB_REC_DUNGEONMAPCHUNKREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class DungeonMapChunkRec {
    public:
    int32_t m_id;
    int32_t m_mapID;
    int32_t m_wmogroupID;
    int32_t m_dungeonMapID;
    float m_minZ;

    DungeonMapChunkRec();
    ~DungeonMapChunkRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 5;
    }

    static int32_t GetRowSize() {
        return 20;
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
