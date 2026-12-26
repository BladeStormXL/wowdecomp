#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Startup_Strings.dbc record IDs, named after each record's m_name.
enum STARTUP_STRING_ID : int32_t {
    STARTUP_STRING_NONE = 0, // ClientPostClose: no message box
    MSG_TITLE_WOW = 1,
    MSG_GX_INIT_FAILED = 3,
    MSG_HW_UNSUPPORTED = 4,
    MSG_HW_CHANGED = 5,
    MSG_GLUEXML_UI_CORRUPT = 9,
    MSG_FRAMEXML_UI_CORRUPT = 10,
    MSG_GX_NO_DEVICE = 11,
    MSG_REMOTE_DESKTOP = 12,
};

class Startup_StringsRec {
    public:
    int32_t m_id;
    const char* m_name;
    const char* m_message;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\Startup_Strings.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&Startup_StringsRec::m_id),
            &Startup_StringsRec::m_name,
            Formats::Localised(&Startup_StringsRec::m_message));
    }
};
