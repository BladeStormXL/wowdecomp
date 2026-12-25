#include "tools/modern-programs-test/Blocks.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <span>
#include <spirv/unified1/spirv.hpp11>
#include <utility>
#include "engine/graphics/device/modern-programs/Layout.h"

namespace ModernProgramsTest {

using namespace ModernPrograms;

SceneFrame SomeFrame() {
    SceneFrame scene;
    Frame& frame = scene.frame;
    // A view from (10, 20, 30) that looks along the world's x: right is -y, up is z, forward is x.
    frame.groundToView.m = { 0.0f, 0.0f, 1.0f, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 20.0f, -30.0f, -10.0f, 1.0f };
    frame.previousGroundToView = frame.groundToView;
    frame.previousGroundToView.m[14] = -9.0f;
    frame.viewToClip.m = { 1.5f, 0.0f, 0.0f, 0.0f, 0.0f, 2.5f, 0.0f, 0.0f, 0.0f, 0.0f, 1.25f, 1.0f, 0.0f, 0.0f, -0.5f, 0.0f };
    frame.width = 800;
    frame.height = 400;
    frame.origin = { 100.0f, 200.0f, 0.0f };
    frame.light.sunDirection = { 0.0f, 0.6f, -0.8f };
    frame.light.sunColour = { 0.5f, 0.25f, 0.125f };
    frame.light.skyAmbient = { 0.1f, 0.2f, 0.3f };
    frame.light.horizonAmbient = { 0.4f, 0.5f, 0.6f };
    frame.light.groundAmbient = { 0.7f, 0.8f, 0.9f };
    frame.light.highlightStrength = 0.375f;
    frame.shadowMask = 3;
    frame.light0 = 4;
    frame.light1 = 5;
    frame.reflection = 6;
    frame.fogGrid = 7;
    frame.layerSampler = 8;
    frame.clampSampler = 9;
    scene.black = 10;
    scene.grey = 11;
    scene.white = 20;
    scene.greyTwice = 21;
    scene.blackVolume = 12;
    scene.clampUSampler = 13;
    scene.clampVSampler = 14;
    scene.clampBothSampler = 17;
    scene.shadowMaps = 15;
    scene.shadowSampler = 16;
    scene.fogGridFar = 700.0f;
    scene.bakedLight = 0.75f;
    scene.viewDepth = 18;
    scene.nearestSampler = 19;
    return scene;
}

float FloatAt(const Bytes& bytes, size_t row, size_t number) {
    float value = 0.0f;
    std::memcpy(&value, bytes.data() + row * ROW + number * sizeof(float), sizeof(value));
    return value;
}

uint32_t WordAt(const Bytes& bytes, size_t at) {
    uint32_t value = 0;
    std::memcpy(&value, bytes.data() + at, sizeof(value));
    return value;
}

uint64_t AddressAt(const Bytes& bytes, size_t at) {
    uint64_t value = 0;
    std::memcpy(&value, bytes.data() + at, sizeof(value));
    return value;
}

bool RowIs(const Bytes& bytes, size_t row, float x, float y, float z, float w) {
    return FloatAt(bytes, row, 0) == x && FloatAt(bytes, row, 1) == y && FloatAt(bytes, row, 2) == z && FloatAt(bytes, row, 3) == w;
}

bool WordsAre(const Bytes& bytes, size_t row, uint32_t x, uint32_t y, uint32_t z, uint32_t w) {
    return WordAt(bytes, row * ROW) == x && WordAt(bytes, row * ROW + 4) == y && WordAt(bytes, row * ROW + 8) == z && WordAt(bytes, row * ROW + 12) == w;
}

bool Near(float a, float b) {
    return std::fabs(a - b) <= 2.0e-5f * std::max(1.0f, std::fabs(b));
}

bool RowIsNear(const Bytes& bytes, size_t row, float x, float y, float z, float w) {
    return Near(FloatAt(bytes, row, 0), x) && Near(FloatAt(bytes, row, 1), y) && Near(FloatAt(bytes, row, 2), z) && Near(FloatAt(bytes, row, 3), w);
}

bool RowsAreZero(const Bytes& bytes, size_t first, size_t last) {
    return std::all_of(bytes.begin() + static_cast<ptrdiff_t>(first * ROW), bytes.begin() + static_cast<ptrdiff_t>((last + 1) * ROW), [](std::byte byte) { return byte == std::byte{ 0 }; });
}

std::set<size_t> RowsThatDiffer(const Bytes& a, const Bytes& b) {
    std::set<size_t> rows;

    for (size_t at = 0; at < std::min(a.size(), b.size()); at++) {
        if (a[at] != b[at]) {
            rows.insert(at / ROW);
        }
    }

    return rows;
}

uint32_t ImageAt(const Bytes& record, uint32_t place) {
    return WordAt(record, IMAGES_AT + place * sizeof(uint32_t));
}

uint32_t SamplerAt(const Bytes& record, uint32_t place) {
    return WordAt(record, SAMPLERS_AT + place * sizeof(uint32_t));
}

Reads ReadsOf(const std::vector<uint32_t>& module, Stage stage) {
    std::map<uint32_t, uint32_t> constants;
    std::map<std::pair<uint32_t, uint32_t>, uint32_t> offsets;
    std::map<uint32_t, uint32_t> locations;
    uint32_t recordType = 0;
    Reads reads;

    for (size_t at = 5; at < module.size() && (module[at] >> 16) != 0; at += module[at] >> 16) {
        const std::span<const uint32_t> i = std::span(module).subspan(at, std::min<size_t>(module[at] >> 16, module.size() - at));
        const spv::Op op = static_cast<spv::Op>(i[0] & 0xFFFF);

        if (op == spv::Op::OpCapability) {
            reads.capabilities.insert(i[1]);
        } else if (op == spv::Op::OpConstant && i.size() == 4) {
            constants[i[2]] = i[3];
        } else if (op == spv::Op::OpMemberDecorate && i.size() == 5 && i[3] == static_cast<uint32_t>(spv::Decoration::Offset)) {
            offsets[{ i[1], i[2] }] = i[4];
        } else if (op == spv::Op::OpDecorate && i.size() == 4 && i[2] == static_cast<uint32_t>(spv::Decoration::Location)) {
            locations[i[1]] = i[3];
        } else if (op == spv::Op::OpDecorate && i.size() == 4 && i[2] == static_cast<uint32_t>(spv::Decoration::Binding)) {
            reads.bindings.insert(i[3]);
        } else if (op == spv::Op::OpTypeRuntimeArray && offsets.count({ i[2], RECORD_BLOCK_ADDRESSES })) {
            // The only array of blocks with that many members is the one of the records.
            recordType = i[2];
        } else if (op == spv::Op::OpVariable && stage == Stage::Vertex && i[3] == static_cast<uint32_t>(spv::StorageClass::Input) && locations.count(i[2])) {
            reads.places.insert(300 + locations[i[2]]);
        } else if (op == spv::Op::OpAccessChain && i.size() == 7 && constants.count(i[6])) {
            const auto offset = offsets.find({ recordType, constants[i[6]] });

            if (offset != offsets.end()) {
                const uint32_t place = offset->second;
                reads.places.insert(place < IMAGES_AT ? place / 8 : place < SAMPLERS_AT ? 100 + (place - IMAGES_AT) / 4 : 200 + (place - SAMPLERS_AT) / 4);
            }
        }
    }

    return reads;
}

} // namespace ModernProgramsTest
