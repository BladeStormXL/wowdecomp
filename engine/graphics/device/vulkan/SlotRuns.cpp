#include "engine/graphics/device/vulkan/SlotRuns.h"
#include <algorithm>
#include <iterator>

namespace GxVk {

void SlotRuns::Create(uint32_t first, uint32_t count) {
    *this = SlotRuns();

    if (count) {
        this->Join(first, count);
    }
}

uint32_t SlotRuns::Take(uint32_t count, Frames& frames) {
    this->Collect(frames);

    if (!count || count >= this->m_refused) {
        return 0;
    }

    // The lowest that is long enough: what is given back at random stays together at the end.
    const auto found = std::find_if(this->m_free.begin(), this->m_free.end(), [count](const auto& run) { return run.second >= count; });

    if (found == this->m_free.end()) {
        this->m_refused = count;
        return 0;
    }

    const auto [first, length] = *found;
    const auto next = this->m_free.erase(found);

    if (length > count) {
        this->m_free.emplace_hint(next, first + count, length - count);
    }

    this->m_left -= count;
    return first;
}

void SlotRuns::Free(uint32_t first, uint32_t count, const Frames& frames) {
    if (first && count) {
        this->m_leaving.push_back({ frames.Current(), first, count });
    }
}

void SlotRuns::Return(uint32_t first, uint32_t count) {
    this->Join(first, count);
    this->m_refused = UINT32_MAX;
}

void SlotRuns::Collect(Frames& frames) {
    while (!this->m_leaving.empty() && frames.Done(this->m_leaving.front().submission)) {
        this->Join(this->m_leaving.front().first, this->m_leaving.front().count);
        this->m_leaving.pop_front();
        this->m_refused = UINT32_MAX;
    }
}

void SlotRuns::Join(uint32_t first, uint32_t count) {
    this->m_left += count;
    const auto next = this->m_free.lower_bound(first);

    if (next != this->m_free.end() && first + count == next->first) {
        count += next->second;
        this->m_free.erase(next);
    }

    const auto after = this->m_free.lower_bound(first);

    if (after != this->m_free.begin()) {
        const auto before = std::prev(after);

        if (before->first + before->second == first) {
            before->second += count;
            return;
        }
    }

    this->m_free.emplace_hint(after, first, count);
}

} // namespace GxVk
