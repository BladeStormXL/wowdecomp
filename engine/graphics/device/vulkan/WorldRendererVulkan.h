#ifndef ENGINE_SOURCE_GX_VULKAN_WORLDRENDERERVULKAN_H
#define ENGINE_SOURCE_GX_VULKAN_WORLDRENDERERVULKAN_H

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

    /// The bones of the models, which the client's own draws read there too.
    GxVk::WorldTables& Tables() { return this->m_tables; }

    /// The image or the texels of a texture that has a number are no longer those the next draw needs.
    void TextureChanged(CGxTex* texture);
    void TextureDestroyed(CGxTex* texture);
    /// How all the textures of the world are sampled, whatever their own flags say.
    void SetTextureFilter(EGxTexFilter filter, uint32_t anisotropy);

    uint32_t AddView(const GxVk::ViewGpu& view) override;
    uint32_t AddShadow(const GxVk::ShadowGpu& shadow) override;
    uint32_t AddLight(const GxVk::LightGpu& light, std::span<const GxVk::LocalLightGpu> locals) override;
    uint32_t AddObjects(std::span<const GxVk::ObjectGpu> objects) override;
    uint32_t AddParameters(std::span<const C4Vector> rows) override;
    uint32_t AddInstances(std::span<const GxVk::InstanceGpu> instances) override;
    MaterialNumber CreateMaterial(const GxVk::MaterialGpu& material) override;
    void ReplaceMaterial(MaterialNumber& number, const GxVk::MaterialGpu& material) override;
    void DestroyMaterial(MaterialNumber number) override;
    uint32_t TextureWord(CGxTex* texture) override;
    bool PreparePipeline(const WorldPipeline& pipeline) override;
    void DrawWorld(const WorldDraw& draw, uint32_t firstInstance, uint32_t count) override;

    private:
    void SyncTextures();
    /// With m_textureMutex held.
    void AddChanged(CGxTex* texture);
    void SetSamplers();
    GxVk::TargetFormats BackBufferFormats() const;

    CGxDeviceVulkan& m_device;
    GxVk::WorldTables m_tables;
    GxVk::WorldPipelines m_pipelines;

    /// Over the numbers of the textures and the list.
    std::mutex m_textureMutex;
    std::deque<CGxTex*> m_changedTextures;
    /// The list has something: without it a draw takes no lock.
    std::atomic<bool> m_texturesChanged = false;

    EGxTexFilter m_filter = GxTex_LinearMipLinear;
    uint32_t m_anisotropy = 1;
};

#endif
