#include "engine/graphics/device/vulkan/GroundRendererVulkan.h"
#include <cstring>
#include "engine/base/Jobs.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/graphics/device/GxPerf.h"
#include "engine/graphics/device/vulkan/DrawState.h"
#include "engine/graphics/device/vulkan/PlayerGroundPrograms.h"
#include "engine/graphics/device/vulkan/WorldRendererVulkan.h"
#include "engine/storm/storm.h"

using namespace GxVk;

/// A file of the game, loose in its folder or from the archives, whatever the case of its name. SFile is made for any thread.
static bool ReadGameFile(const std::string& name, std::vector<std::byte>& bytes) {
    void* data = nullptr;
    uint32_t size = 0;

    if (!SFile::ReadFile(nullptr, name.c_str(), &data, &size, 0, 1, nullptr)) {
        return false;
    }

    bytes.resize(size);
    memcpy(bytes.data(), data, size);
    SFile::Unload(data);
    return true;
}

void GroundRendererVulkan::Create() {
    if (!this->m_players) {
        this->m_players = MakePlayerGroundPrograms(std::make_shared<TranslatedPrograms>(ReadGameFile, "Cache\\Vulkan\\Programs"));
        this->m_ground.SetPrograms(this->m_players);
    }

    this->m_ground.Create(this->m_device.m_vk, this->m_device.m_frames, this->m_device.m_bindless, this->m_device.m_pipelines,
        [](void* param, HTEXTURE texture, bool shown) { return static_cast<GroundRendererVulkan*>(param)->FindPicture(texture, shown); }, this);
}

GroundPicture GroundRendererVulkan::FindPicture(HTEXTURE texture, bool shown) {
    CGxTex* const gxTexture = this->m_find && texture ? this->m_find(texture) : nullptr;

    // One nobody has seen for a while may lose its first levels when memory is short.
    if (gxTexture && shown) {
        gxTexture->m_lastUsed.store(this->m_device.m_videoMemory.clock, std::memory_order_relaxed);
    }

    const CGxDeviceVulkan::Texture* const data = gxTexture ? this->m_device.ITexture(gxTexture) : nullptr;
    return data ? GroundPicture{ data->image.view, data->image.number } : GroundPicture();
}

void GroundRendererVulkan::SetTextures(FindTexture find) {
    JOBS_ASSERT_SERIAL();
    this->m_find = find;
}

void GroundRendererVulkan::UseOwnPrograms(bool own) {
    JOBS_ASSERT_SERIAL();

    if (own != this->m_ownAlone) {
        this->m_ownAlone = own;
        this->m_ground.SetPrograms(own ? nullptr : this->m_players);
    }
}

std::span<uint8_t> GroundRendererVulkan::Squares(uint32_t count) {
    JOBS_ASSERT_SERIAL();
    return this->m_ground.Squares(count);
}

void GroundRendererVulkan::ChunkMade(const GroundChunk& chunk) {
    JOBS_ASSERT_SERIAL();
    this->m_ground.ChunkMade(chunk);
}

void GroundRendererVulkan::ChunkGone(uint32_t number) {
    JOBS_ASSERT_SERIAL();
    this->m_ground.ChunkGone(number);
}

void GroundRendererVulkan::Clear() {
    JOBS_ASSERT_SERIAL();
    this->m_ground.Clear();
}

std::span<const uint32_t> GroundRendererVulkan::Prepare(const GroundView& view, std::span<const uint32_t> visible) {
    JOBS_ASSERT_SERIAL();
    GroundTables tables;
    this->m_targets = {};
    WorldRendererVulkan& world = *this->m_device.m_world;

    if (world.CanRecord()) {
        // The former view of the same submission has draws in the pass, and shares a block with this one.
        if (this->m_ground.HasViewInSubmission()) {
            this->m_device.IPassEnd();
        }

        tables.view = world.Tables().Resolve(view.view);
        tables.light = world.Tables().Resolve(view.light);
        tables.tables = tables.view ? world.Tables().Root() : 0;
        tables.layerSampler = world.GroundSampler(true);
        tables.clampSampler = world.GroundSampler(false);
        this->m_targets = world.CurrentFormats();
    }

    return this->m_ground.Prepare(view, tables, this->m_targets, visible);
}

bool GroundRendererVulkan::Draw() {
    JOBS_ASSERT_SERIAL();

    if (!this->m_ground.Kept()) {
        return true;
    }

    // The caller drew something between the two that ended the submission: it can draw its ground another way, but should not have to.
    STORM_ASSERT(this->m_ground.HasViewInSubmission());

    if (!this->m_ground.HasViewInSubmission() || this->m_targets != this->m_device.m_world->CurrentFormats()) {
        return false;
    }

    // The side the client's own ground shows, and its depth.
    WorldPipeline states;
    states.culling = 1;
    states.depthTest = true;
    states.depthWrite = true;
    states.depthFunc = GxCmp_LEqual;
    const VkCommandBuffer commands = this->m_device.m_frames.Commands();

    if (!this->m_device.m_world->BeginStates(commands, states)) {
        return false;
    }

    const uint32_t drawn = this->m_ground.Draw(commands);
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

    return drawn != 0;
}
