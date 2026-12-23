#ifndef WOW_SOURCE_DB_REC_ITEMSETREC_H
#define WOW_SOURCE_DB_REC_ITEMSETREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

// Inferred name: set bonus spells of an ItemSet.dbc record.
constexpr int32_t NUM_ITEM_SET_SPELLS = 8;

// Inferred name: items of an ItemSet.dbc record.
constexpr int32_t NUM_ITEM_SET_ITEMS = 17;

class ItemSetRec {
    public:
    int32_t m_id;
    const char* m_name;
    int32_t m_itemID [NUM_ITEM_SET_ITEMS];
    int32_t m_setSpellID [NUM_ITEM_SET_SPELLS];
    int32_t m_setThreshold [NUM_ITEM_SET_SPELLS];
    int32_t m_requiredSkill;
    int32_t m_requiredSkillRank;

    ItemSetRec();
    ~ItemSetRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 53;
    }

    static int32_t GetRowSize() {
        return 212;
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
