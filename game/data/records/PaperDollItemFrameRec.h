#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class PaperDollItemFrameRec {
    public:
    const char* m_ItemButtonName;
    const char* m_SlotIcon;
    int32_t m_SlotNumber;
    int32_t m_generatedID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\PaperDollItemFrame.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::RowNumber(&PaperDollItemFrameRec::m_generatedID),
            &PaperDollItemFrameRec::m_ItemButtonName,
            &PaperDollItemFrameRec::m_SlotIcon,
            &PaperDollItemFrameRec::m_SlotNumber);
    }
};
