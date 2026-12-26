#include "engine/graphics/device/vulkan/FarGroundRendererVulkan.h"
#include "engine/base/Jobs.h"
#include "engine/graphics/device/GxPerf.h"
#include "engine/graphics/device/vulkan/DrawState.h"
#include "engine/graphics/device/vulkan/GroundRendererVulkan.h"
#include "engine/graphics/device/vulkan/WorldRendererVulkan.h"

using namespace GxVk;

namespace {

/// The side and the depth of the near ground.
WorldPipeline GroundStates() {
    WorldPipeline states;
    states.culling = 1;
    states.depthTest = true;
    states.depthWrite = true;
    states.depthFunc = GxCmp_LEqual;
    return states;
}

} // namespace

void FarGroundRendererVulkan::Create() {
    this->m_screenView = 0;
    this->m_ground.Create(this->m_device.m_vk, this->m_device.m_frames, this->m_device.m_bindless, this->m_device.m_pipelines, this->m_device.m_translated,
        [](void* param, HTEXTURE texture, bool shown) { return static_cast<FarGroundRendererVulkan*>(param)->FindPicture(texture, shown); }, this);
}

void FarGroundRendererVulkan::Update() {
    this->m_screenView = 0;
    this->m_ground.Update();
}

GroundPicture FarGroundRendererVulkan::FindPicture(HTEXTURE texture, bool shown) {
    CGxTex* const gxTexture = this->m_find && texture ? this->m_find(texture) : nullptr;

    // One nobody has seen for a while may lose its first levels when memory is short.
    if (gxTexture && shown) {
        gxTexture->m_lastUsed.store(this->m_device.m_videoMemory.clock, std::memory_order_relaxed);
    }

    const CGxDeviceVulkan::Texture* const data = gxTexture ? this->m_device.ITexture(gxTexture) : nullptr;
    return data ? GroundPicture{ data->image.view, data->image.number } : GroundPicture();
}

void FarGroundRendererVulkan::SetTextures(GroundRenderer::FindTexture find) {
    JOBS_ASSERT_SERIAL();
    this->m_find = find;
}

FarGroundRenderer::Programs FarGroundRendererVulkan::FindPrograms() {
    JOBS_ASSERT_SERIAL();
    return this->m_ground.FindPrograms();
}

bool FarGroundRendererVulkan::TileMade(uint32_t tile, const C3Vector& corner, HTEXTURE colours, HTEXTURE normals, std::span<const C3Vector> places, std::span<const uint16_t> indices) {
    JOBS_ASSERT_SERIAL();
    return this->m_ground.TileMade(tile, corner, colours, normals, places, indices);
}

void FarGroundRendererVulkan::TileGone(uint32_t tile) {
    JOBS_ASSERT_SERIAL();
    this->m_ground.TileGone(tile);
}

void FarGroundRendererVulkan::Clear() {
    JOBS_ASSERT_SERIAL();
    this->m_ground.Clear();
}

bool FarGroundRendererVulkan::IsReady(uint32_t tile) {
    JOBS_ASSERT_SERIAL();
    return this->m_ground.IsReady(tile);
}

uint32_t FarGroundRendererVulkan::Prepare(const GroundView& view, std::span<const FarGroundPiece> pieces) {
    JOBS_ASSERT_SERIAL();
    WorldRendererVulkan& world = *this->m_device.m_world;

    if (!world.CanRecord()) {
        return 0;
    }

    FarGroundTables tables;

    for (uint32_t i = 0; i < GROUND_SCREEN_PICTURES; i++) {
        tables.screenPictures[i] = this->m_device.m_ground->Ground().ScreenPictureSlot(static_cast<GroundScreenPicture>(i));
    }

    tables.clampSampler = world.MaterialSampler(false, false);
    const uint32_t made = this->m_ground.Prepare(view, tables, world.CurrentFormats(), pieces);

    if (view.screenPasses) {
        this->m_screenView = made;
    }

    return made;
}

void FarGroundRendererVulkan::Forget(uint32_t drawn) {
    CGxDeviceVulkan::DrawState& state = *this->m_device.m_drawState;
    CGxDeviceVulkan::DrawState::Bound& bound = state.bound;
    bound.pipeline = VK_NULL_HANDLE;
    bound.vertexBuffers[0] = VK_NULL_HANDLE;
    bound.indexBuffer = VK_NULL_HANDLE;
    bound.world = {};
    state.pushMin = 0;
    state.pushMax = sizeof(Push);
#ifdef WOWDECOMP_DEBUG_FEATURES
    GxPerfAdd(GxPerf_Batches, drawn);
#endif
}

bool FarGroundRendererVulkan::Draw(uint32_t view, bool afterPrepass) {
    JOBS_ASSERT_SERIAL();
    const TargetFormats* const targets = this->m_ground.TargetsOf(view);

    if (!targets || *targets != this->m_device.m_world->CurrentFormats()) {
        return false;
    }

    WorldPipeline states = GroundStates();

    // The prepass has written the depth of each tile, to the bit.
    if (afterPrepass && this->m_ground.IsInPrepass(view)) {
        states.depthWrite = false;
        states.depthFunc = GxCmp_Equal;
    }

    const VkCommandBuffer commands = this->m_device.m_frames.Commands();

    if (!this->m_device.m_world->BeginStates(commands, states)) {
        return false;
    }

    this->Forget(this->m_ground.Draw(commands, view));
    return true;
}

uint32_t FarGroundRendererVulkan::DrawPrepass() {
    JOBS_ASSERT_SERIAL();

    if (!this->m_screenView) {
        return 0;
    }

    const VkCommandBuffer commands = this->m_device.m_frames.Commands();

    if (!this->m_device.m_world->BeginStates(commands, GroundStates())) {
        return 0;
    }

    const uint32_t drawn = this->m_ground.DrawPrepass(commands, this->m_screenView);
    this->Forget(drawn);
    return drawn;
}
