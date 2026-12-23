#ifndef WOW_SOURCE_DB_REC_CFG_CATEGORIESREC_H
#define WOW_SOURCE_DB_REC_CFG_CATEGORIESREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

// Cfg_Categories.dbc flags tested by the client.
enum CFG_CATEGORY_FLAGS : int32_t {
    CFG_CATEGORY_FLAG_NONE       = 0x00000000,
    // Is(Invalid)TournamentRealmCategory.
    CFG_CATEGORY_FLAG_TOURNAMENT = 0x00000001,
};

class Cfg_CategoriesRec {
    public:
    int32_t m_id;
    int32_t m_localeMask;
    int32_t m_createCharsetMask;
    int32_t m_flags; // CFG_CATEGORY_FLAGS
    const char* m_name;

    Cfg_CategoriesRec();
    ~Cfg_CategoriesRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 21;
    }

    static int32_t GetRowSize() {
        return 84;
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
