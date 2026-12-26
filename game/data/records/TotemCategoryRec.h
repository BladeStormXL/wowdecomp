#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// TotemCategory.dbc row IDs the client names.
enum TOTEM_CATEGORY_ID : int32_t {
    TOTEM_CATEGORY_EARTH_TOTEM = 2,
    TOTEM_CATEGORY_AIR_TOTEM = 3,
    TOTEM_CATEGORY_FIRE_TOTEM = 4,
    TOTEM_CATEGORY_WATER_TOTEM = 5,
    TOTEM_CATEGORY_MASTER_TOTEM = 21,
};

class TotemCategoryRec {
    public:
    int32_t m_id;
    const char* m_name;
    int32_t m_totemCategoryType;
    int32_t m_totemCategoryMask;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\TotemCategory.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&TotemCategoryRec::m_id),
            Formats::Localised(&TotemCategoryRec::m_name),
            &TotemCategoryRec::m_totemCategoryType,
            &TotemCategoryRec::m_totemCategoryMask);
    }
};
