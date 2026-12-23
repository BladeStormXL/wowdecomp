#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <span>
#include <vector>
#include <ankerl/unordered_dense.h>
#include "engine/graphics/device/vulkan/Frames.h"
#include "engine/graphics/device/world-programs/Records.h"

namespace GxVk {

/**
 * The styles of the particles (ParticleStyleGpu), one after the other in one table. Those that are alike are the same one: a
 * style belongs to a file, and a scene has many models of one file.
 *
 * The CPU keeps a copy, so that they outlive a lost device. The caller sees to it that only one thread is here at a time.
 */
class ParticleStyles {
    public:
    ParticleStyles();

    /**
     * @param rows  a ParticleStyleGpu, then what its keys and its flags name
     * @return the number of its first row, or 0 when the table can hold no more; it is let go as many times as it was given
     */
    uint32_t Create(std::span<const ParticleRowGpu> rows);
    void Destroy(uint32_t number);
    /// Some were made since the last Sync.
    bool Changed() const { return !this->m_new.empty(); }

    /// @param submission  the last one that read what was let go in the frame
    void EndFrame(uint64_t submission);
    void Collect(Frames& frames);

    /**
     * Copies the styles the GPU does not have yet, before the draws of the submission.
     *
     * @return false when there is no memory for them
     */
    bool Sync(Context& context, Frames& frames);
    /// Destroys what is on the GPU. The styles stay, for the next Sync.
    void DestroyBuffer(Context& context);
    VkDeviceAddress Address() const { return this->m_buffer.address; }

    private:
    struct Range {
        uint32_t first;
        uint32_t count;
    };

    struct Style {
        std::vector<ParticleRowGpu> rows;

        bool operator==(const Style& other) const;
    };

    struct StyleHash {
        using is_avalanching = void;
        uint64_t operator()(const Style& style) const noexcept;
    };

    struct Users {
        uint32_t number;
        uint32_t count;
    };

    struct Leaving {
        uint64_t submission;
        std::vector<Range> ranges;
    };

    /// 0 when there is no room.
    uint32_t Take(uint32_t count);
    void Free(Range range);

    std::vector<ParticleRowGpu> m_rows;
    ankerl::unordered_dense::map<Style, Users, StyleHash> m_styles;
    /// The rows of each style, by its number.
    ankerl::unordered_dense::map<uint32_t, uint32_t> m_counts;
    /// Rows nobody has, by the first one: no two ranges touch.
    std::map<uint32_t, uint32_t> m_free;
    /// Let go in the frame being made.
    std::vector<Range> m_left;
    std::deque<Leaving> m_leaving;
    /// Those that are not yet on the GPU.
    std::vector<Range> m_new;

    Buffer m_buffer;
    size_t m_capacity = 0;
};

} // namespace GxVk
