#ifndef ENGINE_SOURCE_GX_VULKAN_BINDLESS_H
#define ENGINE_SOURCE_GX_VULKAN_BINDLESS_H

#include <deque>
#include <unordered_map>
#include <vector>
#include "engine/graphics/device/vulkan/Frames.h"

namespace GxVk {

/**
 * How a texture is sampled.
 */
struct SamplerDesc {
    VkFilter mag = VK_FILTER_LINEAR;
    VkFilter min = VK_FILTER_LINEAR;
    VkSamplerMipmapMode mip = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    VkSamplerAddressMode wrapU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VkSamplerAddressMode wrapV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    /// 1: no anisotropy.
    uint32_t anisotropy = 1;
    /// False: only mip 0 is read (Direct3D's "no mip filter": the magnification filter still applies).
    bool mips = false;
    /// A depth texture read through a comparison (less or equal).
    bool compare = false;

    bool operator==(const SamplerDesc&) const = default;
};

/**
 * The one descriptor set of every draw: all sampled images (set 0, binding 0) and all samplers (binding 1), addressed by
 * slot. The first two slots of the images are 1x1 textures for a stage without one: white, and opaque black.
 */
class Bindless {
    public:
    static constexpr uint32_t MAX_IMAGES = 65536;
    static constexpr uint32_t MAX_SAMPLERS = 1024;
    /// The slot of the opaque black texture; the white one has slot 0.
    static constexpr uint32_t BLACK_SLOT = 1;
    /// The stages of the push constants: vkCmdPushConstants has to name them all, whatever stage reads them.
    static constexpr VkShaderStageFlags PUSH_STAGES = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT;
    /// The vertex binding that reads zeros, above those of the draws: bound here, used by Pipelines.
    static constexpr uint32_t ZERO_BINDING = 8;

    bool Create(Context& context, Frames& frames);
    void Destroy();

    /// Gives a view a slot; 0, the white texture, when all are taken. It is sampled in SHADER_READ_ONLY_OPTIMAL.
    uint32_t AddImage(VkImageView view);
    /// Frees a slot once the current submission has run.
    void RemoveImage(uint32_t slot);
    /// The slot of a sampler, created the first time it is asked for.
    uint32_t Sampler(const SamplerDesc& desc);

    /// The pipeline layout of every pipeline: this set, and the push constants of engine/graphics/device/shader-translator/Interface.h.
    VkPipelineLayout Layout() const { return this->m_layout; }
    /// Binds the set for draws and for compute, and the zeros of ZERO_BINDING: once for each command buffer.
    void Bind(VkCommandBuffer commands) const;

    private:
    static constexpr VkDeviceSize ZERO_BYTES = 16;

    struct FreeSlot {
        uint64_t submission;
        uint32_t slot;
    };

    Context* m_context = nullptr;
    Frames* m_frames = nullptr;
    VkDescriptorSetLayout m_setLayout = VK_NULL_HANDLE;
    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    VkDescriptorSet m_set = VK_NULL_HANDLE;
    VkPipelineLayout m_layout = VK_NULL_HANDLE;
    Image m_white;
    Image m_black;
    Buffer m_zeros;
    /// MAX_IMAGES and MAX_SAMPLERS, or what the GPU allows.
    uint32_t m_imageCapacity = 0;
    uint32_t m_samplerCapacity = 0;
    /// The log has said once that no slot is left.
    bool m_full = false;
    uint32_t m_imageCount = 0;
    std::deque<FreeSlot> m_freeSlots;
    std::vector<std::pair<SamplerDesc, VkSampler>> m_samplers;
};

} // namespace GxVk

#endif
