#ifndef GAME_WORLD_BUILDINGS_BUILDINGCHUNKS_H
#define GAME_WORLD_BUILDINGS_BUILDINGCHUNKS_H

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

/**
 * The walk over the chunks of a file: a tag of four bytes, a size of four bytes, then that many bytes.
 *
 * The file stores a tag with its letters reversed, so read as a number it is the tag as it is spelled: "MVER" is
 * 0x4D564552.
 */

constexpr uint32_t ChunkTag(const char (&letters)[5]) {
    return static_cast<uint32_t>(static_cast<uint8_t>(letters[0])) << 24 | static_cast<uint32_t>(static_cast<uint8_t>(letters[1])) << 16
        | static_cast<uint32_t>(static_cast<uint8_t>(letters[2])) << 8 | static_cast<uint32_t>(static_cast<uint8_t>(letters[3]));
}

/**
 * Calls visit(tag, bytes) for each chunk, in the order of the file.
 *
 * @return    false when a chunk says it goes on past the end of the bytes, or when fewer than eight bytes are left
 *            over; the chunks before it were visited
 */
template <class Visit>
bool WalkChunks(std::span<const std::byte> bytes, Visit&& visit) {
    while (!bytes.empty()) {
        uint32_t header[2];

        if (bytes.size() < sizeof(header)) {
            return false;
        }

        memcpy(header, bytes.data(), sizeof(header));
        bytes = bytes.subspan(sizeof(header));

        if (header[1] > bytes.size()) {
            return false;
        }

        visit(header[0], bytes.first(header[1]));
        bytes = bytes.subspan(header[1]);
    }

    return true;
}

#endif
