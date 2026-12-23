#ifndef WOW_SOURCE_DB_REC_CHARSTARTOUTFITREC_H
#define WOW_SOURCE_DB_REC_CHARSTARTOUTFITREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

// Inferred name: items of a CharStartOutfit.dbc record.
constexpr int32_t NUM_CHAR_START_OUTFIT_ITEMS = 24;

class CharStartOutfitRec {
    public:
    int32_t m_ID;
    int8_t m_raceID;
    int8_t m_classID;
    int8_t m_sexID;
    int8_t m_outfitID;
    int32_t m_ItemID [NUM_CHAR_START_OUTFIT_ITEMS];
    int32_t m_DisplayItemID [NUM_CHAR_START_OUTFIT_ITEMS];
    int32_t m_InventoryType [NUM_CHAR_START_OUTFIT_ITEMS];

    CharStartOutfitRec();
    ~CharStartOutfitRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 77;
    }

    static int32_t GetRowSize() {
        return 296;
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
