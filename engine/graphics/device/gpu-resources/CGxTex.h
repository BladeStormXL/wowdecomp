#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include "engine/graphics/device/gpu-resources/Types.h"
#include "engine/graphics/device/gpu-resources/CGxTexFlags.h"
#include "engine/graphics/device/Types.h"
#include "engine/storm/stpl.h"
#include "engine/math/geometry/CiRect.h"

class CGxTex;

using GxTexUserFunc = void (*)(EGxTexCommand command, uint32_t width, uint32_t height, uint32_t depth, uint32_t mipLevel, void* userArg, uint32_t& texelStrideInBytes, const void*& texels);

struct CGxTexParms {
    EGxTexTarget target;
    uint32_t width;
    uint32_t height;
    uint32_t depth;
    EGxTexFormat format;
    EGxTexFormat dataFormat;
    CGxTexFlags flags;
    void* userArg;
    GxTexUserFunc userFunc;
};

class CGxTex {
    public:
    CiRect m_updateRect;
    int16_t m_updatePlaneMin;
    int16_t m_updatePlaneMax;
    uint32_t m_width;
    uint32_t m_height;
    uint32_t m_depth;
    EGxTexTarget m_target;
    EGxTexFormat m_format;
    EGxTexFormat m_dataFormat;
    CGxTexFlags m_flags;
    void* m_userArg;
    GxTexUserFunc m_userFunc;
    void* m_apiSpecificData;
    void* m_apiSpecificData2;
    TSLink<CGxTex> m_link;
    TSLink<CGxTex> m_link2;
    /// When a draw last asked for it (GxVideoMemory::clock). Not told for the draws that name it in a record: see CGxDevice::TexIdleTime.
    std::atomic<uint32_t> m_lastUsed;
    /// CGxDevice::m_frameCount when its texels were last changed, or when it was last made the target of draws.
    int32_t m_writtenFrame;
    /// What the records of the world name it by, once one does (WorldRenderer::TextureWord); 0 before.
    uint32_t m_number;
    /// It waits in the renderer's list of the textures whose image changed: it is there once at most.
    bool m_numberChanged;
    /// How many of its largest levels its image does without, to spare video memory (CGxDevice::TexSetDroppedLevels).
    uint8_t m_droppedLevels;
    int8_t m_char58;
    int8_t m_char59;
    int8_t m_needsUpdate;
    int8_t m_needsCreation;
    int8_t m_needsFlagUpdate;
    int8_t m_char5D;
    uint16_t m_pad;

    CGxTex(EGxTexTarget target, uint32_t width, uint32_t height, uint32_t depth, EGxTexFormat format, EGxTexFormat dataFormat, CGxTexFlags flags, void* userArg, GxTexUserFunc userFunc, const char* name);
    ~CGxTex();
};
