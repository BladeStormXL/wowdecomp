#ifndef WOW_SOURCE_DB_REC_FACTIONGROUPREC_H
#define WOW_SOURCE_DB_REC_FACTIONGROUPREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class FactionGroupRec {
    public:
    int32_t m_ID;
    int32_t m_maskID;
    const char* m_internalName;
    const char* m_name_lang;

    FactionGroupRec();
    ~FactionGroupRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 20;
    }

    static int32_t GetRowSize() {
        return 80;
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
