#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class NameGenRec {
    public:
    int32_t m_id;
    const char* m_name;
    int32_t m_raceID;
    int32_t m_sex;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\NameGen.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&NameGenRec::m_id),
            &NameGenRec::m_name,
            &NameGenRec::m_raceID,
            &NameGenRec::m_sex);
    }
};
