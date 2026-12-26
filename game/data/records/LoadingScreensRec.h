#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"
#include <windows.h>

class LoadingScreensRec {
    public:
    int32_t m_id;
    const char* m_name;
    const char* m_fileName;
    BOOL m_hasWideScreen;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\LoadingScreens.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&LoadingScreensRec::m_id),
            &LoadingScreensRec::m_name,
            &LoadingScreensRec::m_fileName,
            &LoadingScreensRec::m_hasWideScreen);
    }
};
