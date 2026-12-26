#include "engine/graphics/device/vulkan/GrassRendererVulkan.h"
#include <algorithm>
#include "engine/base/Jobs.h"
#include "engine/graphics/device/GxPerf.h"
#include "engine/graphics/device/vulkan/BuildingRendererVulkan.h"
#include "engine/graphics/device/vulkan/DrawState.h"
#include "engine/graphics/device/vulkan/ScreenFogRendererVulkan.h"
#include "engine/graphics/device/vulkan/ScreenPassRendererVulkan.h"
#include "engine/graphics/device/vulkan/WorldRendererVulkan.h"

using namespace GxVk;

void GrassRendererVulkan::Create() {
    this->m_grass.Create(this->m_device.m_vk, this->m_device.m_frames, this->m_device.m_bindless, this->m_device.m_pipelines, this->m_device.m_translated);
}

bool GrassRendererVulkan::HasPrograms(const ModernPrograms::GrassSettings& settings) {
    JOBS_ASSERT_SERIAL();
    const bool isReady = this->m_device.m_context && this->m_grass.HasPrograms(settings, this->m_device.m_world->CurrentFormats());

    // The plants are drawn with the scene the buildings make ready for the picture.
    if (isReady) {
        this->m_device.m_buildings->ShareScene();
    }

    return isReady;
}

bool GrassRendererVulkan::CanRecord() {
    this->m_canRecord = this->m_device.m_context && this->m_device.m_world->CanRecord();
    return this->m_canRecord;
}

void GrassRendererVulkan::Clear() {
    JOBS_ASSERT_SERIAL();
    this->m_grass.Clear();
}

uint32_t GrassRendererVulkan::AddModel(const GrassModel& model) {
    JOBS_ASSERT_SERIAL();
    return this->CanRecord() ? this->m_grass.AddModel(model) : NONE;
}

uint32_t GrassRendererVulkan::AddChunk(const GrassChunkPlants& chunk) {
    JOBS_ASSERT_SERIAL();
    return this->CanRecord() ? this->m_grass.AddChunk(chunk) : NONE;
}

void GrassRendererVulkan::RemoveChunk(uint32_t chunk) {
    JOBS_ASSERT_SERIAL();
    this->m_grass.RemoveChunk(chunk);
}

bool GrassRendererVulkan::Prepare(const GrassView& view) {
    JOBS_ASSERT_SERIAL();

    if (!this->CanRecord()) {
        return false;
    }

    this->m_pictures.clear();

    for (CGxTex* const texture : view.pictures) {
        const CGxDeviceVulkan::Texture* const data = texture ? this->m_device.ITexture(texture) : nullptr;
        this->m_pictures.push_back(data ? data->slot : 0);
    }

    TargetFormats targets = this->m_device.m_world->CurrentFormats();
    ScreenPasses& passes = this->m_device.m_screenPasses->Passes();

    // The prepass has no plant. What reads its depth afterwards would take a blade for what is behind it: the fog over the screen, and the soft
    // edges of the water, the particles and the models. With a fog alone they would change as the last body of fog leaves the view.
    const bool isRead = this->m_device.m_screenFog->Grid().farEnd > 0.0f || this->m_device.m_screenPasses->FindViewDepth().picture;

    if (isRead && passes.IsReady() && targets.samples == VK_SAMPLE_COUNT_1_BIT && passes.LinearDepth().width == this->m_device.m_targets.width && passes.LinearDepth().height == this->m_device.m_targets.height) {
        targets.more[0] = passes.LinearDepth().format;
    }

    return this->m_grass.Prepare({ view, this->m_device.m_buildings->Buildings().Scene(), this->m_pictures }, targets);
}

void GrassRendererVulkan::Draw() {
    JOBS_ASSERT_SERIAL();
    const uint32_t parts = this->m_grass.PartCount();
    const VkCommandBuffer commands = parts ? this->m_device.m_frames.Commands() : VK_NULL_HANDLE;

    if (parts && this->m_grass.WritesDepth()) {
        this->m_device.IDepthBesideOpen(this->m_device.m_screenPasses->Passes());
    }

    for (uint32_t part = 0; part < parts; part++) {
        WorldPipeline states;
        states.culling = this->m_grass.IsOneSided(part);
        states.depthTest = true;
        states.depthWrite = true;

        if (!this->m_device.m_world->BeginStates(commands, states)) {
            break;
        }

        this->m_grass.Draw(commands, part);
        // The next draw of anything else binds its own.
        CGxDeviceVulkan::DrawState& state = *this->m_device.m_drawState;
        CGxDeviceVulkan::DrawState::Bound& bound = state.bound;
        bound.pipeline = VK_NULL_HANDLE;
        std::ranges::fill(bound.vertexBuffers, VkBuffer(VK_NULL_HANDLE));
        bound.indexBuffer = VK_NULL_HANDLE;
        bound.world = {};
        state.pushMin = 0;
        state.pushMax = sizeof(Push);
    }

    this->m_device.IDepthBesideClose();

#ifdef WOWDECOMP_DEBUG_FEATURES
    GxPerfAdd(GxPerf_Batches, parts);
#endif
}
