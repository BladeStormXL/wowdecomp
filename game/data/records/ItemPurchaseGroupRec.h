#ifndef WOW_SOURCE_DB_REC_ITEMPURCHASEGROUPREC_H
#define WOW_SOURCE_DB_REC_ITEMPURCHASEGROUPREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

// Inferred name: items of an ItemPurchaseGroup.dbc record.
constexpr int32_t NUM_ITEM_PURCHASE_GROUP_ITEMS = 8;

class ItemPurchaseGroupRec {
    public:
    int32_t m_id;
    int32_t m_itemID [NUM_ITEM_PURCHASE_GROUP_ITEMS];
    const char* m_name;

    ItemPurchaseGroupRec();
    ~ItemPurchaseGroupRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 26;
    }

    static int32_t GetRowSize() {
        return 104;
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
