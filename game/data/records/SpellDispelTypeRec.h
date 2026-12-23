#ifndef WOW_SOURCE_DB_REC_SPELLDISPELTYPEREC_H
#define WOW_SOURCE_DB_REC_SPELLDISPELTYPEREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class SpellDispelTypeRec {
    public:
    int32_t m_ID;
    const char* m_name_lang;
    int32_t m_mask;
    int32_t m_immunityPossible;
    const char* m_internalName;

    SpellDispelTypeRec();
    ~SpellDispelTypeRec();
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
        return this->m_ID;
    }

    void SetID(int32_t id) {
        STORM_ASSERT(0);
    }
};

#endif
