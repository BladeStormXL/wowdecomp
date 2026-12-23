#ifndef WOW_SOURCE_DB_REC_LFGDUNGEONGROUPREC_H
#define WOW_SOURCE_DB_REC_LFGDUNGEONGROUPREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class LfgDungeonGroupRec {
    public:
    int32_t m_id;
    const char* m_name;
    int32_t m_orderIndex;
    int32_t m_parentGroupID;
    int32_t m_typeID;

    LfgDungeonGroupRec();
    ~LfgDungeonGroupRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 21;
    }

    static int32_t GetRowSize() {
        return 84;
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
