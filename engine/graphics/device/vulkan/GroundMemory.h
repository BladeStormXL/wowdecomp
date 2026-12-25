#pragma once

#include <cstdint>
#include <span>
#include <vector>
#include "engine/graphics/device/vulkan/Frames.h"
#include "engine/graphics/device/vulkan/SlotRuns.h"

namespace GxVk {

/**
 * Has what the transfers and the compute programs wrote before it there for those after it, in the same command buffer.
 */
void WaitForWrites(VkCommandBuffer commands);

/**
 * Has the transfers and the compute programs after it wait for the draws before it, those of the submissions before too, which may read the
 * same memory. For the uploads of a submission that write again what was drawn from.
 */
void WaitForDraws(VkCommandBuffer commands);

/**
 * Copies bytes to a buffer of the card.
 *
 * @return mapped memory to write them to, in order, before the submission ends; empty when there is none
 */
std::span<uint8_t> CopyTo(Frames& frames, VkCommandBuffer commands, const Buffer& buffer, VkDeviceSize offset, uint32_t bytes);

/**
 * Items of one size in a buffer of the card, which grows and keeps them: the card copies them to the new buffer before the draws that
 * follow, and those already recorded read the old one.
 */
class CardArray {
    public:
    CardArray(uint32_t itemBytes, VkBufferUsageFlags usage, const char* name) : m_itemBytes(itemBytes), m_usage(usage), m_name(name) {}

    /**
     * Makes room for the items 0 to count - 1.
     *
     * @param most  never more than this many
     * @return false without memory for them: what there was is still there. After that the driver is not asked again before the next
     *     submission, since a whole tile asks one chunk after the other.
     */
    bool Reserve(Context& context, Frames& frames, uint32_t count, uint32_t most);
    void Destroy(Context& context);
    /// The same once the submission being recorded has run.
    void Retire(Frames& frames);

    const Buffer& Memory() const { return this->m_buffer; }
    uint32_t Capacity() const { return this->m_capacity; }
    std::span<uint8_t> Write(Frames& frames, uint32_t item, uint32_t bytes) const {
        return CopyTo(frames, frames.Uploads(), this->m_buffer, static_cast<VkDeviceSize>(item) * this->m_itemBytes, bytes);
    }

    private:
    static constexpr uint32_t FIRST_CAPACITY = 1024;

    uint32_t m_itemBytes;
    VkBufferUsageFlags m_usage;
    const char* m_name;
    Buffer m_buffer;
    uint32_t m_capacity = 0;
    /// The submission memory was refused in, 0 for none.
    uint64_t m_refusedIn = 0;
};

/**
 * Pictures of GROUND_SQUARE_SIDE on a side, of four channels: the layers of a few images, since a chunk needs one or two and an image
 * of its own for each would cost the driver more time and memory. They stay in the general layout, so that one is filled without a
 * barrier.
 */
class GroundSquares {
    public:
    void Create(Context& context, Frames& frames);
    void Destroy();
    /// Gives all the images back once the submission being recorded has run. The numbers given out are void.
    void Retire();

    /// @return 0 without room or memory
    uint32_t Take();
    /// It comes back once the submissions that read it have run.
    void Free(uint32_t square);

    /**
     * Fills one, from squares of a byte a place.
     *
     * @param channels  red, green, blue and alpha; an empty one is given `missing`
     */
    bool Fill(uint32_t square, const std::span<const uint8_t> (&channels)[4], const uint8_t (&missing)[4]);
    VkDescriptorImageInfo View(uint32_t square) const;
    VkDeviceSize Bytes() const;

    private:
    /// More than the ground of any view needs, twice.
    static constexpr uint32_t MOST_PAGES = 256;

    struct Page {
        Image image;
        std::vector<VkImageView> views;
    };

    bool AddPage();

    Context* m_context = nullptr;
    Frames* m_frames = nullptr;
    /// Of an image: all its layers.
    uint32_t m_pageSquares = 0;
    std::vector<Page> m_pages;
    /// From 1 on.
    SlotRuns m_numbers;
    /// The submission memory was refused in, 0 for none: it is not asked for again before the next one.
    uint64_t m_refusedIn = 0;
};

} // namespace GxVk
