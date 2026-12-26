#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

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

    static constexpr const char* STOCK_FILE = "DBFilesClient\\Cfg_Categories.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&Cfg_CategoriesRec::m_id),
            &Cfg_CategoriesRec::m_localeMask,
            &Cfg_CategoriesRec::m_createCharsetMask,
            &Cfg_CategoriesRec::m_flags,
            Formats::Localised(&Cfg_CategoriesRec::m_name));
    }
};
