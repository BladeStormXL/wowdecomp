#ifndef WOW_SOURCE_DB_REC_ITEMEXTENDEDCOSTREC_H
#define WOW_SOURCE_DB_REC_ITEMEXTENDEDCOSTREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

// Required-item columns per ItemExtendedCost.dbc record (inferred name).
static const uint32_t MAX_ITEM_EXTENDED_COST_ITEMS = 5;

class ItemExtendedCostRec {
    public:
    int32_t m_id;
    int32_t m_honorPoints;
    int32_t m_arenaPoints;
    int32_t m_arenaBracket;
    int32_t m_itemID [MAX_ITEM_EXTENDED_COST_ITEMS];
    int32_t m_itemCount [MAX_ITEM_EXTENDED_COST_ITEMS];
    int32_t m_requiredArenaRating;
    int32_t m_itemPurchaseGroup;

    ItemExtendedCostRec();
    ~ItemExtendedCostRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 16;
    }

    static int32_t GetRowSize() {
        return 64;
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
