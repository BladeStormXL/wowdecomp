#ifndef WOW_SOURCE_DB_REC_DEATHTHUDLOOKUPSREC_H
#define WOW_SOURCE_DB_REC_DEATHTHUDLOOKUPSREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class DeathThudLookupsRec {
    public:
    int32_t m_ID;
    int32_t m_SizeClass;
    int32_t m_TerrainTypeSoundID;
    int32_t m_SoundEntryID;
    int32_t m_SoundEntryIDWater;

    DeathThudLookupsRec();
    ~DeathThudLookupsRec();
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
        return this->m_ID;
    }

    void SetID(int32_t id) {
        STORM_ASSERT(0);
    }
};

#endif
