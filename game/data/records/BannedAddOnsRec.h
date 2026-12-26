#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// BannedAddOns.dbc flags: only an entry with the flag is matched.
enum BANNED_ADDON_FLAGS : int32_t {
    BANNED_ADDON_FLAG_NONE = 0x0,
    BANNED_ADDON_FLAG_ACTIVE = 0x1,
};

class BannedAddOnsRec {
    public:
    int32_t m_id;
    int32_t m_nameMd5 [4];
    int32_t m_versionMd5 [4];
    int32_t m_lastModified;
    int32_t m_flags; // BANNED_ADDON_FLAGS

    static constexpr const char* STOCK_FILE = "DBFilesClient\\BannedAddOns.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&BannedAddOnsRec::m_id),
            &BannedAddOnsRec::m_nameMd5,
            &BannedAddOnsRec::m_versionMd5,
            &BannedAddOnsRec::m_lastModified,
            &BannedAddOnsRec::m_flags);
    }
};
