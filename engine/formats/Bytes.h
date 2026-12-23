#ifndef ENGINE_FORMATS_BYTES_H
#define ENGINE_FORMATS_BYTES_H

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <algorithm>
#include <string>
#include <string_view>
#include <type_traits>

namespace Formats {

/// The bytes of a file, or of a part of one. Every reader takes them and keeps no pointer into them once it returns,
/// unless it says so.
using Bytes = std::span<const std::byte>;

/// A file named by another file: a FileDataID, or an offset in the asset's own text. Both zero: no file.
struct FileRef {
    uint32_t id = 0;
    uint32_t name = 0;
};

enum class AssetState : uint8_t { Empty, Reading, Parsing, Waiting, Ready, Refused };

/**
 * Why a file is refused: the file, the chunk where the reader stopped (0 when the fault is not in a chunk) and the
 * reason in words. A refused file is refused whole: nothing of it is kept.
 */
struct ReadReport {
    static constexpr uint64_t NOWHERE = ~uint64_t{ 0 };

    std::string file;
    uint32_t chunk = 0;
    uint64_t place = NOWHERE; ///< the byte of the file where the fault is, when the reader knows it
    std::string reason;

    bool Refused() const { return !this->reason.empty(); }

    /// Refuses the file, and returns false for the reader to return. The first fault stays: a later one is its echo.
    bool Refuse(std::string why, uint64_t at = NOWHERE, uint32_t inChunk = 0) {
        if (this->reason.empty()) {
            this->reason = std::move(why);
            this->place = at;
            this->chunk = inChunk;
        }
        return false;
    }

    /// The fault in one line, the same for every kind of file: the file, the reason, the place.
    std::string Text() const {
        std::string text = this->file.empty() ? this->reason : this->file + ": " + this->reason;
        if (this->place != NOWHERE) {
            text += " (at byte " + std::to_string(this->place) + " of the file)";
        }
        return text;
    }
};

/// Whether `size` bytes at `at` lie inside a block of `total` bytes, without overflow.
constexpr bool Fits(size_t total, uint64_t at, uint64_t size) {
    return at <= total && size <= total - at;
}

/// A little-endian value at `at`. The caller has checked that it fits.
template <class T>
T Load(Bytes bytes, size_t at = 0) {
    static_assert(std::is_trivially_copyable_v<T>);
    T value;
    std::memcpy(&value, bytes.data() + at, sizeof(T));
    return value;
}

/// Where a part of a file starts in the file. The part is a span cut from the whole.
inline uint64_t PlaceIn(Bytes whole, Bytes part) {
    return static_cast<uint64_t>(part.data() - whole.data());
}

/// The bytes of a file seen as characters. The language has no typed way from a byte to a character, so this is the
/// one place of the readers that names the cast; a text of a file goes through here and nowhere else.
inline std::string_view Characters(Bytes bytes) {
    return std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size());
}

/// The text that starts at `at` and ends at a zero before `end`. False when no zero is there: the text is not whole.
inline bool TextUntilZero(Bytes bytes, size_t at, size_t end, std::string_view& text) {
    if (end > bytes.size() || at > end) {
        return false;
    }
    const Bytes room = bytes.subspan(at, end - at);
    const auto zero = std::find(room.begin(), room.end(), std::byte{ 0 });
    if (zero == room.end()) {
        return false;
    }
    text = Characters(room.first(static_cast<size_t>(zero - room.begin())));
    return true;
}

/**
 * The records of a block, read one at a time: a block inside a file starts at any address, so a record is copied out
 * and never pointed to. A trailing part of a record is not one of them.
 */
template <class T>
class Records {
    public:
    Records() = default;
    explicit Records(Bytes bytes, size_t stride = sizeof(T)) : m_bytes(bytes), m_stride(stride), m_count(stride >= sizeof(T) ? bytes.size() / stride : 0) {}

    size_t size() const { return this->m_count; }
    bool empty() const { return this->m_count == 0; }
    T operator[](size_t index) const { return Load<T>(this->m_bytes, index * this->m_stride); }

    private:
    Bytes m_bytes;
    size_t m_stride = sizeof(T);
    size_t m_count = 0;
};

} // namespace Formats

#endif
