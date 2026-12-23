#ifndef WOW_SOURCE_DB_REC_CINEMATICCAMERAREC_H
#define WOW_SOURCE_DB_REC_CINEMATICCAMERAREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class CinematicCameraRec {
    public:
    int32_t m_ID;
    const char* m_model;
    int32_t m_soundID;
    float m_origin [3];
    float m_originFacing;

    CinematicCameraRec();
    ~CinematicCameraRec();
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
