#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class StationeryRec {
    public:
    enum STATIONERY_FLAGS : int32_t {
        DEFAULT = 1,
    };

    int32_t m_id;
    int32_t m_itemID;
    const char* m_texture;
    int32_t m_flags;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\Stationery.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&StationeryRec::m_id),
            &StationeryRec::m_itemID,
            &StationeryRec::m_texture,
            &StationeryRec::m_flags);
    }
};
