#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

enum ITEM_CLASS : int32_t;

class ItemSubClassMaskRec {
    public:
    ITEM_CLASS m_classID;
    int32_t m_mask;
    const char* m_name;
    int32_t m_generatedID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\ItemSubClassMask.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::RowNumber(&ItemSubClassMaskRec::m_generatedID),
            &ItemSubClassMaskRec::m_classID,
            &ItemSubClassMaskRec::m_mask,
            Formats::Localised(&ItemSubClassMaskRec::m_name));
    }
};
