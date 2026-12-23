#pragma once

#include <array>
#include <cstdint>
#include <span>
#include "engine/graphics/device/world-programs/Records.h"

class CM2Lighting;

/**
 * A light setting of the models, with its point lights, as the renderer's records hold them: in the space of the view.
 */
struct M2LightRecord {
    GxVk::LightGpu light = {};
    std::array<GxVk::LocalLightGpu, 4> locals = {};
    uint32_t localCount = 0;

    /// For WorldRenderer::AddLight.
    std::span<const GxVk::LocalLightGpu> Locals() const { return std::span(this->locals).first(this->localCount); }
};

/**
 * What the programs of the game are given of a light setting (CShaderEffect::SetLocalLighting and SetFogParams). A setting
 * without a fog has one that hides nothing. The rule and the shadows are the caller's.
 *
 * @param lighting  its sun and its lights are ready (CameraSpace, SetupSunlight)
 */
M2LightRecord MakeLightRecord(const CM2Lighting& lighting);
