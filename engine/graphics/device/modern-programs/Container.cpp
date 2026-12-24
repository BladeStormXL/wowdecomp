#include "engine/graphics/device/modern-programs/Container.h"

#include <algorithm>
#include <zlib.h>
#include "engine/graphics/device/modern-programs/Bytes.h"

namespace ModernPrograms {

namespace {

constexpr uint32_t CONTAINER_MAGIC = FourLetters('H', 'S', 'X', 'G');
constexpr uint32_t CONTAINER_VERSION = 0x0001000E;
/// Programs for Direct3D 12, shader model 6.0.
constexpr uint32_t CONTAINER_API = FourLetters('0', '6', 'X', 'D');
constexpr uint32_t PROGRAM_MAGIC = FourLetters('D', 'X', 'B', 'C');

constexpr uint32_t HEADER_BYTES = 40;
/// An entry: where its bytes start in the inflated stream, how many they are, and 16 bytes that tell programs apart.
constexpr uint32_t ENTRY_BYTES = 24;
constexpr uint32_t ENTRY_IDENTITY_OFFSET = 8;
/// What every block but the last inflates to.
constexpr uint32_t BLOCK_BYTES = 16384;
/// A program follows a short header of its own in an entry; its start is looked for this far.
constexpr uint32_t ENTRY_HEADER_LIMIT = 256;

void Refuse(std::string* reason, const char* why) {
    if (reason) {
        *reason = why;
    }
}

/// zlib reads bytes as unsigned char.
const unsigned char* ZlibBytes(const std::byte* bytes) {
    return static_cast<const unsigned char*>(static_cast<const void*>(bytes));
}

unsigned char* ZlibBytes(std::byte* bytes) {
    return static_cast<unsigned char*>(static_cast<void*>(bytes));
}

} // namespace

bool Container::Open(std::span<const std::byte> file, std::string* reason) {
    *this = Container();
    this->m_file = file;

    if (this->Check(reason)) {
        return true;
    }

    *this = Container();
    return false;
}

bool Container::Check(std::string* reason) {
    const std::span<const std::byte> file = this->m_file;
    uint32_t magic = 0;
    uint32_t version = 0;
    uint32_t api = 0;

    if (file.size() < HEADER_BYTES || file.size() > UINT32_MAX) {
        Refuse(reason, "not a container: too short or too long");
        return false;
    }

    ReadWord(file, 0, magic);
    ReadWord(file, 4, version);
    ReadWord(file, 8, api);
    ReadWord(file, 12, this->m_entriesOffset);
    ReadWord(file, 16, this->m_entryCount);
    ReadWord(file, 20, this->m_blocksOffset);
    ReadWord(file, 24, this->m_blockCount);
    ReadWord(file, 28, this->m_dataOffset);

    if (magic != CONTAINER_MAGIC) {
        Refuse(reason, "not a container");
        return false;
    }

    if (version != CONTAINER_VERSION) {
        Refuse(reason, "a container of another version");
        return false;
    }

    if (api != CONTAINER_API) {
        Refuse(reason, "a container of programs for another interface");
        return false;
    }

    const uint64_t size = file.size();

    // The counts are checked against the file's size first, so that no product below can pass 64 bits.
    if (this->m_entryCount > size / ENTRY_BYTES || this->m_entriesOffset > size - uint64_t(this->m_entryCount) * ENTRY_BYTES) {
        Refuse(reason, "the entry table passes the end of the file");
        return false;
    }

    // One offset more than there are blocks: the end of the last one.
    if (this->m_blockCount >= size / 4 || this->m_blocksOffset > size - (uint64_t(this->m_blockCount) + 1) * 4) {
        Refuse(reason, "the block table passes the end of the file");
        return false;
    }

    if (this->m_dataOffset > size) {
        Refuse(reason, "the blocks start after the end of the file");
        return false;
    }

    uint32_t previous = 0;

    for (uint32_t block = 0; block <= this->m_blockCount; block++) {
        uint32_t offset = 0;
        ReadWord(file, uint64_t(this->m_blocksOffset) + uint64_t(block) * 4, offset);

        if (offset < previous || offset > size - this->m_dataOffset) {
            Refuse(reason, "a block passes the end of the file or starts before the one it follows");
            return false;
        }

        previous = offset;
    }

    const uint64_t streamBytes = uint64_t(this->m_blockCount) * BLOCK_BYTES;
    uint32_t firstPresent = UINT32_MAX;

    for (uint32_t entry = 0; entry < this->m_entryCount; entry++) {
        Entry fields;
        this->ReadEntry(entry, fields);

        if (fields.size == 0) {
            continue;
        }

        if (fields.size > MAX_PROGRAM_BYTES) {
            Refuse(reason, "an entry is larger than any program");
            return false;
        }

        if (fields.offset > streamBytes || fields.size > streamBytes - fields.offset) {
            Refuse(reason, "an entry passes the end of the blocks");
            return false;
        }

        firstPresent = std::min(firstPresent, entry);
    }

    if (firstPresent != UINT32_MAX) {
        std::vector<std::byte> program;
        ProgramParts parts;

        if (!this->Program(firstPresent, program, reason) || !ReadProgram(program, parts, reason)) {
            return false;
        }

        this->m_stage = parts.stage;
    }

    return true;
}

bool Container::ReadEntry(uint32_t entry, Entry& fields) const {
    fields = {};

    if (entry >= this->m_entryCount) {
        return false;
    }

    const uint64_t at = uint64_t(this->m_entriesOffset) + uint64_t(entry) * ENTRY_BYTES;
    return ReadWord(this->m_file, at, fields.offset) && ReadWord(this->m_file, at + 4, fields.size);
}

bool Container::Present(uint32_t entry) const {
    Entry fields;
    return this->ReadEntry(entry, fields) && fields.size != 0;
}

std::array<std::byte, 16> Container::Identity(uint32_t entry) const {
    std::array<std::byte, 16> identity = {};

    if (this->Present(entry)) {
        const uint64_t at = uint64_t(this->m_entriesOffset) + uint64_t(entry) * ENTRY_BYTES + ENTRY_IDENTITY_OFFSET;
        std::memcpy(identity.data(), this->m_file.data() + at, identity.size());
    }

    return identity;
}

bool Container::Program(uint32_t entry, std::vector<std::byte>& program, std::string* reason) const {
    program.clear();

    Entry fields;

    if (!this->ReadEntry(entry, fields)) {
        Refuse(reason, "no such entry");
        return false;
    }

    if (fields.size == 0) {
        Refuse(reason, "the entry has no program");
        return false;
    }

    // Open checked that the entry lies in the blocks and is no larger than a program may be.
    const uint32_t firstBlock = fields.offset / BLOCK_BYTES;
    const uint32_t lastBlock = static_cast<uint32_t>((uint64_t(fields.offset) + fields.size - 1) / BLOCK_BYTES);
    std::vector<std::byte> inflated(size_t(lastBlock - firstBlock + 1) * BLOCK_BYTES);
    size_t inflatedBytes = 0;

    for (uint32_t block = firstBlock; block <= lastBlock; block++) {
        uint32_t start = 0;
        uint32_t end = 0;
        ReadWord(this->m_file, uint64_t(this->m_blocksOffset) + uint64_t(block) * 4, start);
        ReadWord(this->m_file, uint64_t(this->m_blocksOffset) + uint64_t(block) * 4 + 4, end);

        uLongf written = BLOCK_BYTES;
        const int result = uncompress(ZlibBytes(inflated.data() + inflatedBytes), &written, ZlibBytes(this->m_file.data() + this->m_dataOffset + start), end - start);

        if (result != Z_OK) {
            Refuse(reason, "a block of the entry cannot be inflated");
            return false;
        }

        // Only the last block of the file may be short, and then the entry must end in what it holds.
        if (written != BLOCK_BYTES && block + 1 != this->m_blockCount) {
            Refuse(reason, "a block of the entry is short");
            return false;
        }

        inflatedBytes += written;
    }

    const size_t entryStart = fields.offset - size_t(firstBlock) * BLOCK_BYTES;

    if (entryStart > inflatedBytes || fields.size > inflatedBytes - entryStart) {
        Refuse(reason, "the entry passes the end of the last block");
        return false;
    }

    const std::span<const std::byte> bytes(inflated.data() + entryStart, fields.size);

    // The program follows the entry's own header, whose fields are not all known: it is found by its first word.
    for (uint32_t at = 0; at < ENTRY_HEADER_LIMIT; at += 4) {
        uint32_t word = 0;

        if (!ReadWord(bytes, at, word)) {
            break;
        }

        if (word == PROGRAM_MAGIC) {
            program.assign(bytes.begin() + at, bytes.end());
            return true;
        }
    }

    Refuse(reason, "the entry holds no program");
    return false;
}

} // namespace ModernPrograms
