#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class VideoHardwareRec {
    public:
    int32_t m_id;
    int32_t m_vendorID;
    int32_t m_deviceID;
    int32_t m_farclipIdx;
    int32_t m_terrainLODDistIdx;
    int32_t m_terrainShadowLOD;
    int32_t m_detailDoodadDensityIdx;
    int32_t m_detailDoodadAlpha;
    int32_t m_animatingDoodadIdx;
    int32_t m_trilinear;
    int32_t m_numLights;
    int32_t m_specularity;
    int32_t m_waterLODIdx;
    int32_t m_particleDensityIdx;
    int32_t m_unitDrawDistIdx;
    int32_t m_smallCullDistIdx;
    int32_t m_resolutionIdx;
    int32_t m_baseMipLevel;
    const char* m_oglOverrides;
    const char* m_d3DOverrides;
    int32_t m_fixLag;
    int32_t m_multisample;
    int32_t m_atlasdisable;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\VideoHardware.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&VideoHardwareRec::m_id),
            &VideoHardwareRec::m_vendorID,
            &VideoHardwareRec::m_deviceID,
            &VideoHardwareRec::m_farclipIdx,
            &VideoHardwareRec::m_terrainLODDistIdx,
            &VideoHardwareRec::m_terrainShadowLOD,
            &VideoHardwareRec::m_detailDoodadDensityIdx,
            &VideoHardwareRec::m_detailDoodadAlpha,
            &VideoHardwareRec::m_animatingDoodadIdx,
            &VideoHardwareRec::m_trilinear,
            &VideoHardwareRec::m_numLights,
            &VideoHardwareRec::m_specularity,
            &VideoHardwareRec::m_waterLODIdx,
            &VideoHardwareRec::m_particleDensityIdx,
            &VideoHardwareRec::m_unitDrawDistIdx,
            &VideoHardwareRec::m_smallCullDistIdx,
            &VideoHardwareRec::m_resolutionIdx,
            &VideoHardwareRec::m_baseMipLevel,
            &VideoHardwareRec::m_oglOverrides,
            &VideoHardwareRec::m_d3DOverrides,
            &VideoHardwareRec::m_fixLag,
            &VideoHardwareRec::m_multisample,
            &VideoHardwareRec::m_atlasdisable);
    }
};
