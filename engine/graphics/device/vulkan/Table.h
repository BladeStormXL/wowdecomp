#ifndef ENGINE_SOURCE_GX_VULKAN_TABLE_H
#define ENGINE_SOURCE_GX_VULKAN_TABLE_H

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <span>
#include <thread>
#include <type_traits>
#include "engine/graphics/device/vulkan/Frames.h"

namespace GxVk {

/**
 * The mapped memory of a buffer, as the records it holds: the one place where bytes become records.
 */
template<typename Record>
std::span<Record> MappedRecords(const Buffer& buffer) {
    static_assert(std::is_trivially_copyable_v<Record>);
    return { reinterpret_cast<Record*>(buffer.mapped), buffer.mapped ? static_cast<size_t>(buffer.size / sizeof(Record)) : 0 };
}

/**
 * The records of one kind that one frame adds, in mapped memory the programs read by address. Record 0 is zero and is never
 * given: 0 is no number.
 *
 * Several threads add at once. A table that is full grows on the main thread and no number changes: the GPU copies what the old
 * buffer holds to the new one before the draws that follow, and the draws already recorded read the old one.
 */
template<typename Record>
class Table {
    public:
    /**
     * @param first  the records a table starts with room for
     * @param limit  the most it may hold
     */
    Table(uint32_t first, uint32_t limit) : m_first(first), m_limit(limit) {}

    /**
     * Forgets the records there are, and makes room for as many as another frame asked for: they are alike, and a thread that
     * finds no room has to do its work twice.
     */
    void Begin(Context& context, Frames& frames, uint64_t expected) {
        this->m_count = 1;
        this->m_refused = false;

        if (!this->m_buffer.handle || this->m_capacity < std::min<uint64_t>(expected, this->m_limit)) {
            this->Grow(context, frames, 1, expected);
        }
    }

    /// The records asked for in this frame, those that found no room and record 0 included.
    uint64_t Asked() const { return this->m_count; }

    void Destroy(Context& context) {
        context.DestroyBuffer(this->m_buffer);
        this->m_records = {};
        this->m_capacity = 0;
        this->m_count = 1;
    }

    /**
     * Copies records to the table, from any thread.
     *
     * @return the number of the first one, or 0 when there is no room
     */
    uint32_t Add(std::span<const Record> records) {
        if (records.empty()) {
            return 0;
        }

        this->Enter();
        const uint64_t first = this->m_count.fetch_add(records.size(), std::memory_order_relaxed);
        const bool fits = first + records.size() <= this->m_capacity;

        if (fits) {
            std::copy(records.begin(), records.end(), this->m_records.begin() + static_cast<size_t>(first));
        }

        this->m_writers.fetch_sub(1);
        return fits ? static_cast<uint32_t>(first) : 0;
    }

    /**
     * Makes room for more records, on the main thread.
     *
     * @param wished  the records to have room for in all, if there is memory for so many
     * @return false when there is no memory for them, or when no program could read as many
     */
    bool Grow(Context& context, Frames& frames, size_t more, uint64_t wished = 0) {
        if (this->m_refused) {
            return false;
        }

        // Those who are writing have to be done, and nobody starts before the numbers go on in the new buffer.
        this->m_growing = true;

        while (this->m_writers) {
            std::this_thread::yield();
        }

        const bool grown = this->Replace(context, frames, more, wished);
        this->m_growing = false;
        return grown;
    }

    /// Where the records are for a draw recorded now.
    const Buffer& Memory() const { return this->m_buffer; }

    private:
    void Enter() {
        this->m_writers.fetch_add(1);

        while (this->m_growing) {
            this->m_writers.fetch_sub(1);

            while (this->m_growing) {
                std::this_thread::yield();
            }

            this->m_writers.fetch_add(1);
        }
    }

    bool Replace(Context& context, Frames& frames, size_t more, uint64_t wished) {
        // The count goes past the capacity when some found no room. They were given no number.
        const uint64_t asked = std::max(this->m_count + more, wished);
        const uint64_t used = std::clamp<uint64_t>(this->m_count, 1, std::max(this->m_capacity, 1u));
        const uint64_t least = used + more;

        if (least > this->m_limit) {
            return false;
        }

        uint64_t capacity = std::min<uint64_t>(std::max<uint64_t>({ asked, this->m_capacity * 2ull, this->m_first }), this->m_limit);
        Buffer buffer;

        while (true) {
            buffer = context.CreateBuffer(capacity * sizeof(Record), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                BufferMemory::Upload, "World table");

            if (buffer.handle) {
                break;
            }

            if (capacity == least) {
                // Until the next frame, or each draw would try again.
                this->m_refused = true;
                return false;
            }

            capacity = std::max(capacity / 2, least);
        }

        const std::span<Record> records = MappedRecords<Record>(buffer);

        if (used > 1) {
            // Another growth of this submission may have written what is copied.
            const VkCommandBuffer commands = frames.Uploads();
            VkMemoryBarrier2 barrier = { VK_STRUCTURE_TYPE_MEMORY_BARRIER_2 };
            barrier.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
            barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            barrier.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
            barrier.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
            VkDependencyInfo dependency = { VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
            dependency.memoryBarrierCount = 1;
            dependency.pMemoryBarriers = &barrier;
            vkCmdPipelineBarrier2(commands, &dependency);
            const VkBufferCopy copy = { 0, 0, used * sizeof(Record) };
            vkCmdCopyBuffer(commands, this->m_buffer.handle, buffer.handle, 1, &copy);
        } else {
            records[0] = {};
        }

        frames.Retire(this->m_buffer);
        this->m_buffer = buffer;
        this->m_records = records;
        this->m_capacity = static_cast<uint32_t>(capacity);
        this->m_count = used;
        return true;
    }

    const uint32_t m_first;
    const uint32_t m_limit;
    Buffer m_buffer;
    std::span<Record> m_records;
    uint32_t m_capacity = 0;
    std::atomic<uint64_t> m_count = 1;
    std::atomic<uint32_t> m_writers = 0;
    std::atomic<bool> m_growing = false;
    /// There is no memory for a larger one in this frame.
    bool m_refused = false;
};

} // namespace GxVk

#endif
