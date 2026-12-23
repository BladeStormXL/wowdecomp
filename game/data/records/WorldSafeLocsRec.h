#ifndef WOW_SOURCE_DB_REC_WORLDSAFELOCSREC_H
#define WOW_SOURCE_DB_REC_WORLDSAFELOCSREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class WorldSafeLocsRec {
    public:
    int32_t m_ID;
    int32_t m_continent;
    float m_loc [3];
    const char* m_AreaName_lang;

    WorldSafeLocsRec();
    ~WorldSafeLocsRec();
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
        return this->m_ID;
    }

    void SetID(int32_t id) {
        STORM_ASSERT(0);
    }
};

#endif
