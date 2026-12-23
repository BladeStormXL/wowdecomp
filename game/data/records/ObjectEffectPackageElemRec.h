#ifndef WOW_SOURCE_DB_REC_OBJECTEFFECTPACKAGEELEMREC_H
#define WOW_SOURCE_DB_REC_OBJECTEFFECTPACKAGEELEMREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class ObjectEffectPackageElemRec {
    public:
    int32_t m_id;
    int32_t m_objectEffectPackageID;
    int32_t m_objectEffectGroupID;
    int32_t m_stateType; // ENUM OBJECT_EFFECT_STATE

    ObjectEffectPackageElemRec();
    ~ObjectEffectPackageElemRec();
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
