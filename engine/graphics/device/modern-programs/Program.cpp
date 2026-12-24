#include "engine/graphics/device/modern-programs/Program.h"

#include <bit>
#include "engine/graphics/device/modern-programs/Bytes.h"

namespace ModernPrograms {

namespace {

constexpr uint32_t PROGRAM_MAGIC = FourLetters('D', 'X', 'B', 'C');
constexpr uint32_t CODE_PART = FourLetters('D', 'X', 'I', 'L');

/// Magic, digest, version, size of the whole, number of parts; then the offset of each part.
constexpr uint32_t PROGRAM_HEADER_BYTES = 32;
constexpr uint32_t DIGEST_OFFSET = 4;
/// The digest covers what follows it.
constexpr uint32_t DIGESTED_FROM = 20;
/// A part: its name, its size, its bytes.
constexpr uint32_t PART_HEADER_BYTES = 8;
/// The code part: the kind and version of the program, its size in words, then "DXIL", a version, and the offset
/// from that "DXIL" and the size of the bitcode.
constexpr uint32_t CODE_HEADER_BYTES = 24;
constexpr uint32_t CODE_MAGIC_OFFSET = 8;
/// The first word of LLVM bitcode: "BC", 0xC0, 0xDE.
constexpr uint32_t BITCODE_MAGIC = 0xDEC04342;

void Refuse(std::string* reason, const char* why) {
    if (reason) {
        *reason = why;
    }
}

/**
 * The rounds of MD5 (RFC 1321) over blocks of 64 bytes. The digest of a program is these rounds with an ending of its
 * own, in Finish.
 */
class Md5Rounds {
    public:
    void Block(const std::byte* block) {
        static constexpr uint32_t SHIFTS[4][4] = { { 7, 12, 17, 22 }, { 5, 9, 14, 20 }, { 4, 11, 16, 23 }, { 6, 10, 15, 21 } };
        // The whole part of 2^32 * |sin(i + 1)|.
        static constexpr uint32_t SINES[64] = {
            0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501, 0x698098d8, 0x8b44f7af, 0xffff5bb1,
            0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821, 0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453,
            0xd8a1e681, 0xe7d3fbc8, 0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a, 0xfffa3942,
            0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70, 0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05,
            0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665, 0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d,
            0x85845dd1, 0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391,
        };

        uint32_t words[16];
        std::memcpy(words, block, sizeof(words));

        uint32_t a = this->m_state[0];
        uint32_t b = this->m_state[1];
        uint32_t c = this->m_state[2];
        uint32_t d = this->m_state[3];

        for (uint32_t i = 0; i < 64; i++) {
            const uint32_t round = i / 16;
            uint32_t mixed;
            uint32_t word;

            if (round == 0) {
                mixed = (b & c) | (~b & d);
                word = i;
            } else if (round == 1) {
                mixed = (d & b) | (~d & c);
                word = (5 * i + 1) % 16;
            } else if (round == 2) {
                mixed = b ^ c ^ d;
                word = (3 * i + 5) % 16;
            } else {
                mixed = c ^ (b | ~d);
                word = (7 * i) % 16;
            }

            const uint32_t sum = a + mixed + SINES[i] + words[word];
            a = d;
            d = c;
            c = b;
            b += std::rotl(sum, static_cast<int>(SHIFTS[round][i % 4]));
        }

        this->m_state[0] += a;
        this->m_state[1] += b;
        this->m_state[2] += c;
        this->m_state[3] += d;
    }

    /**
     * Where MD5 ends with a 1 bit, zeros and the length, a program's digest ends with a block that starts with the
     * length in bits and ends with the length in quarter bytes, its lowest bit set; and the 1 bit and the zeros come
     * between them when they fit.
     *
     * @param rest    the bytes after the last whole block
     * @param length  all the bytes
     */
    ProgramDigest Finish(std::span<const std::byte> rest, uint32_t length) {
        std::byte block[64] = {};
        const uint32_t bits = length * 8;
        const uint32_t quarters = (bits >> 2) | 1;

        if (rest.size() + 1 > 56) {
            std::memcpy(block, rest.data(), rest.size());
            block[rest.size()] = std::byte{ 0x80 };
            this->Block(block);
            std::memset(block, 0, sizeof(block));
        } else {
            std::memcpy(block + 4, rest.data(), rest.size());
            block[4 + rest.size()] = std::byte{ 0x80 };
        }

        std::memcpy(block, &bits, 4);
        std::memcpy(block + 60, &quarters, 4);
        this->Block(block);

        ProgramDigest digest;
        std::memcpy(digest.data(), this->m_state, digest.size());
        return digest;
    }

