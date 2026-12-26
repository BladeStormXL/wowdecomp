#pragma once

#include <array>
#include <deque>
#include <span>
#include <unordered_map>
#include <vector>
#include "engine/graphics/device/shader-translator/Interface.h"
#include "engine/graphics/device/vulkan/Frames.h"
#include "engine/graphics/device/vulkan/SlotRuns.h"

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
 *
 * Behind the slots of single images are those for runs: the programs of the ground find all the pictures of a chunk from one number, so
 * these need slots that follow each other. A program that keeps 16 bits for a slot cannot name them.
 */
class Bindless {
    public:
    static constexpr uint32_t MAX_IMAGES = 65536;
    /// For 4096 chunks of the longest run, 26: more than the farthest view shows.
    static constexpr uint32_t MAX_RUN_IMAGES = 4096 * 26;
    static constexpr uint32_t MAX_SAMPLERS = 1024;
    /// The slot of the opaque black texture; the white one has slot 0.
    static constexpr uint32_t BLACK_SLOT = GXVK_BLACK_SLOT;
    /// The stages of the push constants: vkCmdPushConstants has to name them all, whatever stage reads them.
    static constexpr VkShaderStageFlags PUSH_STAGES = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT;
    /// The vertex binding that reads zeros, above those of the draws: bound here, used by Pipelines.
    static constexpr uint32_t ZERO_BINDING = 8;
    /// The vertex binding whose stream steps by copy and not by vertex.
    static constexpr uint32_t INSTANCE_BINDING = 9;
    /// In the set of the records, for programs that find the lamps by themselves: the lamps, and a texel buffer with the lists of those
    /// that reach each part of the view.
    static constexpr uint32_t LAMPS_BINDING = 22;
    static constexpr uint32_t LAMP_CELLS_BINDING = 23;
    /// In the set of the records, for the programs of the occlusion that read what another counted: a texel buffer of whole numbers.
    static constexpr uint32_t COUNT_BINDING = 3;
    /// The set of what a pixel program writes, and in it the binding of that count as a storage texel buffer.
    static constexpr uint32_t WRITTEN_SET = 3;
    static constexpr uint32_t WRITTEN_COUNT_BINDING = 4;

    bool Create(Context& context, Frames& frames);
    void Destroy();

    /// Gives a view a slot; 0, the white texture, when all are taken. It is sampled in SHADER_READ_ONLY_OPTIMAL.
    uint32_t AddImage(VkImageView view);
    /// Frees a slot once the current submission has run.
    void RemoveImage(uint32_t slot);
    /**
     * Puts another view in a slot that keeps its number, for the few pictures the whole screen shares. It waits for the submissions
     * under way, which may read the slot: for a new size of the screen, not for every frame. Draws recorded since read the new view.
     */
    void ReplaceImage(uint32_t slot, VkImageView view);
    /**
     * Gives several views slots that follow each other. A slot costs nothing but its descriptor before it is given.
     *
     * @param views  each with the layout it is sampled in; none is null
     * @return the slot of the first, 0 when no such run is left
     */
    uint32_t AddRun(std::span<const VkDescriptorImageInfo> views);
    /// Frees a run once the current submission has run.
    void RemoveRun(uint32_t first, uint32_t count);
    /// The slots for runs that are free now.
    uint32_t RunSlotsLeft() { return this->m_runs.Left(*this->m_frames); }
    /// What slot 0 shows.
    VkImageView WhiteView() const { return this->m_white.view; }
    /// What BLACK_SLOT shows.
    VkImageView BlackView() const { return this->m_black.view; }

    /// The slot of a sampler, created the first time it is asked for.
    uint32_t Sampler(const SamplerDesc& desc);

    /// The pipeline layout of every pipeline: this set, and the push constants of engine/graphics/device/shader-translator/Interface.h.
    VkPipelineLayout Layout() const { return this->m_layout; }
    /// The first set of that layout and its push constants, for another layout they stay bound with.
    VkDescriptorSetLayout SetLayout() const { return this->m_setLayout; }
    static constexpr VkPushConstantRange PushRange() { return { PUSH_STAGES, 0, sizeof(Push) }; }
    /**
     * The layout of the pipelines whose draws find what they read in arrays of records: Layout, and behind it a set with one storage
     * buffer a stage (GroundRecords.h) and the two of the lamps. Whoever has no program that reads the lamps leaves theirs unwritten. The first set and the push constants are the same, so they stay bound from one to the other.
     */
    VkPipelineLayout RecordsLayout() const { return this->m_recordsLayout; }
    VkDescriptorSetLayout RecordsSetLayout() const { return this->m_recordsSetLayout; }
    /// The layout of set WRITTEN_SET of RecordsLayout. A draw whose programs write nothing binds no such set.
    VkDescriptorSetLayout WrittenSetLayout() const { return this->m_writtenSetLayout; }
    /// What a pool needs for this many sets of RecordsSetLayout.
    static constexpr std::array<VkDescriptorPoolSize, 2> RecordsPoolSizes(uint32_t sets) {
        return { { { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, sets * 3 }, { VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, sets * 2 } } };
    }
    /// Binds the set for draws and for compute, and the zeros of ZERO_BINDING: once for each command buffer.
    void Bind(VkCommandBuffer commands) const;

    private:
    /// The set, its pool and the two pipeline layouts. @param runImages  behind the single ones. @return false with nothing of it made
    bool CreateSet(uint32_t runImages);
    bool CreateRecordsLayout();
    void DestroySet();
    void WriteImages(uint32_t first, std::span<const VkDescriptorImageInfo> views);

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
    VkDescriptorSetLayout m_recordsSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_recordsLayout = VK_NULL_HANDLE;
    /// Set 2 of RecordsLayout, which has nothing.
    VkDescriptorSetLayout m_emptySetLayout = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_writtenSetLayout = VK_NULL_HANDLE;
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
    SlotRuns m_runs;
    std::vector<std::pair<SamplerDesc, VkSampler>> m_samplers;
};

} // namespace GxVk
