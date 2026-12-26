#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Socket colors, as item socket masks and GemProperties m_type; bit i matches s_socketColorNames[i].
enum SOCKET_COLOR : int32_t {
    SOCKET_COLOR_META = 0x1,
    SOCKET_COLOR_RED = 0x2,
    SOCKET_COLOR_YELLOW = 0x4,
    SOCKET_COLOR_BLUE = 0x8,
};

// Number of SOCKET_COLOR bits.
constexpr int32_t NUM_SOCKET_COLORS = 4;

class GemPropertiesRec {
    public:
    int32_t m_id;
    int32_t m_enchantID;
    int32_t m_maxcountInv;
    int32_t m_maxcountItem;
    int32_t m_type; // SOCKET_COLOR

    static constexpr const char* STOCK_FILE = "DBFilesClient\\GemProperties.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&GemPropertiesRec::m_id),
            &GemPropertiesRec::m_enchantID,
            &GemPropertiesRec::m_maxcountInv,
            &GemPropertiesRec::m_maxcountItem,
            &GemPropertiesRec::m_type);
    }
};
