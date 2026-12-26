#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>
#include "engine/graphics/device/modern-programs/EdgeSmoothing.h"
#include "engine/graphics/device/vulkan/Bindless.h"
#include "engine/graphics/device/vulkan/Frames.h"
#include "engine/graphics/device/vulkan/GroundPipelines.h"

namespace GxVk {

class TranslatedPrograms;

/**
 * The compute programs that smooth the edges of a picture (modern-programs/EdgeSmoothing.h): their pipelines, the buffers they work in,
 * and the order they run in. The picture is written in place.
 *
 * It takes no memory before the first Prepare that finds all its pipelines. Nothing waits for a program. On the main thread.
 */
class SmoothingPass {
    public:
    /// How long the buffers are kept without a picture to smooth.
    static constexpr std::chrono::seconds KEPT_FOR{ 10 };
    /// What a picture is made with to be smoothed.
    static constexpr VkImageUsageFlags PICTURE_USAGE = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;

    SmoothingPass() = default;
    ~SmoothingPass() { this->Destroy(); }
    SmoothingPass(const SmoothingPass&) = delete;
    SmoothingPass& operator=(const SmoothingPass&) = delete;

    void Create(Context& context, Frames& frames, Bindless& bindless, Pipelines& pipelines, std::shared_ptr<TranslatedPrograms> programs);
    /// The card is done with everything.
    void Destroy();
    /// Once a frame, after its draws: the memory goes some seconds after the last Prepare that wanted it.
    void Update(std::chrono::steady_clock::time_point now);
    /// The memory goes now. The pipelines stay.
    void Leave();

    /**
     * What the card lacks for a picture of this format and size, for a log. Null when it has everything.
     */
    const char* Lacks(VkFormat format, uint32_t width, uint32_t height) const;

    /**
     * Whether the programs of these settings are there: they are asked for by the first call. No memory is taken.
     */
    bool HasPipelines(const ModernPrograms::SmoothingSettings& settings, uint32_t width, uint32_t height);

    /**
     * Makes the buffers for a picture, which waits for the card at a new size or for another picture, and for no frame after it.
     *
     * @param picture  one sample a pixel, one level, made with PICTURE_USAGE
     * @return whether Draw is to be called: all that the settings ask for is ready
     */
    bool Prepare(const ModernPrograms::SmoothingSettings& settings, const Image& picture);

    /**
     * Smooths the picture of the last Prepare, which said yes for this submission, outside of a pass. The compute pipeline, its sets
     * after the first one and the push constants are others afterwards.
     */
    void Draw(VkCommandBuffer commands, Image& picture);

    VkDeviceSize Bytes() const { return this->m_bytes; }
    /// Programs and pipelines asked for that are not there yet.
    uint32_t Waiting() const { return this->m_maker.Waiting() + (this->m_isPending ? 1 : 0); }

    private:
    /// A program, with its pipeline.
    struct Made {
        ModernPrograms::ProgramName name;
        VkPipeline pipeline = VK_NULL_HANDLE;
        bool isRefused = false;
    };

    bool MakeLayout();
    bool MakeParts(const Image& picture);
    void WriteSets(const Image& picture);
    /// Null while it is on its way, and for good once it was refused.
    VkPipeline FindPipeline(const ModernPrograms::ProgramName& name);

    Context* m_context = nullptr;
    Frames* m_frames = nullptr;
    Bindless* m_bindless = nullptr;
    std::shared_ptr<TranslatedPrograms> m_programs;
    GroundPipelines m_maker;
    std::vector<Made> m_made;
    /// Programs that are neither there nor refused.
    bool m_isPending = false;

    VkDescriptorSetLayout m_recordLayout = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_emptyLayout = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_partsLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_layout = VK_NULL_HANDLE;
    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    VkDescriptorSet m_recordSet = VK_NULL_HANDLE;
    VkDescriptorSet m_partsSet = VK_NULL_HANDLE;
    bool m_isLayoutRefused = false;

    ModernPrograms::SmoothingPlan m_plan;
    std::array<VkPipeline, ModernPrograms::SMOOTHING_STEPS> m_planPipelines = {};
    /// The settings and the size m_plan is of.
    ModernPrograms::SmoothingSettings m_planSettings;
    uint32_t m_planWidth = 0;
    uint32_t m_planHeight = 0;

    /// By SmoothingPart. The picture is the caller's, and Edges an image: both are empty here.
    std::array<Buffer, ModernPrograms::SMOOTHING_PARTS> m_buffers;
    Image m_edges;
    Buffer m_record;
    /// The slot of the picture in the shared images, and Image::number of it. 0 without the parts.
    uint32_t m_slot = 0;
    uint64_t m_picture = 0;
    VkDeviceSize m_bytes = 0;

    /// The submission memory was refused in, 0 for none.
    uint64_t m_refusedIn = 0;
    /// How many submissions it is not asked for again.
    uint64_t m_refusedFor = 0;
    /// The last one that uses the parts.
    uint64_t m_drawnIn = 0;
    std::optional<std::chrono::steady_clock::time_point> m_lastAsked;
    bool m_asked = false;
};

} // namespace GxVk
