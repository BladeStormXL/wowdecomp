#ifndef WOW_SOURCE_DB_REC_STATIONERYREC_H
#define WOW_SOURCE_DB_REC_STATIONERYREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class StationeryRec {
    public:
    enum STATIONERY_FLAGS : int32_t {
        DEFAULT = 1,
    };

    int32_t m_id;
    int32_t m_itemID;
    const char* m_texture;
    int32_t m_flags;

    StationeryRec();
    ~StationeryRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 4;
    }

    static int32_t GetRowSize() {
        return 16;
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
