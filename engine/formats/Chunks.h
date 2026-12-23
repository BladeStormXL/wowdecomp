#ifndef ENGINE_FORMATS_CHUNKS_H
#define ENGINE_FORMATS_CHUNKS_H

#include "engine/formats/Bytes.h"

#include <array>
#include <map>
#include <span>
#include <string>
#include <string_view>

namespace Formats {

/// How a format writes its four letters: terrain, buildings and physics reversed ("MVER" is the bytes R E V M), models
/// as read ("MD21" is the bytes M D 2 1).
enum class TagOrder : uint8_t { Reversed, AsRead };

/// A tag as the four bytes of the file read as one little-endian number.
constexpr uint32_t Tag(const char (&text)[5], TagOrder order = TagOrder::Reversed) {
    const auto byte = [&](int index) { return static_cast<uint32_t>(static_cast<uint8_t>(text[index])); };
    return order == TagOrder::Reversed ? (byte(0) << 24 | byte(1) << 16 | byte(2) << 8 | byte(3)) : (byte(3) << 24 | byte(2) << 16 | byte(1) << 8 | byte(0));
}

/// The four letters of a tag as the format pages spell them; a byte that is no letter shows as '?'.
std::string TagText(uint32_t tag, TagOrder order = TagOrder::Reversed);

/// One chunk: its tag, its data, and where its header starts in the block walked.
struct Chunk {
    uint32_t tag = 0;
    Bytes data;
    size_t offset = 0;
};

/**
 * Walks the chunks of a block in order. A chunk that does not fit ends the walk with a fault, and the file is then
 * refused whole: Next returns false, and Fault says why, in words, with the offset of the header.
 *
 *     ChunkWalk walk(bytes);
 *     for (Chunk chunk; walk.Next(chunk);) { ... }
 *     if (walk.Failed()) { refuse: walk.Fault() }
 */
class ChunkWalk {
    public:
    static constexpr size_t HEADER_SIZE = 8;

    explicit ChunkWalk(Bytes block, size_t start = 0) : m_block(block), m_at(start) {
        if (start > block.size()) {
            this->Fail("the chunks start past the end of the block");
        }
    }

    bool Next(Chunk& chunk);

    bool Failed() const { return !this->m_fault.empty(); }
    const std::string& Fault() const { return this->m_fault; }

    private:
    void Fail(const char* reason);

    Bytes m_block;
    size_t m_at = 0;
    std::string m_fault;
};

/// What the client does with a chunk it knows.
enum class ChunkMark : uint8_t {
    Held,       ///< read, and kept in the client's own structures
    NotNeeded,  ///< known, and left out for the reason its row gives
    NotReadYet, ///< known, and waiting for its reader: a file that has one says so in the log
};

/// One chunk a kind of file may hold: its layout as far as sizes say it, and its mark.
struct ChunkRule {
    uint32_t tag;
    uint32_t recordSize; ///< the data is whole records of this size (0: no records)
    uint32_t fixedSize;  ///< the data is exactly this size (0: any)
    const char* name;
    ChunkMark mark;
    const char* note;    ///< why it is not needed, or which reader it waits for
};

/// Every known chunk of one place of one kind of file (the top of a building root, the inside of a terrain cell...).
struct ChunkCatalog {
    const char* format;
    TagOrder order;
    std::span<const ChunkRule> rules;

    const ChunkRule* Find(uint32_t tag) const;
    /// Why a chunk's size does not match its row, or null.
    static const char* SizeFault(const ChunkRule& rule, size_t size);
};

/// What a walk met, by catalog and tag: how many chunks, in how many files, with how many bytes. Counted on one thread
/// and merged, so it has no lock.
struct ChunkCount {
    uint64_t files = 0;
    uint64_t chunks = 0;
    uint64_t bytes = 0;
};

class ChunkCensus {
    public:
    /// Counts one chunk. `firstInFile` is false for the second chunk of the same tag in the same file.
    void Count(const ChunkCatalog& catalog, uint32_t tag, size_t size, bool firstInFile);
    void Merge(const ChunkCensus& other);

    /// The counts of a catalog by tag: the known ones and the unknown ones alike.
    const std::map<uint32_t, ChunkCount>* Of(const ChunkCatalog& catalog) const;
    const std::map<const ChunkCatalog*, std::map<uint32_t, ChunkCount>>& All() const { return this->m_counts; }

    private:
    std::map<const ChunkCatalog*, std::map<uint32_t, ChunkCount>> m_counts;
};

/**
 * Walks one block against a catalog: every chunk is counted, its size is checked against its row, and `each` is
 * called for it. False when the block is damaged: `report` then names the chunk and the reason. An unknown chunk is
 * counted and does not refuse the file.
 */
template <class Each>
bool WalkCatalog(Bytes block, size_t start, const ChunkCatalog& catalog, ChunkCensus& census, ReadReport& report, Each&& each) {
    ChunkWalk walk(block, start);
    std::array<uint32_t, 96> seen{};
    size_t seenCount = 0;
    for (Chunk chunk; walk.Next(chunk);) {
        bool first = true;
        for (size_t i = 0; i < seenCount; ++i) {
            first = first && seen[i] != chunk.tag;
        }
        if (first && seenCount < seen.size()) {
            seen[seenCount++] = chunk.tag;
        }
        census.Count(catalog, chunk.tag, chunk.data.size(), first);
        if (const ChunkRule* rule = catalog.Find(chunk.tag)) {
            if (const char* fault = ChunkCatalog::SizeFault(*rule, chunk.data.size())) {
                report.chunk = chunk.tag;
                report.reason = std::string(catalog.format) + ": " + TagText(chunk.tag, catalog.order) + " of " + std::to_string(chunk.data.size()) + " bytes: " + fault;
                return false;
            }
        }
        if (!each(chunk)) {
            if (report.chunk == 0) {
                report.chunk = chunk.tag;
            }
            return false;
        }
    }
    if (walk.Failed()) {
        report.reason = std::string(catalog.format) + ": " + walk.Fault();
        return false;
    }
    return true;
}

} // namespace Formats

#endif
