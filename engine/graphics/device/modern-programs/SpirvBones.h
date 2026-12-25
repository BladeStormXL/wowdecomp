#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace ModernPrograms {

/**
 * One block a vertex program reads the bones of its copies from, and where it finds them instead.
 *
 * In the block the matrices of a copy follow each other, three rows each: its placement, then its bones. A copy starts
 * @p headerRows rows plus three times the matrices of a copy, times its number, into the block.
 */
struct BonesSource {
    /// The register of the block.
    uint32_t blockRegister = 0;
    /// The rows of the block before the matrices of its first copy.
    uint32_t headerRows = 0;
    /// The byte of the record that holds the address of the bones, 8 bytes: three rows of four floats a bone.
    uint32_t bonesByte = 0;
    /// The byte of the record that holds the address of the first bones, 8 bytes: one 32-bit number a copy of the draw.
    uint32_t firstBonesByte = 0;
    /// The rows of the block before the bones, for a program that draws one copy alone and counts none.
    uint32_t aloneRows = 0;
};

struct BonesPlace {
    /// Where the record of the program is, as the translator writes it: a uniform block.
    uint32_t set = 0;
    uint32_t binding = 0;
    /// The vertex input that names the bones of a vertex: four unsigned numbers.
    uint32_t location = 0;
    /// The block and the row whose first number is how many matrices a copy has.
    uint32_t matricesRegister = 0;
    uint32_t matricesRow = 0;
    std::span<const BonesSource> sources;
};

struct BonesResult {
    /// False for a program that reads no bone: it is left as it is.
    bool changed = false;
    /// How many reads of a row were sent to the bones apart.
    uint32_t reads = 0;
    /// Bit i: the program reads through the addresses of source i.
    uint32_t sources = 0;
};

/**
 * Sends the reads of the rows of bones elsewhere: row r of bone b of copy c, which a program takes from a block of the
 * draw, is read at row (first + b) * 3 + r of the bones apart, first being number c of the first bones. Both are found
 * through addresses in the record. No other read changes, and the copy number stays instance minus first instance.
 *
 * A program that draws one copy alone counts no copy: its bones follow each other from a row of the block that the source
 * names. It reads bone first + b too, first being number 0 of the first bones.
 *
 * To be run on what the translator gives, before the records are numbered.
 *
 * Every read whose place depends on the bones input has to be such a row, of a block that has a source, and the input
 * may serve nothing else. A program that does otherwise is refused: it would still look for bones where none are.
 *
 * @param module  a module with one entry point
 * @return false with the reason in @p reason; the module is then as it was. A module of another stage than vertex, or
 *         without the input, is left as it is
 */
bool ReadBonesApart(std::vector<uint32_t>& module, const BonesPlace& place, BonesResult& result, std::string* reason);

} // namespace ModernPrograms
