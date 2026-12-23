#include "engine/graphics/device/vulkan/ParticleStyles.h"
#include <algorithm>
#include <cstring>
#include <iterator>
#include "engine/graphics/device/vulkan/Table.h"

namespace GxVk {

static constexpr size_t FIRST_ROWS = 16384;

/// Number 0 is that of an emitter without a style, which the program does not read.
ParticleStyles::ParticleStyles() : m_rows(GXVK_STYLE_ROWS) {}

bool ParticleStyles::Style::operator==(const Style& other) const {
    return this->rows.size() == other.rows.size() && !memcmp(this->rows.data(), other.rows.data(), this->rows.size() * sizeof(ParticleRowGpu));
}

uint64_t ParticleStyles::StyleHash::operator()(const Style& style) const noexcept {
    return ankerl::unordered_dense::detail::hash_bytes(style.rows.data(), style.rows.size() * sizeof(ParticleRowGpu));
}

uint32_t ParticleStyles::Take(uint32_t count) {
    // The smallest range that is large enough: styles come in few sizes, and most often one that left has the right one.
    auto best = this->m_free.end();

    for (auto range = this->m_free.begin(); range != this->m_free.end(); ++range) {
        if (range->second >= count && (best == this->m_free.end() || range->second < best->second)) {
            best = range;
        }
    }

    if (best != this->m_free.end()) {
        const auto [first, free] = *best;
        this->m_free.erase(best);

        if (free > count) {
            this->m_free.emplace(first + count, free - count);
        }

        return first;
    }

    const size_t first = this->m_rows.size();

    if (first + count > GXVK_TABLE_ROWS) {
        return 0;
    }

    this->m_rows.resize(first + count);
    return static_cast<uint32_t>(first);
}

void ParticleStyles::Free(Range range) {
    auto next = this->m_free.lower_bound(range.first);

    if (next != this->m_free.end() && next->first == range.first + range.count) {
        range.count += next->second;
        next = this->m_free.erase(next);
    }

    if (next != this->m_free.begin()) {
        const auto before = std::prev(next);

        if (before->first + before->second == range.first) {
            before->second += range.count;
            return;
        }
    }

    this->m_free.emplace(range.first, range.count);
}

uint32_t ParticleStyles::Create(std::span<const ParticleRowGpu> rows) {
    if (rows.size() < GXVK_STYLE_ROWS || rows.size() > GXVK_TABLE_ROWS) {
        return 0;
    }

    Style style = { { rows.begin(), rows.end() } };

    if (const auto found = this->m_styles.find(style); found != this->m_styles.end()) {
        found->second.count++;
        return found->second.number;
    }

    const uint32_t count = static_cast<uint32_t>(rows.size());
    const uint32_t number = this->Take(count);

    if (number) {
        std::copy(rows.begin(), rows.end(), this->m_rows.begin() + number);
        this->m_styles.emplace(std::move(style), Users { number, 1 });
        this->m_counts.emplace(number, count);
        this->m_new.push_back({ number, count });
    }

    return number;
}

void ParticleStyles::Destroy(uint32_t number) {
    const auto count = this->m_counts.find(number);

    if (count == this->m_counts.end()) {
        return;
    }

    const auto first = this->m_rows.begin() + number;
    const auto style = this->m_styles.find(Style { { first, first + count->second } });

    if (--style->second.count) {
        return;
    }

    this->m_left.push_back({ number, count->second });
    this->m_styles.erase(style);
    this->m_counts.erase(count);
}

void ParticleStyles::EndFrame(uint64_t submission) {
    if (!this->m_left.empty()) {
        this->m_leaving.push_back({ submission, std::move(this->m_left) });
        this->m_left.clear();
    }
}

void ParticleStyles::Collect(Frames& frames) {
    while (!this->m_leaving.empty() && frames.Done(this->m_leaving.front().submission)) {
        for (const Range& range : this->m_leaving.front().ranges) {
            this->Free(range);
        }

        this->m_leaving.pop_front();
    }
}

bool ParticleStyles::Sync(Context& context, Frames& frames) {
    if (this->m_capacity < this->m_rows.size()) {
        const size_t capacity = std::max({ FIRST_ROWS, this->m_rows.size(), std::min<size_t>(this->m_capacity * 2, GXVK_TABLE_ROWS) });
        Buffer buffer = context.CreateBuffer(capacity * sizeof(ParticleRowGpu), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::Device, "Particle styles");

        if (!buffer.handle) {
            return false;
        }

        frames.Retire(this->m_buffer);
        this->m_buffer = buffer;
        this->m_capacity = capacity;
        this->m_new = { { 0, static_cast<uint32_t>(this->m_rows.size()) } };
    }

    if (this->m_new.empty()) {
        return true;
    }

    // Rows that came back and were given again since are there twice.
    std::sort(this->m_new.begin(), this->m_new.end(), [](const Range& a, const Range& b) { return a.first < b.first; });
    std::vector<Range> ranges;
    size_t rows = 0;

    for (const Range& range : this->m_new) {
        const uint32_t end = range.first + range.count;

        if (ranges.empty() || range.first > ranges.back().first + ranges.back().count) {
            ranges.push_back(range);
            rows += range.count;
        } else if (Range& last = ranges.back(); end > last.first + last.count) {
            rows += end - (last.first + last.count);
            last.count = end - last.first;
        }
    }

    const Slice slice = frames.Upload(rows * sizeof(ParticleRowGpu), sizeof(ParticleRowGpu));

    if (!slice.data) {
        return false;
    }

    std::vector<VkBufferCopy> copies;
    VkDeviceSize source = 0;

    for (const Range& range : ranges) {
        const VkDeviceSize bytes = range.count * sizeof(ParticleRowGpu);
        memcpy(slice.data + source, &this->m_rows[range.first], bytes);
        copies.push_back({ slice.offset + source, range.first * sizeof(ParticleRowGpu), bytes });
        source += bytes;
    }

    vkCmdCopyBuffer(frames.Uploads(), slice.buffer, this->m_buffer.handle, static_cast<uint32_t>(copies.size()), copies.data());
    this->m_new.clear();
    return true;
}

void ParticleStyles::DestroyBuffer(Context& context) {
    context.DestroyBuffer(this->m_buffer);
    this->m_capacity = 0;
}

} // namespace GxVk
