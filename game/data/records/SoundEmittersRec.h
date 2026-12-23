#ifndef WOW_SOURCE_DB_REC_SOUNDEMITTERSREC_H
#define WOW_SOURCE_DB_REC_SOUNDEMITTERSREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class SoundEmittersRec {
    public:
    int32_t m_id;
    float m_position [3];
    float m_direction [3];
    int32_t m_soundEntryAdvancedID;
    int32_t m_mapID;
    const char* m_name;

    SoundEmittersRec();
    ~SoundEmittersRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 10;
    }

    static int32_t GetRowSize() {
        return 40;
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
