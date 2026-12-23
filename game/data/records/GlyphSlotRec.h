#ifndef WOW_SOURCE_DB_REC_GLYPHSLOTREC_H
#define WOW_SOURCE_DB_REC_GLYPHSLOTREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class GlyphSlotRec {
    public:
    int32_t m_id;
    int32_t m_type;
    int32_t m_tooltip;

    GlyphSlotRec();
    ~GlyphSlotRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 3;
    }

    static int32_t GetRowSize() {
        return 12;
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
