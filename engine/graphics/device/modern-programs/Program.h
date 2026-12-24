#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

namespace ModernPrograms {

/// What a program is for, as the program itself says.
enum class Stage : uint8_t {
    Unknown,
    Pixel,
    Vertex,
    Geometry,
    Hull,
    Domain,
    Compute,
    /// Several programs in one, as ray tracing has them.
    Library,
    /// A kind this library has no name for.
    Other,
};

/// "pixel", "vertex"...
const char* StageName(Stage stage);

using ProgramDigest = std::array<std::byte, 16>;

/// What a program has before its first part: its name, its digest, a version, its size and the number of its parts.
/// The offset of each part follows.
constexpr uint32_t PROGRAM_HEADER_BYTES = 32;

/**
 * What the parts of a Direct3D 12 program say of it.
 */
struct ProgramParts {
    Stage stage = Stage::Unknown;
    /// The code, inside the bytes that were given.
    std::span<const std::byte> bitcode;
    /// The digest the program carries of all that follows it.
    ProgramDigest digest = {};
};

/**
 * Finds the code of a program and checks every offset and size on the way, and the digest: a program whose bytes
 * changed after it was made is refused here.
 *
 * @param program  a whole program: a DXBC container with a DXIL part
 * @return false with the reason in @p reason
 */
bool ReadProgram(std::span<const std::byte> program, ProgramParts& parts, std::string* reason);

/**
 * The digest a program of these bytes must carry: what ReadProgram compares with the one it finds. Bytes 4 to 19 are
 * not part of it.
 *
 * @return false when there are too few bytes for a program
 */
bool ComputeProgramDigest(std::span<const std::byte> program, ProgramDigest& digest);

} // namespace ModernPrograms
