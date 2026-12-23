#ifndef WOW_SOURCE_DB_REC_SPELLVISUALEFFECTNAMEREC_H
#define WOW_SOURCE_DB_REC_SPELLVISUALEFFECTNAMEREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class SpellVisualEffectNameRec {
    public:
    int32_t m_ID;
    const char* m_name;
    const char* m_fileName; // max 259 bytes: strcpy into a 260-byte path
    float m_areaEffectSize;
    float m_scale;
    float m_minAllowedScale;
    float m_maxAllowedScale;

    SpellVisualEffectNameRec();
    ~SpellVisualEffectNameRec();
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
