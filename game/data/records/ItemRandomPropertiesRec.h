#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Enchantments of an ItemRandomProperties.dbc record.
constexpr int32_t NUM_ITEM_RANDOM_PROPERTY_ENCHANTMENTS = 5;

class ItemRandomPropertiesRec {
    public:
    int32_t m_id;
    const char* m_name;
    int32_t m_enchantment [NUM_ITEM_RANDOM_PROPERTY_ENCHANTMENTS];
    const char* m_nameLang;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\ItemRandomProperties.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&ItemRandomPropertiesRec::m_id),
            &ItemRandomPropertiesRec::m_name,
            &ItemRandomPropertiesRec::m_enchantment,
            Formats::Localised(&ItemRandomPropertiesRec::m_nameLang));
    }
};