    private:
    uint32_t m_state[4] = { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476 };
};

Stage StageOfKind(uint32_t kind) {
    switch (kind) {
        case 0:
            return Stage::Pixel;
        case 1:
            return Stage::Vertex;
        case 2:
            return Stage::Geometry;
        case 3:
            return Stage::Hull;
        case 4:
            return Stage::Domain;
        case 5:
            return Stage::Compute;
        case 6:
            return Stage::Library;
        default:
            return Stage::Other;
    }
}

} // namespace

const char* StageName(Stage stage) {
    switch (stage) {
        case Stage::Pixel:
            return "pixel";
        case Stage::Vertex:
            return "vertex";
        case Stage::Geometry:
            return "geometry";
        case Stage::Hull:
            return "hull";
        case Stage::Domain:
            return "domain";
        case Stage::Compute:
            return "compute";
        case Stage::Library:
            return "library";
        case Stage::Other:
            return "other";
        default:
            return "unknown";
    }
}

bool ComputeProgramDigest(std::span<const std::byte> program, ProgramDigest& digest) {
    digest = {};

    if (program.size() < PROGRAM_HEADER_BYTES || program.size() > UINT32_MAX) {
        return false;
    }

    const std::span<const std::byte> digested = program.subspan(DIGESTED_FROM);
    const size_t wholeBlocks = digested.size() / 64;
    Md5Rounds rounds;

    for (size_t block = 0; block < wholeBlocks; block++) {
        rounds.Block(digested.data() + block * 64);
    }

    digest = rounds.Finish(digested.subspan(wholeBlocks * 64), static_cast<uint32_t>(digested.size()));
    return true;
}

bool ReadProgram(std::span<const std::byte> program, ProgramParts& parts, std::string* reason) {
    parts = {};

    uint32_t magic = 0;
    uint32_t size = 0;
    uint32_t partCount = 0;

    if (!ReadWord(program, 0, magic) || magic != PROGRAM_MAGIC || !ReadWord(program, 24, size) || !ReadWord(program, 28, partCount)) {
        Refuse(reason, "not a program");
        return false;
    }

    if (size < PROGRAM_HEADER_BYTES || size > program.size()) {
        Refuse(reason, "the program is cut short");
        return false;
    }

    // Nothing after the size the program gives is read.
    program = program.first(size);

    if (partCount > (size - PROGRAM_HEADER_BYTES) / 4) {
        Refuse(reason, "the table of parts passes the end of the program");
        return false;
    }

    ProgramDigest expected;
    ComputeProgramDigest(program, expected);
    std::memcpy(parts.digest.data(), program.data() + DIGEST_OFFSET, parts.digest.size());

    if (parts.digest != expected) {
        Refuse(reason, "the program does not match its digest");
        return false;
    }

    for (uint32_t part = 0; part < partCount; part++) {
        uint32_t offset = 0;
        uint32_t name = 0;
        uint32_t partSize = 0;
        ReadWord(program, PROGRAM_HEADER_BYTES + uint64_t(part) * 4, offset);

        if (!ReadWord(program, offset, name) || !ReadWord(program, uint64_t(offset) + 4, partSize) || partSize > size - offset - PART_HEADER_BYTES) {
            Refuse(reason, "a part passes the end of the program");
            return false;
        }

        if (name != CODE_PART) {
            continue;
        }

        const std::span<const std::byte> code = program.subspan(offset + PART_HEADER_BYTES, partSize);
        uint32_t kindAndVersion = 0;
        uint32_t codeMagic = 0;
        uint32_t bitcodeOffset = 0;
        uint32_t bitcodeSize = 0;

        if (code.size() < CODE_HEADER_BYTES) {
            Refuse(reason, "the code part is too short");
            return false;
        }

        ReadWord(code, 0, kindAndVersion);
        ReadWord(code, CODE_MAGIC_OFFSET, codeMagic);
        ReadWord(code, CODE_MAGIC_OFFSET + 8, bitcodeOffset);
        ReadWord(code, CODE_MAGIC_OFFSET + 12, bitcodeSize);

        const uint64_t available = code.size() - CODE_MAGIC_OFFSET;

        if (codeMagic != CODE_PART || bitcodeSize == 0 || bitcodeOffset > available || bitcodeSize > available - bitcodeOffset) {
            Refuse(reason, "the code passes the end of its part");
            return false;
        }

        parts.stage = StageOfKind(kindAndVersion >> 16);
        parts.bitcode = code.subspan(CODE_MAGIC_OFFSET + bitcodeOffset, bitcodeSize);

        uint32_t bitcodeMagic = 0;

        if (!ReadWord(parts.bitcode, 0, bitcodeMagic) || bitcodeMagic != BITCODE_MAGIC) {
            parts = {};
            Refuse(reason, "the code of the program is not bitcode");
            return false;
        }

        return true;
    }

    Refuse(reason, "the program has no code part");
    return false;
}

} // namespace ModernPrograms
