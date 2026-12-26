#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class LfgDungeonGroupRec {
    public:
    int32_t m_id;
    const char* m_name;
    int32_t m_orderIndex;
    int32_t m_parentGroupID;
    int32_t m_typeID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\LfgDungeonGroup.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&LfgDungeonGroupRec::m_id),
            Formats::Localised(&LfgDungeonGroupRec::m_name),
            &LfgDungeonGroupRec::m_orderIndex,
            &LfgDungeonGroupRec::m_parentGroupID,
            &LfgDungeonGroupRec::m_typeID);
    }
};
