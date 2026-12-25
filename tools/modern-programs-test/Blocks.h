#pragma once

// What the checks of the blocks and of the chosen programs share: numbers read back from a filled block by row, and what a
// translated program reads.

#include <cstddef>
#include <cstdint>
#include <set>
#include <vector>
#include "engine/graphics/device/modern-programs/Program.h"
#include "engine/graphics/device/modern-programs/Scene.h"
#include "tools/modern-programs-test/Test.h"

namespace ModernProgramsTest {

constexpr size_t ROW = 16;
constexpr size_t IMAGES_AT = 256;
constexpr size_t SAMPLERS_AT = 512;

/// A frame whose numbers all differ.
ModernPrograms::SceneFrame SomeFrame();

float FloatAt(const Bytes& bytes, size_t row, size_t number);
uint32_t WordAt(const Bytes& bytes, size_t at);
uint64_t AddressAt(const Bytes& bytes, size_t at);
bool RowIs(const Bytes& bytes, size_t row, float x, float y, float z, float w);
bool WordsAre(const Bytes& bytes, size_t row, uint32_t x, uint32_t y, uint32_t z, uint32_t w);
bool Near(float a, float b);
bool RowIsNear(const Bytes& bytes, size_t row, float x, float y, float z, float w);
bool RowsAreZero(const Bytes& bytes, size_t first, size_t last);
/// The rows of two blocks that differ.
std::set<size_t> RowsThatDiffer(const Bytes& a, const Bytes& b);
uint32_t ImageAt(const Bytes& record, uint32_t place);
uint32_t SamplerAt(const Bytes& record, uint32_t place);

/// What a translated program reads, in one row of numbers: blocks from 0, pictures from 100, samplers from 200, the
/// locations of the vertices from 300; and what it asks of a device.
struct Reads {
    std::set<uint32_t> places;
    std::set<uint32_t> capabilities;
    /// The bindings of the lists of the lights, where it has them.
    std::set<uint32_t> bindings;
};

Reads ReadsOf(const std::vector<uint32_t>& module, ModernPrograms::Stage stage);

} // namespace ModernProgramsTest
