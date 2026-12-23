#pragma once

#include "engine/graphics/device/Types.h"
#include "engine/graphics/device/shader-translator/Interface.h"
#include "engine/graphics/device/vulkan/Vk.h"

namespace GxVk {

// What the client's blends, comparisons and vertex attributes are for Vulkan.

inline constexpr VkBlendFactor SOURCE_BLENDS[GxBlends_Last] = {
    VK_BLEND_FACTOR_ONE,
    VK_BLEND_FACTOR_ONE,
    VK_BLEND_FACTOR_SRC_ALPHA,
    VK_BLEND_FACTOR_SRC_ALPHA,
    VK_BLEND_FACTOR_DST_COLOR,
    VK_BLEND_FACTOR_DST_COLOR,
    VK_BLEND_FACTOR_DST_COLOR,
    VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
    VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
    VK_BLEND_FACTOR_SRC_ALPHA,
    VK_BLEND_FACTOR_ONE,
    VK_BLEND_FACTOR_CONSTANT_COLOR,
};

inline constexpr VkBlendFactor DESTINATION_BLENDS[GxBlends_Last] = {
    VK_BLEND_FACTOR_ZERO,
    VK_BLEND_FACTOR_ZERO,
    VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
    VK_BLEND_FACTOR_ONE,
    VK_BLEND_FACTOR_ZERO,
    VK_BLEND_FACTOR_SRC_COLOR,
    VK_BLEND_FACTOR_ONE,
    VK_BLEND_FACTOR_ONE,
    VK_BLEND_FACTOR_ZERO,
    VK_BLEND_FACTOR_ZERO,
    VK_BLEND_FACTOR_ONE,
    VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR,
};

/// The first two blends replace what is there.
constexpr bool Blends(uint32_t blend) {
    return blend >= GxBlend_Alpha && blend < GxBlends_Last;
}

inline constexpr VkCompareOp COMPARES[GxCmps_Last] = { VK_COMPARE_OP_LESS_OR_EQUAL, VK_COMPARE_OP_EQUAL, VK_COMPARE_OP_GREATER_OR_EQUAL, VK_COMPARE_OP_LESS };

inline constexpr uint32_t ATTRIBUTE_LOCATIONS[GxVAs_Last] = {
    GXVK_INPUT_POSITION,
    GXVK_INPUT_BLENDWEIGHT,
    GXVK_INPUT_BLENDINDICES,
    GXVK_INPUT_NORMAL,
    GXVK_INPUT_COLOR0,
    GXVK_INPUT_COLOR0 + 1,
    GXVK_INPUT_TEXCOORD0,
    GXVK_INPUT_TEXCOORD0 + 1,
    GXVK_INPUT_TEXCOORD0 + 2,
    GXVK_INPUT_TEXCOORD0 + 3,
    GXVK_INPUT_TEXCOORD0 + 4,
    GXVK_INPUT_TEXCOORD0 + 5,
    GXVK_INPUT_TEXCOORD0 + 6,
    GXVK_INPUT_TEXCOORD0 + 7,
};

inline constexpr VkFormat ATTRIBUTE_FORMATS[GxVertexAttribTypes_Last] = {
    VK_FORMAT_B8G8R8A8_UNORM,
    VK_FORMAT_R8G8B8A8_USCALED,
    VK_FORMAT_R8G8B8A8_UNORM,
    VK_FORMAT_R32G32_SFLOAT,
    VK_FORMAT_R32G32B32_SFLOAT,
    VK_FORMAT_R16G16_SSCALED,
    VK_FORMAT_R32_SFLOAT,
};

} // namespace GxVk
