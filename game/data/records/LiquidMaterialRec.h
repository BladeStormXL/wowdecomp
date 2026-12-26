#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// LiquidMaterial.dbc flags tested by the client.
enum LIQUID_MATERIAL_FLAGS : int32_t {
    LIQUID_MATERIAL_FLAG_NONE = 0x0,
    // Copied into Liquid::CMaterialSettings::m_transparent.
    LIQUID_MATERIAL_FLAG_TRANSPARENT = 0x1,
};

// LiquidMaterial.dbc IDs, named after the Liquid::CMaterial class CMaterialBank creates for each.
enum LIQUID_MATERIAL_ID : int32_t {
    LIQUID_MATERIAL_WATER = 1,
    LIQUID_MATERIAL_MAGMA = 2,
    LIQUID_MATERIAL_PROCEDURAL_WATER = 3,
};

class LiquidMaterialRec {
    public:
    int32_t m_id;
    int32_t m_lvf;
    int32_t m_flags; // LIQUID_MATERIAL_FLAGS

    static constexpr const char* STOCK_FILE = "DBFilesClient\\LiquidMaterial.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&LiquidMaterialRec::m_id),
            &LiquidMaterialRec::m_lvf,
            &LiquidMaterialRec::m_flags);
    }
};
