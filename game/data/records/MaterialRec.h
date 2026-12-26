#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Material.dbc flags.
enum MATERIAL_FLAGS : int32_t {
    MATERIAL_FLAG_NONE  = 0x00000000,
    MATERIAL_FLAG_METAL = 0x00000001,
    MATERIAL_FLAG_PLATE = 0x00000002,
    MATERIAL_FLAG_CHAIN = 0x00000004,
};

class MaterialRec {
    public:
    int32_t m_id;
    MATERIAL_FLAGS m_flags;
    int32_t m_foleySoundID;
    int32_t m_sheatheSoundID;
    int32_t m_unsheatheSoundID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\Material.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&MaterialRec::m_id),
            &MaterialRec::m_flags,
            &MaterialRec::m_foleySoundID,
            &MaterialRec::m_sheatheSoundID,
            &MaterialRec::m_unsheatheSoundID);
    }
};
