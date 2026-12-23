#ifndef WOW_SOURCE_DB_REC_TRANSPORTROTATIONREC_H
#define WOW_SOURCE_DB_REC_TRANSPORTROTATIONREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class TransportRotationRec {
    public:
    int32_t m_id;
    int32_t m_gameObjectsID;
    int32_t m_TimeIndex;
    float m_rot [4];

    TransportRotationRec();
    ~TransportRotationRec();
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
        return this->m_id;
    }

    void SetID(int32_t id) {
        STORM_ASSERT(0);
    }
};

#endif
