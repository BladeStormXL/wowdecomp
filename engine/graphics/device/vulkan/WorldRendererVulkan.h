#pragma once

#include <atomic>
#include <deque>
#include <mutex>
#include "engine/graphics/device/WorldRenderer.h"
#include "engine/graphics/device/vulkan/WorldPipelines.h"
#include "engine/graphics/device/vulkan/WorldTables.h"

class CGxDeviceVulkan;

/**
 * Draws the world in the passes of the Vulkan device: with its command buffer, its targets and its buffers, between its draws.
 *
 * It lives as long as the device object. What it has on the GPU is made and destroyed with each device; materials, the numbers
 * of the textures and the pipelines that were asked for outlive it.
 */
class WorldRendererVulkan final : public WorldRenderer {
    public:
    explicit WorldRendererVulkan(CGxDeviceVulkan& device) : m_device(device) {}

    bool Create();
    void Destroy();
    /// After the present.
    void EndFrame();
    /// The back buffer was made again: where the player waits already, so do the pipelines nothing can be drawn without.
    void BackBufferChanged();

    /// The bones of the models, which the client's own draws read there too.
    GxVk::WorldTables& Tables() { return this->m_tables; }

    /// The image or the texels of a texture that has a number are no longer those the next draw needs.
    void TextureChanged(CGxTex* texture);
    void TextureDestroyed(CGxTex* texture);
    /// WorldTables::MarkTextures.
    void MarkTextures(uint32_t time) { this->m_tables.MarkTextures(time); }
    /// WorldTables::LastUse.
    uint32_t LastUse(uint32_t texture) { return this->m_tables.LastUse(texture); }
    /// How all the textures of the world are sampled, whatever their own flags say.
    void SetTextureFilter(EGxTexFilter filter, uint32_t anisotropy);

    // For the ground and the newer buildings, which have their own pipelines and buffers.
    /// Opens the command buffer and brings the tables up to date. @return false when nothing can be drawn
    bool CanRecord();
    /// Those the next draw goes to.
    GxVk::TargetFormats CurrentFormats() const;
    /**
     * Opens the pass and records the dynamic states that differ from those of the command buffer. The states it shares with the
     * client's draws are dirty for them afterwards.
     *
     * @return false when there is no pass to draw in
     */
    bool BeginStates(VkCommandBuffer commands, const WorldPipeline& pipeline);
    /// The slot of the sampler of its layers, which repeat, or of its weights, which do not.
    uint32_t GroundSampler(bool repeats) const;
    /// That of the pictures of a material, by the axes along which they repeat.
    uint32_t MaterialSampler(bool wrapU, bool wrapV) const;

    uint32_t AddView(const GxVk::ViewGpu& view) override;
    uint32_t AddShadow(const GxVk::ShadowGpu& shadow) override;
    uint32_t AddLight(const GxVk::LightGpu& light, std::span<const GxVk::LocalLightGpu> locals) override;
    uint32_t AddLights(std::span<GxVk::LightGpu> lights, std::span<const GxVk::LocalLightGpu> locals) override;
    uint32_t AddObjects(std::span<const GxVk::ObjectGpu> objects) override;
    uint32_t AddParameters(std::span<const C4Vector> rows) override;
    uint32_t AddInstances(std::span<const GxVk::InstanceGpu> instances) override;
    bool AddParticles(ParticleRoom& room, uint32_t particles, uint32_t emitters) override;
    bool IsCurrent(const ParticleRoom& room) const override;
    uint32_t NumberInRecord(uint32_t number) const override;
    MaterialNumber CreateMaterial(const GxVk::MaterialGpu& material) override;
    void ReplaceMaterial(MaterialNumber& number, const GxVk::MaterialGpu& material) override;
    void DestroyMaterial(MaterialNumber number) override;
    ParticleStyleNumber CreateParticleStyle(std::span<const GxVk::ParticleRowGpu> rows) override;
    void DestroyParticleStyle(ParticleStyleNumber number) override;
    uint32_t TextureWord(CGxTex* texture) override;
    bool PreparePipeline(const WorldPipeline& pipeline, bool standsIn) override;
    void StartPipelines() override;
    void FinishStandIns() override;
    bool CanDraw(const WorldPipeline& pipeline) override;
    bool DrawWorld(const WorldDraw& draw, uint32_t firstInstance, uint32_t count) override;
    UnreadyDraws Unready() const override { return this->m_unready; }
    void CountLeftOut(uint32_t draws) override { this->m_unready.leftOut += draws; }
    void CountWithoutProgram(uint32_t draws) override { this->m_unready.withoutProgram += draws; }
    bool DrawParticles(const ParticleDraw& draw, uint32_t firstCommand, uint32_t count) override;
    bool JoinsParticles() const override;

    private:
    /**
     * The first part of a draw: all that may record an upload or close the pass.
     *
     * @param standIn  WorldDraw::standIn
     * @param push  its view, as the programs know it, and its pass; gets where the tables are
     * @return the pipeline, or null when nothing can be drawn
     */
    VkPipeline Prepare(const WorldPipeline& pipeline, std::optional<uint32_t> standIn, GxVk::WorldPush& push);
    /**
     * The second part: BeginStates, then the pipeline and the push constants.
     *
     * @param blendFactor  of GxBlend_ConstantAlpha
     * @return false when there is no pass to draw in
     */
    bool Begin(VkCommandBuffer commands, VkPipeline handle, const WorldPipeline& pipeline, const GxVk::WorldPush& push, float blendFactor);
    void SyncTextures();
    /// With m_textureMutex held.
    void AddChanged(CGxTex* texture);
    void SetSamplers();
    GxVk::TargetFormats BackBufferFormats() const;

    CGxDeviceVulkan& m_device;
    GxVk::WorldTables m_tables;
    GxVk::WorldPipelines m_pipelines;
    UnreadyDraws m_unready;

    /// Over the numbers of the textures and the list.
    std::mutex m_textureMutex;
    std::deque<CGxTex*> m_changedTextures;
    /// The list has something: without it a draw takes no lock.
    std::atomic<bool> m_texturesChanged = false;

    EGxTexFilter m_filter = GxTex_LinearMipLinear;
    uint32_t m_anisotropy = 1;
};
