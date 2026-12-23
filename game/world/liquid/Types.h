#ifndef WOW_SOURCE_LIQUIDSYSTEM_TYPES_H
#define WOW_SOURCE_LIQUIDSYSTEM_TYPES_H

#include <cstddef>
#include <cstdint>
#include "engine/math/CRange.h"

// On-disk MH2O vertex formats; runtime caches retain their native DWORD carriers.
enum LIQUID_VERTEX_FORMAT : uint16_t {
    LIQUID_VERTEX_HEIGHT_DEPTH = 0,
    LIQUID_VERTEX_HEIGHT_TEXCOORD = 1,
    LIQUID_VERTEX_DEPTH_ONLY = 2,
};

struct SMLiquidChunkDesc {
    uint32_t m_offsetInstances;
    uint32_t m_layerCount;
    uint32_t m_offsetAttributes;
};

struct SMLiquidInstance {
    uint16_t liquidType;
    LIQUID_VERTEX_FORMAT vertexFormat;
    CRange heightRange;
    uint8_t xOffset;
    uint8_t yOffset;
    uint8_t width;
    uint8_t height;
    uint32_t offsetExistsBitmap;
    uint32_t vtxOffset;
};

#endif
