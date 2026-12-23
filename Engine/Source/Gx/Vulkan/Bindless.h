#ifndef ENGINE_SOURCE_GX_VULKAN_BINDLESS_H
#define ENGINE_SOURCE_GX_VULKAN_BINDLESS_H

#include <deque>
#include <unordered_map>
#include <vector>
#include "Engine/Source/Gx/Vulkan/Frames.h"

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
 * slot. Slot 0 of the images is a white 1x1 texture, for a stage without one.
 */
class Bindless {
    public:
    static constexpr uint32_t MAX_IMAGES = 65536;
    static constexpr uint32_t MAX_SAMPLERS = 1024;

    bool Create(Context& context, Frames& frames);
    void Destroy();

    uint32_t AddImage(VkImageView view);
    /// Frees a slot once the current submission has run.
    void RemoveImage(uint32_t slot);
    /// The slot of a sampler, created the first time it is asked for.
    uint32_t Sampler(const SamplerDesc& desc);

    /// The pipeline layout of every pipeline: this set, and the push constants of Translator/Interface.h.
    VkPipelineLayout Layout() const { return this->m_layout; }
    void Bind(VkCommandBuffer commands) const;

    private:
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
    uint32_t m_imageCount = 0;
    std::deque<FreeSlot> m_freeSlots;
    std::vector<std::pair<SamplerDesc, VkSampler>> m_samplers;
};

} // namespace GxVk

#endif
