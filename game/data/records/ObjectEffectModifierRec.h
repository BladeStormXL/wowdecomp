#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class ObjectEffectModifierRec {
    public:
    int32_t m_id;
    int32_t m_inputType; // CObjectEffectModifier::INPUT_TYPE
    int32_t m_mapType; // CObjectEffectModifier::MAP_TYPE
    int32_t m_outputType; // CObjectEffectModifier::OUTPUT_TYPE
    float m_param [4];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\ObjectEffectModifier.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&ObjectEffectModifierRec::m_id),
            &ObjectEffectModifierRec::m_inputType,
            &ObjectEffectModifierRec::m_mapType,
            &ObjectEffectModifierRec::m_outputType,
            &ObjectEffectModifierRec::m_param);
    }
};
