#ifndef WOW_SOURCE_DB_REC_ITEMRANDOMSUFFIXREC_H
#define WOW_SOURCE_DB_REC_ITEMRANDOMSUFFIXREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

// Inferred name: enchantments of an ItemRandomSuffix.dbc record.
constexpr int32_t NUM_ITEM_RANDOM_SUFFIX_ENCHANTMENTS = 5;

class ItemRandomSuffixRec {
    public:
    int32_t m_id;
    const char* m_name;
    const char* m_internalName;
    int32_t m_enchantment [NUM_ITEM_RANDOM_SUFFIX_ENCHANTMENTS];
    int32_t m_allocationPct [NUM_ITEM_RANDOM_SUFFIX_ENCHANTMENTS];

    ItemRandomSuffixRec();
    ~ItemRandomSuffixRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 29;
    }

    static int32_t GetRowSize() {
        return 116;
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
