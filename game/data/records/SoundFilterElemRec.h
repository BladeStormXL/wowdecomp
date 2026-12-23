#ifndef WOW_SOURCE_DB_REC_SOUNDFILTERELEMREC_H
#define WOW_SOURCE_DB_REC_SOUNDFILTERELEMREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

enum SI2_DSP_TYPE : int32_t;

class SFileImpl;

class SoundFilterElemRec {
    public:
    int32_t m_id;
    int32_t m_soundFilterID;
    int32_t m_orderIndex;
    SI2_DSP_TYPE m_filterType;
    float m_params [9];

    SoundFilterElemRec();
    ~SoundFilterElemRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 13;
    }

    static int32_t GetRowSize() {
        return 52;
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
