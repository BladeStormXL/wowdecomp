#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// CurrencyCategory.dbc flags; meaning unknown, the currency list sorts flagged categories last.
enum CURRENCY_CATEGORY_FLAGS : int32_t {
    CURRENCY_CATEGORY_FLAG_NONE = 0x0,
    CURRENCY_CATEGORY_FLAG_UNKNOWN_1 = 0x1,
};

class CurrencyCategoryRec {
    public:
    int32_t m_id;
    int32_t m_flags; // CURRENCY_CATEGORY_FLAGS
    const char* m_name;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\CurrencyCategory.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&CurrencyCategoryRec::m_id),
            &CurrencyCategoryRec::m_flags,
            Formats::Localised(&CurrencyCategoryRec::m_name));
    }
};
