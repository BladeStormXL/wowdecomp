#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class ObjectEffectPackageElemRec {
    public:
    int32_t m_id;
    int32_t m_objectEffectPackageID;
    int32_t m_objectEffectGroupID;
    int32_t m_stateType; // ENUM OBJECT_EFFECT_STATE

    static constexpr const char* STOCK_FILE = "DBFilesClient\\ObjectEffectPackageElem.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&ObjectEffectPackageElemRec::m_id),
            &ObjectEffectPackageElemRec::m_objectEffectPackageID,
            &ObjectEffectPackageElemRec::m_objectEffectGroupID,
            &ObjectEffectPackageElemRec::m_stateType);
    }
};
