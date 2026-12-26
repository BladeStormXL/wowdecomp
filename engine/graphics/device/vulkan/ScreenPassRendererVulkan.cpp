#include "engine/graphics/device/vulkan/ScreenPassRendererVulkan.h"
#include <cstdlib>
#include <windows.h>
#include "engine/base/Jobs.h"
#include "engine/graphics/device/vulkan/BuildingRendererVulkan.h"
#include "engine/graphics/device/vulkan/CGxDeviceVulkan.h"
#include "engine/graphics/device/vulkan/FarGroundRendererVulkan.h"
#include "engine/graphics/device/vulkan/GroundRendererVulkan.h"
#include "engine/graphics/device/vulkan/PlayerPrograms.h"
#include "engine/graphics/device/vulkan/WorldRendererVulkan.h"

using namespace GxVk;

void ScreenPassRendererVulkan::Create() {
    this->m_passes.Create(this->m_device.m_vk, this->m_device.m_frames, this->m_device.m_bindless, this->m_device.m_pipelines, this->m_device.m_translated);
}

void ScreenPassRendererVulkan::BeginView(bool depthFade) {
    this->m_viewDepthIn = 0;
    this->m_depthFade = depthFade;
}

ScreenPassRendererVulkan::ViewDepth ScreenPassRendererVulkan::FindViewDepth() const {
    return this->m_depthFade ? this->FindSceneDepth() : ViewDepth();
}

ScreenPassRendererVulkan::ViewDepth ScreenPassRendererVulkan::FindSceneDepth() const {
    if (!this->m_viewDepthIn || this->m_viewDepthIn != this->m_device.m_frames.Current()) {
        return {};
    }

    return { this->m_passes.ViewDepthSlot(), this->m_passes.NearestSampler() };
}

void ScreenPassRendererVulkan::Update() {
    this->m_passes.Update(std::chrono::steady_clock::now());
    this->m_hadViewDepth = this->m_hasViewDepth;
    this->m_hasViewDepth = false;
    this->m_hadSceneDepth = this->m_hasSceneDepth;
    this->m_hasSceneDepth = false;

    // The pictures may have gone: the ground would read their views in its next frame.
    if (this->m_device.m_ground) {
        this->m_device.m_ground->SetPassPictures(this->m_passes.MaskView(), this->m_passes.LightView());
    }
}

bool ScreenPassRendererVulkan::Prepare(const ModernPrograms::PassSettings& settings) {
    JOBS_ASSERT_SERIAL();
    CGxDeviceVulkan& device = this->m_device;
    const CGxDeviceVulkan::Targets& targets = device.m_targets;
    // The pictures are those of the screen: a view drawn into a texture has none.
    const bool isScreen = device.m_context && targets.backBuffer && targets.color.image == &device.m_color && targets.depth.image;
    bool isReady = isScreen && device.m_world->CanRecord() && this->m_passes.Prepare(this->m_passes.Possible(settings), targets.width, targets.height, targets.samples);

    if (isReady && !device.m_ground->PreparePrepass(device.IPrepassFormats(this->m_passes))) {
        // The colours would read pictures nothing was drawn into.
        this->m_passes.Hold();
        isReady = false;
    }

    if (isReady) {
        device.m_farGround->SetPrepassTargets(device.IPrepassFormats(this->m_passes));
    }

    device.m_ground->SetPassPictures(this->m_passes.MaskView(), this->m_passes.LightView());
    return isReady;
}

bool ScreenPassRendererVulkan::SharesDepth() const {
    return this->m_passes.IsReady() && !this->m_passes.HasOwnDepth();
}

bool ScreenPassRendererVulkan::Begin() {
    JOBS_ASSERT_SERIAL();

    if (!this->m_passes.IsReady() || !this->m_device.m_world->CanRecord()) {
        return false;
    }

    this->m_device.IPrepassOpen(this->m_passes);
    this->m_device.m_ground->DrawPrepass();
    this->m_device.m_farGround->DrawPrepass();
    return true;
}

void ScreenPassRendererVulkan::End(const ScreenPassFrame& frame) {
    JOBS_ASSERT_SERIAL();
    CGxDeviceVulkan& device = this->m_device;
    device.IPrepassClose();
    this->m_viewDepthIn = device.m_frames.Current();
    this->m_hasViewDepth = this->m_depthFade;
    this->m_hasSceneDepth = true;
    BuildingRendererVulkan& buildings = *device.m_buildings;
    Buildings& drawn = buildings.Buildings();
    const VkCommandBuffer commands = device.m_frames.Commands();
    ScreenPassView view;
    view.frame = frame.frame;
    view.view = ModernPrograms::ViewOf(frame.frame.frame.viewToClip);
    view.frame.frame.viewToClip = TurnOver(view.frame.frame.viewToClip);
    view.frame.frame.previousViewToClip = TurnOver(view.frame.frame.previousViewToClip);

    if (this->m_passes.Settings().shadowMaps && frame.sun.count) {
        // The maps the buildings of the view read. Without a building in view nobody has made them ready.
        if (!drawn.HasSunInSubmission()) {
            drawn.PrepareSunAlone(buildings.FindSunMaps(frame.sun));

            if (drawn.NeedsSunMaps()) {
                drawn.DrawSunMaps(commands);
            }
        }

        view.frame.shadowMaps = drawn.Sun().Slot();
        view.frame.shadowSampler = device.ISampler(GxTex_Linear, false, false, 1, true);
        view.shadows = drawn.Sun().Shadows(view.frame.frame);
    }

    view.lamps = frame.lamps;
    view.occlusion = frame.occlusion;
    this->m_passes.Draw(commands, view);
    device.IStateInvalidate();
}

ScreenPassUse ScreenPassRendererVulkan::Use() const {
    const ScreenPassCounts& counts = this->m_passes.Counts();
    return { this->m_passes.Bytes(), counts.occlusionDraws, counts.maskDraws, counts.lamps, this->m_passes.Waiting() };
}

#ifdef WOWDECOMP_DEBUG_FEATURES

void ScreenPassRendererVulkan::ShowForTools() {
    static const int s_shown = [] {
        char value[16] = {};
        const DWORD length = GetEnvironmentVariableA("WOW_VK_SHOW_PASS", value, sizeof(value));
        return length && length < sizeof(value) ? atoi(value) : -1;
    }();

    if (s_shown < 0 || s_shown >= static_cast<int>(ModernPrograms::PICTURES) || !this->m_device.m_context) {
        return;
    }

    this->m_device.IPassEnd();
    this->m_passes.CopyForTools(this->m_device.m_frames.Commands(), static_cast<ModernPrograms::Picture>(s_shown), this->m_device.m_color);
}

#endif
