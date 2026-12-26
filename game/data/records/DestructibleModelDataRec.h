#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class DestructibleModelDataRec {
    public:
    int32_t m_id;
    int32_t m_state0ImpactEffectDoodadSet;
    int32_t m_state0AmbientDoodadSet;
    int32_t m_state1WMO;
    int32_t m_state1DestructionDoodadSet;
    int32_t m_state1ImpactEffectDoodadSet;
    int32_t m_state1AmbientDoodadSet;
    int32_t m_state2WMO;
    int32_t m_state2DestructionDoodadSet;
    int32_t m_state2ImpactEffectDoodadSet;
    int32_t m_state2AmbientDoodadSet;
    int32_t m_state3WMO;
    int32_t m_state3InitDoodadSet;
    int32_t m_state3AmbientDoodadSet;
    int32_t m_ejectDirection;
    int32_t m_repairGroundFx;
    int32_t m_doNotHighlight;
    int32_t m_healEffect;
    int32_t m_healEffectSpeed;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\DestructibleModelData.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&DestructibleModelDataRec::m_id),
            &DestructibleModelDataRec::m_state0ImpactEffectDoodadSet,
            &DestructibleModelDataRec::m_state0AmbientDoodadSet,
            &DestructibleModelDataRec::m_state1WMO,
            &DestructibleModelDataRec::m_state1DestructionDoodadSet,
            &DestructibleModelDataRec::m_state1ImpactEffectDoodadSet,
            &DestructibleModelDataRec::m_state1AmbientDoodadSet,
            &DestructibleModelDataRec::m_state2WMO,
            &DestructibleModelDataRec::m_state2DestructionDoodadSet,
            &DestructibleModelDataRec::m_state2ImpactEffectDoodadSet,
            &DestructibleModelDataRec::m_state2AmbientDoodadSet,
            &DestructibleModelDataRec::m_state3WMO,
            &DestructibleModelDataRec::m_state3InitDoodadSet,
            &DestructibleModelDataRec::m_state3AmbientDoodadSet,
            &DestructibleModelDataRec::m_ejectDirection,
            &DestructibleModelDataRec::m_repairGroundFx,
            &DestructibleModelDataRec::m_doNotHighlight,
            &DestructibleModelDataRec::m_healEffect,
            &DestructibleModelDataRec::m_healEffectSpeed);
    }
};
