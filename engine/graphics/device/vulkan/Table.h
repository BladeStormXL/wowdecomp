#pragma once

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
 * When to ask again for memory that was refused: the next frame, then after twice as many frames each time. To ask in every frame
 * costs time, and a line of the log each, for memory that is most often still not there.
 */
class Retry {
    public:
    /// Once a frame.
    /// @return whether this frame may ask
    bool Ready() {
        if (!this->m_skip) {
            return true;
        }

        this->m_skip--;
        return false;
    }

    void Failed() {
        this->m_skip = this->m_delay;
        this->m_delay = std::clamp(this->m_delay * 2, 1u, LONGEST_DELAY);
    }

    void Worked() {
        this->m_skip = 0;
        this->m_delay = 0;
    }

    private:
    static constexpr uint32_t LONGEST_DELAY = 256;

    uint32_t m_skip = 0;
    uint32_t m_delay = 0;
};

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
     * @param spare  the memory of so many records follows the last one: nobody fills it, but a program may read it by mistake
     * @param usage  what the buffer is for, besides the programs that read it
     */
    Table(uint32_t first, uint32_t limit, uint32_t spare = 0, VkBufferUsageFlags usage = 0) : m_first(first), m_limit(limit), m_spare(spare), m_usage(usage) {}

    /**
     * Forgets the records there are, and makes room for as many as another frame asked for: they are alike, and a thread that
     * finds no room has to do its work twice. Without memory for so many, the table keeps the buffer it has.
     *
     * The peak of one frame is given back as the upload blocks are: what is above the need and a margin, a part each time. A
     * buffer costs more to make again than a block, so the need has to stay low for a while.
     */
    void Begin(Context& context, Frames& frames, uint64_t expected) {
        const uint64_t needed = std::max<uint64_t>(expected, this->m_count);
        const bool large = this->m_capacity / 2 >= std::max<uint64_t>(needed * SPARE_FACTOR, this->m_first);
        this->m_largeFrames = large ? this->m_largeFrames + 1 : 0;
        const bool wishes = this->m_wishRetry.Ready();
        this->m_count = 1;
        this->m_refused = !this->m_growthRetry.Ready();

        if (!this->m_buffer.handle) {
            if (!this->m_refused) {
                this->Grow(context, frames, 1, expected);
            }
        } else if (const uint64_t wished = std::min<uint64_t>(expected, this->m_limit); this->m_capacity < wished && wishes) {
            // Records that need the room may still get a smaller buffer in this frame.
            if (this->Replace(context, frames, wished, wished)) {
                this->m_wishRetry.Worked();
            } else {
                this->m_wishRetry.Failed();
            }
        } else if (this->m_largeFrames >= LARGE_FRAMES) {
            this->Move(context, frames, this->m_capacity / 2, this->m_capacity / 2);
            this->m_largeFrames = 0;
        }
    }

    /// The records asked for in this frame, those that found no room and record 0 included.
    uint64_t Asked() const { return this->m_count; }

    void Destroy(Context& context) {
        context.DestroyBuffer(this->m_buffer);
        this->m_records = {};
        this->m_capacity = 0;
        this->m_largeFrames = 0;
        this->m_count = 1;
        this->m_wishRetry.Worked();
        this->m_growthRetry.Worked();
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
     * Has records written to the table by the threads of one loop, during which nobody makes it grow. An atomic instruction has
     * the processor send at once what it wrote to the memory of the card, and the threads wait for each other: here there is
     * only the one that gives the numbers.
     *
     * @param write  gets the memory of the records and fills it in order, without reading it: it may be write combined
     * @return the number of the first one, or 0 when there is no room
     */
    template<typename Write>
    uint32_t AddInLoop(size_t count, Write&& write) {
        const uint64_t first = this->m_count.fetch_add(count, std::memory_order_relaxed);
        return this->WriteAt(first, count, write);
    }

    /**
     * Has records written to the table by the main thread while no other adds to it: without any atomic instruction. For a few
     * bytes, one costs more than the draw.
     */
    template<typename Write>
    uint32_t AddAlone(size_t count, Write&& write) {
        const uint64_t first = this->m_count.load(std::memory_order_relaxed);
        const uint32_t number = this->WriteAt(first, count, write);

        if (number) {
            this->m_count.store(first + count, std::memory_order_relaxed);
        }

        return number;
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

        const uint64_t least = this->Used() + more;
        bool grown = false;

        if (least <= this->m_limit) {
            // The count goes past the capacity when some found no room. They were given no number.
            grown = this->Replace(context, frames, least, std::max(this->m_count + more, wished));

            if (grown) {
                this->m_growthRetry.Worked();
            } else {
                // Until a later frame, or each draw would try again.
                this->m_refused = true;
                this->m_growthRetry.Failed();
            }
        }

        this->m_growing = false;
        return grown;
    }

    /// Where the records are for a draw recorded now.
    const Buffer& Memory() const { return this->m_buffer; }
    /// The records there is room for.
    uint32_t Capacity() const { return this->m_capacity; }

    private:
    /// What a table keeps of room, in times what is needed, when it goes back down.
    static constexpr uint32_t SPARE_FACTOR = 2;
    /// The frames of a set in a row after which it does.
    static constexpr uint32_t LARGE_FRAMES = 256;

    template<typename Write>
    uint32_t WriteAt(uint64_t first, size_t count, Write&& write) {
        if (!count || first + count > this->m_capacity) {
            return 0;
        }

        write(this->m_records.subspan(static_cast<size_t>(first), count));
        return static_cast<uint32_t>(first);
    }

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

    /// The records that have a number, record 0 included.
    uint64_t Used() const { return std::clamp<uint64_t>(this->m_count, 1, std::max(this->m_capacity, 1u)); }

    /**
     * Goes on in a larger buffer; the table is as it was when there is no memory for one.
     *
     * @param least  the records to have room for
     * @param asked  the records to have room for if there is memory for so many
     */
    bool Replace(Context& context, Frames& frames, uint64_t least, uint64_t asked) {
        // Never less than there is already: the table would grow again in every frame.
        least = std::max<uint64_t>(least, this->m_capacity + 1ull);
        return this->Move(context, frames, least, std::max(least, std::min<uint64_t>(std::max<uint64_t>({ asked, this->m_capacity * 2ull, this->m_first }), this->m_limit)));
    }

    /**
     * Goes on in another buffer, with room for so many records, or for fewer but the least when there is no memory for them.
     */
    bool Move(Context& context, Frames& frames, uint64_t least, uint64_t capacity) {
        const uint64_t used = this->Used();
        Buffer buffer;

        while (true) {
            buffer = context.CreateBuffer((capacity + this->m_spare) * sizeof(Record),
                this->m_usage | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::Upload, "World table");

            if (buffer.handle) {
                break;
            }

            if (capacity == least) {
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
    const uint32_t m_spare;
    const VkBufferUsageFlags m_usage;
    Buffer m_buffer;
    std::span<Record> m_records;
    uint32_t m_capacity = 0;
    /// The frames in a row in which it had far more room than was needed.
    uint32_t m_largeFrames = 0;
    std::atomic<uint64_t> m_count = 1;
    std::atomic<uint32_t> m_writers = 0;
    std::atomic<bool> m_growing = false;
    /// There is no memory for a larger one in this frame.
    bool m_refused = false;
    /// For the room records need.
    Retry m_growthRetry;
    /// For the room the frame before suggests.
    Retry m_wishRetry;
};

} // namespace GxVk
