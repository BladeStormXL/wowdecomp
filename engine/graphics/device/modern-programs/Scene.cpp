#include "engine/graphics/device/modern-programs/Scene.h"

#include <algorithm>
#include <cmath>
#include "engine/graphics/device/modern-programs/SceneBlocks.h"

namespace ModernPrograms {

namespace {

/// A light must fall over some distance.
constexpr float SHORTEST_FALL = 1.0e-3f;
constexpr float SHORTEST_COSINE_FALL = 1.0e-4f;

/// Row @p i of a block for a place in view space that goes back to the ground, then through @p next.
Row RowFromView(const Matrix& view, const Matrix& next, uint32_t i) {
    // The view turns and moves: what brings a place back is its other side. The move is a difference of two numbers that
    // grow with the distance of the eye from the origin: it is made with more digits than the floats have.
    const auto at = [](const Matrix& matrix, uint32_t row, uint32_t column) { return static_cast<double>(At(matrix, row, column)); };
    const auto along = [&](uint32_t axis) { return at(view, 0, axis) * at(next, 0, i) + at(view, 1, axis) * at(next, 1, i) + at(view, 2, axis) * at(next, 2, i); };
    const double x = along(0);
    const double y = along(1);
    const double z = along(2);
    const double move = at(next, MATRIX_MOVE_ROW, i) - at(view, MATRIX_MOVE_ROW, 0) * x - at(view, MATRIX_MOVE_ROW, 1) * y - at(view, MATRIX_MOVE_ROW, 2) * z;
    return { static_cast<float>(x), static_cast<float>(y), static_cast<float>(z), static_cast<float>(move) };
}

} // namespace

Vector3 Sum(const Vector3& a, const Vector3& b) {
    return { a.x + b.x, a.y + b.y, a.z + b.z };
}

uint32_t FrameFogs(const SceneFrame& frame) {
    return static_cast<uint32_t>(std::clamp<size_t>(frame.frame.fogs.size(), 1, MAX_FOGS));
}

uint32_t AllFogs(const SceneFrame& frame) {
    return static_cast<uint32_t>(std::min<size_t>(FrameFogs(frame) + frame.groupFogs.size(), MAX_FOGS));
}

SceneBlock MakeSceneBlock(const SceneFrame& frame) {
    SceneBlock block = MakeSceneBlock(frame.frame);
    const uint32_t first = FrameFogs(frame);
    const uint32_t all = AllFogs(frame);

    for (uint32_t i = first; i < all; i++) {
        const Fog& fog = frame.groupFogs[i - first];
        block.fogs[i] = MakeFogRecord(fog, std::max(fog.weight, 0.0f), frame.frame);
    }

    if (all < MAX_FOGS) {
        block.fogs[all] = MakeFogRecord(Fog(), 1.0f, frame.frame);
    }

    if (all > first) {
        // The switch of a frame without fogs would hide those of the groups as well.
        block.gridAndSwitch.y = 0.0f;
    }

    block.gridAndSwitch.x = frame.fogGridFar;
    // The programs multiply the baked light by this, and all but those of shaders 21 and 23 of the buildings by a number of
    // the light block too: the strength is here and that one is 1.
    block.lightMode.z = frame.bakedLight;
    return block;
}

void TakeFogs(const SceneFrame& frame, std::array<uint32_t, MIXED_FOGS> fogs, uint32_t count, float share, SurfaceBlock& block) {
    const uint32_t all = AllFogs(frame);
    uint32_t last = all - 1;

    count = std::min(count, MIXED_FOGS);

    // Never a count of 0, which draws black.
    if (share <= 0.0f && all < MAX_FOGS) {
        // An older fog knows no share: the one that draws nothing takes the place of all.
        fogs[0] = last = all;
        count = 1;
    } else if (count == 0) {
        fogs = { 0, 1, 2, 3 };
        count = std::max(MixedFogs(frame.frame), 1u);
    }

    // Whole numbers held as floats: the programs turn them into integers themselves.
    const auto fog = [&](uint32_t i) { return i < count ? static_cast<float>(std::min(fogs[i], last)) : 0.0f; };
    block.firstFog = { fog(0), 0.0f, fog(0), 0.0f };
    block.otherFogs = { fog(1), fog(2), fog(3), static_cast<float>(count) };
    block.fogShare = { 1.0f, 1.0f, share, 0.0f };
}

Row BlockRowThrough(const Matrix& first, const Matrix& second, uint32_t i) {
    const auto number = [&](uint32_t row) { return At(first, row, 0) * At(second, 0, i) + At(first, row, 1) * At(second, 1, i) + At(first, row, 2) * At(second, 2, i); };
    return { number(0), number(1), number(2), number(MATRIX_MOVE_ROW) + At(second, MATRIX_MOVE_ROW, i) };
}

uint32_t PictureSampler(const SceneFrame& frame, bool clampU, bool clampV) {
    if (clampU) {
        return clampV ? frame.clampBothSampler : frame.clampUSampler;
    }

    return clampV ? frame.clampVSampler : frame.frame.layerSampler;
}

uint32_t GroupFog(const SceneFrame& frame, uint32_t i) {
    return std::min(FrameFogs(frame) + std::min(i, MAX_FOGS), MAX_FOGS - 1);
}

bool FillExtraLight(const SceneFrame&, std::span<std::byte> to) {
    return Give(ExtraLightBlock(), to);
}

bool FillProjection(const SceneFrame& frame, std::span<std::byte> to) {
    return Give(MakeProjectionBlock(frame.frame), to);
}

bool FillScreen(const SceneFrame& frame, std::span<std::byte> to) {
    ScreenBlock block;

    block.screen = ScreenScale(frame.frame);
    return Give(block, to);
}

bool FillLightCells(const LightCells& cells, bool lights, std::span<std::byte> to) {
    CellsBlock block;

    // Off, the programs read no other number of the block. The two distances divide and go through a logarithm.
    if (lights && cells.nearest > 0.0f && cells.farthest > cells.nearest) {
        block.depth = { cells.nearest, 0.0f, cells.farthest / cells.nearest, 0.0f };
        block.counts = { cells.across, cells.down, cells.slices, 0 };
        block.on.x = 1;
    }

    return Give(block, to);
}

bool FillLamp(const SceneFrame& frame, const Lamp& lamp, std::span<std::byte> to) {
    const Matrix& view = frame.frame.groundToView;
    const auto turned = [&](const Vector3& v, uint32_t i) { return v.x * At(view, 0, i) + v.y * At(view, 1, i) + v.z * At(view, 2, i); };
    const auto toView = [&](uint32_t i) { return turned(lamp.place, i) + At(view, MATRIX_MOVE_ROW, i); };
    const float fall = std::max(lamp.end - lamp.start, SHORTEST_FALL);
    LampRecord record;

    record.place = { toView(0), toView(1), toView(2), 0.0f };
    record.direction = { 0.0f, 0.0f, 1.0f, 0.0f };
    record.farColour = WithW(lamp.colour, lamp.start + fall);
    record.nearColour = WithW(lamp.colour, lamp.start);
    record.fall = { lamp.start, 0.0f, 1.0f / fall, 1.0f };
    record.kind.x = LAMP_ALL_SIDES;

    if (lamp.cone) {
        // The programs take what is behind the lamp for a cosine of 0: under it, the back would be lit.
        const float outer = std::max(std::cos(lamp.outerAngle), 0.0f);
        const float inner = std::max(std::cos(lamp.innerAngle), outer + SHORTEST_COSINE_FALL);
        record.direction = { turned(lamp.direction, 0), turned(lamp.direction, 1), turned(lamp.direction, 2), 0.0f };
        record.fall.w = lamp.edgePower;
        record.cone = { inner, outer, 1.0f / (inner - outer), 0.0f };
        record.kind.x = LAMP_CONE;
    }

    return Give(record, to);
}

bool FillSunShadows(const SceneFrame& frame, const SunShadows& shadows, std::span<std::byte> to) {
    ShadowsBlock block = {};
    const uint32_t count = std::min(shadows.count, MAX_SHADOW_MAPS);

    for (uint32_t i = 0; i < count; i++) {
        ShadowMapRows& map = block.maps[i];

        for (uint32_t row = 0; row < MATRIX_SIDE; row++) {
            map.toMap[row] = shadows.maps[i].fromView ? BlockRow(shadows.maps[i].viewToMap, row) : RowFromView(frame.frame.groundToView, shadows.maps[i].toMap, row);
        }

        map.part = { 0.0f, 0.0f, 1.0f, 1.0f };
        map.farthestAndSize = { shadows.maps[i].farthest, shadows.size, 0.0f, 0.0f };
    }

    const float texel = 1.0f / shadows.size;
    block.points[0] = { -texel, -texel, texel, -texel };
    block.points[1] = { -texel, texel, texel, texel };
    block.count.x = std::max(count, 1u);
    block.strength = 1.0f;
    block.mapsOn = count ? 1 : 0;
    return Give(block, to);
}

} // namespace ModernPrograms
