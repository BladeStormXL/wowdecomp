#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

namespace ModernPrograms {

/**
 * A little endian 32-bit number of some bytes.
 *
 * @return false when the bytes end before it
 */
inline bool ReadWord(std::span<const std::byte> bytes, uint64_t at, uint32_t& word) {
    if (at > bytes.size() || bytes.size() - at < sizeof(word)) {
        return false;
    }

    std::memcpy(&word, bytes.data() + at, sizeof(word));
    return true;
}

/// The four letters of a part's name as the number they make in a file.
constexpr uint32_t FourLetters(char a, char b, char c, char d) {
    return static_cast<uint32_t>(static_cast<unsigned char>(a)) | static_cast<uint32_t>(static_cast<unsigned char>(b)) << 8
        | static_cast<uint32_t>(static_cast<unsigned char>(c)) << 16 | static_cast<uint32_t>(static_cast<unsigned char>(d)) << 24;
}

} // namespace ModernPrograms
