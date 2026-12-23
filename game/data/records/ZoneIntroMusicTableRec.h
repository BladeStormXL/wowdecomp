#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class ZoneIntroMusicTableRec {
    public:
    int32_t m_id;
    const char* m_name;
    int32_t m_soundID;
    int32_t m_priority;
    int32_t m_minDelayMinutes;

    ZoneIntroMusicTableRec();
    ~ZoneIntroMusicTableRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 5;
    }

    static int32_t GetRowSize() {
        return 20;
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
