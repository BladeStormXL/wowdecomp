#pragma once

#include <cstdint>
#include <windows.h>
#include <volk.h>

// Its public part leaves two pointers without a nullability, which clang reports in every file that includes it.
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wnullability-completeness"
#endif
#include <vk_mem_alloc.h>
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

namespace GxVk {

/// Submissions the CPU may be ahead of the GPU by.
constexpr uint32_t FRAMES_IN_FLIGHT = 2;

/**
 * A buffer and its memory. A null handle is an empty buffer.
 */
struct Buffer {
    VkBuffer handle = VK_NULL_HANDLE;
    VmaAllocation allocation = VK_NULL_HANDLE;
    /// The mapped memory, null when the CPU does not see it.
    uint8_t* mapped = nullptr;
    VkDeviceAddress address = 0;
    VkDeviceSize size = 0;
};

/**
 * An image, its memory and its views, with the last use a barrier has to wait for.
 */
struct Image {
    VkImage handle = VK_NULL_HANDLE;
    VmaAllocation allocation = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_UNDEFINED;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t mips = 1;
    /// No other image of the device had it: a handle is given again once its image is destroyed.
    uint64_t number = 0;
    /// 6 for a cube map, more than one for an array too.
    uint32_t layers = 1;
    VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
    VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT;
    /// The view shaders sample: every mip and layer, depth only for a depth format.
    VkImageView view = VK_NULL_HANDLE;
    /// One view of mip 0 for each layer, for an image that is drawn into.
    VkImageView targetViews[6] = {};
    /// The same colors as sRGB, for ImageDesc::linearResolve. Null for a format without an sRGB twin.
    VkImageView srgbView = VK_NULL_HANDLE;
    /// It is in Context::m_textureMemory.
    bool inTextureMemory = false;
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
    VkPipelineStageFlags2 stages = VK_PIPELINE_STAGE_2_NONE;
    VkAccessFlags2 access = VK_ACCESS_2_NONE;
    /// Grows with each Transition for a write: while it stays, the image holds what it held.
    uint64_t writes = 0;
};

enum class BufferMemory {
    /// Video memory, filled by copies.
    Device,
    /// Mapped memory the CPU writes in order and the GPU reads: video memory when the CPU can map it (resizable BAR).
    Upload,
    /// The same, for blocks of Frames that come and go: two of them share what is asked from the driver, which takes milliseconds.
    UploadBlock,
    /// Mapped, cached memory the GPU writes and the CPU reads.
    Readback,
};

struct ImageDesc {
    VkFormat format = VK_FORMAT_UNDEFINED;
    uint32_t width = 1;
    uint32_t height = 1;
    uint32_t mips = 1;
    bool cube = false;
    /// More than one: an array of images, and the view is of the array. Not for a cube, and 6 at most for a target, which has a view of each.
    uint32_t layers = 1;
    /// It has three dimensions, and is one texel deep: for a program that wants such a picture where there is nothing to show.
    bool volume = false;
    VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
    VkImageUsageFlags usage = 0;
    /// The image is one side of a resolve that averages light, not the numbers that stand for it.
    bool linearResolve = false;
    /// It goes to the memory of the textures (Context::m_textureMemory), where what is left of a block can be moved out.
    bool texture = false;
    /// There is no image rather than one that takes more memory from the driver.
    bool inUsedBlock = false;
    const char* name = nullptr;
};

} // namespace GxVk
