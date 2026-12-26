#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class LfgDungeonExpansionRec {
    public:
    int32_t m_id;
    int32_t m_lfgID;
    int32_t m_expansionLevel;
    int32_t m_randomID;
    int32_t m_hardLevelMin;
    int32_t m_hardLevelMax;
    int32_t m_targetLevelMin;
    int32_t m_targetLevelMax;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\LfgDungeonExpansion.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&LfgDungeonExpansionRec::m_id),
            &LfgDungeonExpansionRec::m_lfgID,
            &LfgDungeonExpansionRec::m_expansionLevel,
            &LfgDungeonExpansionRec::m_randomID,
            &LfgDungeonExpansionRec::m_hardLevelMin,
            &LfgDungeonExpansionRec::m_hardLevelMax,
            &LfgDungeonExpansionRec::m_targetLevelMin,
            &LfgDungeonExpansionRec::m_targetLevelMax);
    }
};
