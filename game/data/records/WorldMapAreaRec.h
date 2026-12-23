#ifndef WOW_SOURCE_DB_REC_WORLDMAPAREAREC_H
#define WOW_SOURCE_DB_REC_WORLDMAPAREAREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class WorldMapAreaRec {
    public:
    int32_t m_ID;
    int32_t m_mapID;
    int32_t m_areaID;
    const char* m_areaName;
    float m_locLeft;
    float m_locRight;
    float m_locTop;
    float m_locBottom;
    int32_t m_displayMapID;
    int32_t m_defaultDungeonFloor;
    int32_t m_parentWorldMapID;

    WorldMapAreaRec();
    ~WorldMapAreaRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 11;
    }

    static int32_t GetRowSize() {
        return 44;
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
