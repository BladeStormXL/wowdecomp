#include "engine/graphics/device/vulkan/BendingRendererVulkan.h"
#include "engine/base/Jobs.h"
#include "engine/graphics/device/GxPerf.h"
#include "engine/graphics/device/vulkan/CGxDeviceVulkan.h"
#include "engine/graphics/device/vulkan/PlayerPrograms.h"
#include "engine/graphics/device/vulkan/ScreenPassRendererVulkan.h"
#include "engine/graphics/device/vulkan/WorldRendererVulkan.h"
#include "engine/graphics/device/world-programs/Records.h"

using namespace GxVk;

void BendingRendererVulkan::Create() {
    this->m_pass.Create(this->m_device.m_vk, this->m_device.m_frames, this->m_device.m_bindless, this->m_device.m_pipelines, this->m_device.m_translated);
}

void BendingRendererVulkan::Update() {
    this->m_pass.Update(std::chrono::steady_clock::now());
}

bool BendingRendererVulkan::CanDraw() const {
    const CGxDeviceVulkan::Targets& targets = this->m_device.m_targets;
    // A small scene is drawn into a texture: there is nothing behind its particles that would bend.
    return this->m_device.m_context && targets.backBuffer && targets.color.image == &this->m_device.m_color && this->m_device.m_world->CanRecord();
}

BendingRenderer::State BendingRendererVulkan::Find(const ModernPrograms::BendSettings& settings) {
    if (!this->CanDraw()) {
        return State::Refused;
    }

    ModernPrograms::BendHas has;
    has.viewDepth = this->m_device.m_screenPasses->FindViewDepth().picture != 0;

    switch (this->m_pass.Find(settings, has, this->m_device.m_world->CurrentFormats())) {
        case BendingPass::State::Ready:
            return State::Ready;

        case BendingPass::State::Loading:
            return State::Loading;

        default:
            return State::Refused;
    }
}

uint32_t BendingRendererVulkan::Draw(const BendingView& view) {
    JOBS_ASSERT_SERIAL();
    CGxDeviceVulkan& device = this->m_device;

    if (view.emitters.empty() || !this->CanDraw()) {
        return 0;
    }

    WorldRendererVulkan& world = *device.m_world;
    this->m_draws.clear();

    for (const BendingEmitter& emitter : view.emitters) {
        // One whose picture went away since its corners were written is left out.
        if (const uint32_t slot = world.Tables().TextureSlot(emitter.texture & GXVK_TEXTURE_NUMBER_MASK)) {
            this->m_draws.push_back({ emitter.firstVertex, emitter.vertexCount, { slot, emitter.clampU, emitter.clampV } });
        }
    }

    const ScreenPassRendererVulkan::ViewDepth depth = device.m_screenPasses->FindViewDepth();
    BendingPicture picture;
    picture.frame = view.frame;
    picture.frame.frame.viewToClip = TurnOver(picture.frame.frame.viewToClip);
    picture.frame.frame.width = device.m_targets.width;
    picture.frame.frame.height = device.m_targets.height;
    picture.frame.frame.layerSampler = world.MaterialSampler(true, true);
    picture.frame.frame.clampSampler = world.GroundSampler(false);
    picture.frame.clampUSampler = world.MaterialSampler(false, true);
    picture.frame.clampVSampler = world.MaterialSampler(true, false);
    picture.frame.clampBothSampler = world.MaterialSampler(false, false);
    // Slot 0 holds a picture whatever happens, and only the registers no program reads name it.
    picture.frame.black = 0;
    picture.frame.viewDepth = depth.picture;
    picture.frame.nearestSampler = depth.picture ? depth.sampler : picture.frame.frame.clampSampler;
    picture.scene = { world.CurrentFormats(), device.m_targets.width, device.m_targets.height, device.IViewport(), device.IScissor() };
    picture.vertices = view.vertices;
    picture.draws = this->m_draws;
    ModernPrograms::BendHas has;
    has.viewDepth = depth.picture != 0;
    has.underLiquid = view.underLiquid;

    if (!this->m_pass.Prepare(view.settings, has, picture)) {
        return 0;
    }

    device.IPassEnd();
    const VkCommandBuffer commands = device.m_frames.Commands();
    this->m_pass.DrawHeights(commands, { device.m_targets.depth.image, device.m_targets.depth.layer });
    this->m_pass.CopyScene(commands, device.IBackBufferSource(), 0);
    device.IStateInvalidate();
    WorldPipeline states;
    states.culling = 0;
    states.depthTest = false;
    states.depthWrite = false;

    if (!world.BeginStates(commands, states)) {
        return 0;
    }

    this->m_pass.Apply(commands);
    device.IStateInvalidate();

#ifdef WOWDECOMP_DEBUG_FEATURES
    GxPerfAdd(GxPerf_Batches, static_cast<int32_t>(this->m_draws.size()) + 1);
    GxPerfAdd(GxPerf_Primitives, static_cast<int32_t>(view.vertices.size() / 3) + 1);
#endif
    return static_cast<uint32_t>(this->m_draws.size());
}
