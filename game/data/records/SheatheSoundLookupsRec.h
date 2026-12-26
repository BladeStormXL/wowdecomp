#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class SheatheSoundLookupsRec {
    public:
    int32_t m_ID;
    int32_t m_classID;
    int32_t m_subclassID;
    int32_t m_material;
    int32_t m_checkMaterial;
    int32_t m_sheatheSound;
    int32_t m_unsheatheSound;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SheatheSoundLookups.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SheatheSoundLookupsRec::m_ID),
            &SheatheSoundLookupsRec::m_classID,
            &SheatheSoundLookupsRec::m_subclassID,
            &SheatheSoundLookupsRec::m_material,
            &SheatheSoundLookupsRec::m_checkMaterial,
            &SheatheSoundLookupsRec::m_sheatheSound,
            &SheatheSoundLookupsRec::m_unsheatheSound);
    }
};
