#pragma once

#include <cstdint>
#include <deque>
#include <map>
#include "engine/graphics/device/vulkan/Frames.h"

namespace GxVk {

/**
 * Gives out runs of numbers that follow each other, of any length, from one range. A run comes back once the submission that was being
 * recorded when it was let go has run, and is then one again with the free ones beside it.
 */
class SlotRuns {
    public:
    /// @param first  not 0, which is no run
    void Create(uint32_t first, uint32_t count);

    /// @return the first number of the run, 0 without a free one that long
    uint32_t Take(uint32_t count, Frames& frames);
    void Free(uint32_t first, uint32_t count, const Frames& frames);
    /// The same for a run nothing was recorded with: it is free at once.
    void Return(uint32_t first, uint32_t count);

    /// Those neither given out nor on their way back.
    uint32_t Left(Frames& frames) {
        this->Collect(frames);
        return this->m_left;
    }

    private:
    struct Leaving {
        uint64_t submission = 0;
        uint32_t first = 0;
        uint32_t count = 0;
    };

    void Collect(Frames& frames);
    void Join(uint32_t first, uint32_t count);

    /// The length of each free run, by its first number. None touches another.
    std::map<uint32_t, uint32_t> m_free;
    std::deque<Leaving> m_leaving;
    uint32_t m_left = 0;
    /// No run of this length was found since the last one came back: who asks again in every frame gets the answer at once.
    uint32_t m_refused = UINT32_MAX;
};

} // namespace GxVk
