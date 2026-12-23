#ifndef WOW_SOURCE_DB_REC_SHEATHESOUNDLOOKUPSREC_H
#define WOW_SOURCE_DB_REC_SHEATHESOUNDLOOKUPSREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class SheatheSoundLookupsRec {
    public:
    int32_t m_ID;
    int32_t m_classID;
    int32_t m_subclassID;
    int32_t m_material;
    int32_t m_checkMaterial;
    int32_t m_sheatheSound;
    int32_t m_unsheatheSound;

    SheatheSoundLookupsRec();
    ~SheatheSoundLookupsRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 7;
    }

    static int32_t GetRowSize() {
        return 28;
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
