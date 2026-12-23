#ifndef WOW_SOURCE_DB_REC_ITEMGROUPSOUNDSREC_H
#define WOW_SOURCE_DB_REC_ITEMGROUPSOUNDSREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

// Inferred name: sounds of an ItemGroupSounds.dbc record.
constexpr int32_t NUM_ITEM_GROUP_SOUNDS = 4;

class ItemGroupSoundsRec {
    public:
    int32_t m_ID;
    int32_t m_sound [NUM_ITEM_GROUP_SOUNDS];

    ItemGroupSoundsRec();
    ~ItemGroupSoundsRec();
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
        return this->m_ID;
    }

    void SetID(int32_t id) {
        STORM_ASSERT(0);
    }
};

#endif
