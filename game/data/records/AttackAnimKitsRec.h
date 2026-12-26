#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class AttackAnimKitsRec {
    public:
    int32_t m_ID;
    int32_t m_ItemSubclassID;
    int32_t m_AnimTypeID;
    int32_t m_AnimFrequency;
    int32_t m_WhichHand;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\AttackAnimKits.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&AttackAnimKitsRec::m_ID),
            &AttackAnimKitsRec::m_ItemSubclassID,
            &AttackAnimKitsRec::m_AnimTypeID,
            &AttackAnimKitsRec::m_AnimFrequency,
            &AttackAnimKitsRec::m_WhichHand);
    }
};
