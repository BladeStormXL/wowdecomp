#include "engine/graphics/device/modern-programs/FrameBlocks.h"

#include <algorithm>
#include <cmath>

namespace ModernPrograms {

float At(const Matrix& matrix, uint32_t row, uint32_t column) {
    return matrix.m[row * MATRIX_SIDE + column];
}

Row BlockRow(const Matrix& matrix, uint32_t i) {
    return { At(matrix, 0, i), At(matrix, 1, i), At(matrix, 2, i), At(matrix, 3, i) };
}

Row WithW(const Vector3& v, float w) {
    return { v.x, v.y, v.z, w };
}

namespace {

/// The far end of the fog grid: the ground reads no grid, but the number divides elsewhere.
constexpr float FOG_GRID_FAR = 1000.0f;
/// The volume of lights is not drawn: these keep its formulas whole.
constexpr float LIGHT_VOLUME_NEAR = 1.0f;
constexpr float LIGHT_VOLUME_DEPTH = 1.0f;
constexpr float LIGHT_VOLUME_SATURATION = 1.0f;
/// A sun cone that starts at 1 divides by 0.
constexpr float MAX_SUN_CONE = 0.999f;

/// A direction of the world in view space. Moving the origin does not turn it.
Vector3 ToView(const Matrix& groundToView, const Vector3& direction) {
    Vector3 view;
    view.x = direction.x * At(groundToView, 0, 0) + direction.y * At(groundToView, 1, 0) + direction.z * At(groundToView, 2, 0);
    view.y = direction.x * At(groundToView, 0, 1) + direction.y * At(groundToView, 1, 1) + direction.z * At(groundToView, 2, 1);
    view.z = direction.x * At(groundToView, 0, 2) + direction.y * At(groundToView, 1, 2) + direction.z * At(groundToView, 2, 2);
    return view;
}

Vector3 UpInView(const Matrix& groundToView) {
    return { At(groundToView, MATRIX_UP_ROW, 0), At(groundToView, MATRIX_UP_ROW, 1), At(groundToView, MATRIX_UP_ROW, 2) };
}

/// The height of the eye over the origin. Summed in double: the three products nearly cancel.
float EyeHeight(const Matrix& groundToView) {
    double height = 0.0;

    for (uint32_t i = 0; i < 3; i++) {
        height -= static_cast<double>(At(groundToView, MATRIX_MOVE_ROW, i)) * static_cast<double>(At(groundToView, MATRIX_UP_ROW, i));
    }

    return static_cast<float>(height);
}

Row FromCurve(const std::array<float, 4>& curve) {
    return { curve[0], curve[1], curve[2], curve[3] };
}

/**
 * The record of a fog, with every value that could break the picture brought back to one that cannot.
 *
 * @param weight  its share, the shares of the mixed fogs already summing to 1
 */
FogRecord MakeFogRecord(const Fog& given, float weight, const Frame& frame) {
    const Fog neutral;
    const Vector3 up = UpInView(frame.groundToView);
    const Vector3 sun = ToView(frame.groundToView, frame.light.sunDirection);
    // An end of 0 would make the fog opaque from the eye on.
    const float end = given.end > 0.0f ? given.end : neutral.end;
    // Both divide.
    const float colourDistance = given.colourDistance != 0.0f ? given.colourDistance : neutral.colourDistance;
    const bool endsDiffer = given.endFar != given.endNear;

    FogRecord record;
    record.range = { given.start, end, given.density, given.offset };

    if (given.older) {
        // A line without a length would divide by 0, and one that falls backwards is no fog of any map. One without
        // an end has a slope of 0, which the program would take as fog everywhere.
        const float length = given.end - given.start;
        const float slope = 1.0f / length;
        const bool draws = given.end > 0.0f && length > 0.0f && std::isnormal(slope) && given.olderPower > 0.0f && std::isfinite(given.olderPower);
        record.older = draws ? Row{ SWITCH_ON, given.end, slope, given.olderPower } : Row{ SWITCH_ON, neutral.end, 1.0f, 1.0f };
    }

    // Both heights are taken over the origin: the eye's by the matrix, the plane's here.
    record.plane = WithW(up, EyeHeight(frame.groundToView) - (given.height - frame.origin.z));
    record.nearColourAndRange = WithW(given.nearColour, given.heightRange);
    record.lowDensityAndFarColour = { given.heightDensity, given.farColour.x, given.farColour.y, given.farColour.z };
    record.sunConeAndColour = { std::min(given.sunCone, MAX_SUN_CONE), given.sunColour.x, given.sunColour.y, given.sunColour.z };
    record.lowNearColourAndDistance = WithW(given.lowNearColour, colourDistance);
    record.sunStrength = { given.sunStrength, 0.0f, 0.0f, 0.0f };
    record.towardSunAndSlack = { -sun.x, -sun.y, -sun.z, given.heightSlack };
    record.heightCurve = FromCurve(given.heightCurve);
    record.endCurve = FromCurve(given.endCurve);
    record.endLowCurve = FromCurve(given.endLowCurve);
    record.endAndWeight = { endsDiffer ? given.endFar : neutral.endFar, endsDiffer ? given.endNear : neutral.endNear, given.endShare, weight };
    record.lowFarColourAndStart = WithW(given.lowFarColour, given.colourStart);
    return record;
}

} // namespace

Row ScreenScale(const Frame& frame) {
    // A frame without a size must not divide by 0.
    const float width = static_cast<float>(std::max(frame.width, 1u));
    const float height = static_cast<float>(std::max(frame.height, 1u));
    return { 1.0f / width, 1.0f / height, 0.0f, 0.0f };
}

uint32_t MixedFogs(const Frame& frame) {
    return static_cast<uint32_t>(std::min<size_t>(frame.fogs.size(), MIXED_FOGS));
}

SceneBlock MakeSceneBlock(const Frame& frame) {
    SceneBlock block;

    const uint32_t fogs = static_cast<uint32_t>(std::min<size_t>(frame.fogs.size(), MAX_FOGS));
    const uint32_t mixed = MixedFogs(frame);
    float sum = 0.0f;

    for (uint32_t fog = 0; fog < mixed; fog++) {
        sum += std::max(frame.fogs[fog].weight, 0.0f);
    }

    for (uint32_t fog = 0; fog < fogs; fog++) {
        float weight = std::max(frame.fogs[fog].weight, 0.0f);

        // The shares of the fogs a pixel mixes must sum to 1; shares that are all 0 become equal ones.
        if (fog < mixed) {
            weight = sum > 0.0f ? weight / sum : 1.0f / static_cast<float>(mixed);
        }

        block.fogs[fog] = MakeFogRecord(frame.fogs[fog], weight, frame);
    }

    if (fogs == 0) {
        block.fogs[0] = MakeFogRecord(Fog(), 1.0f, frame);
    }

    block.gridAndSwitch = { FOG_GRID_FAR, fogs == 0 ? SWITCH_ON : 0.0f, 0.0f, 0.0f };
    block.lightScreen = ScreenScale(frame);
    block.maskScreen = ScreenScale(frame);
    block.lightMode = { 0.0f, frame.light.linear ? SWITCH_ON : 0.0f, 0.0f, 0.0f };
    block.up = WithW(UpInView(frame.groundToView), 0.0f);
    block.volume = { LIGHT_VOLUME_NEAR, 0.0f, LIGHT_VOLUME_DEPTH, 0.0f };
    block.volumeColour = { 0.0f, LIGHT_VOLUME_SATURATION, 0.0f, 0.0f };
    return block;
}

LightBlock MakeLightBlock(const Frame& frame) {
    const Light& light = frame.light;
    LightBlock block;

    block.skyAmbient = WithW(light.skyAmbient, 0.0f);
    block.horizonAmbient = WithW(light.horizonAmbient, 0.0f);
    block.groundAmbient = WithW(light.groundAmbient, 0.0f);
    block.sunDirection = WithW(ToView(frame.groundToView, light.sunDirection), 0.0f);
    block.sunColour = WithW(light.sunColour, 0.0f);
    block.highlightColour = WithW(light.highlightColour, 0.0f);
    block.edgesAndHighlight = { 0.0f, light.highlightStrength, 0.0f, 0.0f };
    block.up = WithW(UpInView(frame.groundToView), 0.0f);
    return block;
}

ProjectionBlock MakeProjectionBlock(const Frame& frame) {
    ProjectionBlock block;

    for (uint32_t i = 0; i < MATRIX_SIDE; i++) {
        block.toClip[i] = BlockRow(frame.viewToClip, i);
    }

    return block;
}

Record MakeUnreadRecord(uint64_t block, uint32_t image, uint32_t sampler) {
    Record record = {};

    std::fill(std::begin(record.blocks), std::end(record.blocks), block);
    std::fill(std::begin(record.images), std::end(record.images), image);
    std::fill(std::begin(record.samplers), std::end(record.samplers), sampler);
    return record;
}

} // namespace ModernPrograms
