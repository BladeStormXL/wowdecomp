#include "engine/graphics/device/modern-programs/ScreenFog.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include "engine/graphics/device/modern-programs/SceneBlocks.h"

namespace ModernPrograms {

namespace {

// ---------------------------------------------------------------------------------------------------------------
// The files of the programs
// ---------------------------------------------------------------------------------------------------------------

constexpr std::string_view GLOBAL_CONTAINER = "VolumeFogGlobalFog";
constexpr std::string_view BODY_CONTAINER = "VolumeFogMaterialInjection";
constexpr std::string_view LAMPS_CONTAINER = "VolumeFogLightScatter";
constexpr std::string_view BLEND_CONTAINER = "VolumeFogTemporalBlend";
constexpr std::string_view SUM_CONTAINER = "VolumeFogCompute";
constexpr std::string_view SCREEN_VERTEX = "VolumeFog";
constexpr std::string_view SCREEN_PIXEL = "VolumeFogComposite";

/// The bits of the entry of a body's program.
constexpr uint32_t BODY_NOISE = 1;
constexpr uint32_t BODY_SHADOW = 2;
constexpr uint32_t BODY_BALL = 4;

/// By FogSettings::graphicsComputeEffects less one.
constexpr uint32_t SLICES[] = { 64, 96, 128, 192 };
constexpr uint32_t SLICE_LEVELS = 4;

/// The cells a group of each program holds along the three axes.
constexpr std::array<uint32_t, 3> BODY_GROUP = { 4, 4, 4 };
constexpr std::array<uint32_t, 3> BLEND_GROUP = { 4, 4, 4 };
constexpr std::array<uint32_t, 3> COLUMN_GROUP = { 8, 8, 1 };

/// The tangents of the view are held between these, as for the maps of the sun.
constexpr float NARROWEST_VIEW = 1.0f / 1024.0f;
constexpr float WIDEST_VIEW = 1024.0f;
/// A corner of a body nearer to the eye than this has no place on the screen: the body takes all of it.
constexpr float NEAREST_CORNER = 0.5f;
/// The number of the frame is held under this, so that its product stays exact as a float.
constexpr uint32_t FRAME_NUMBERS = 1024;
/// A turn whose length is this far from 1 is brought back to 1.
constexpr float TURN_SLACK = 1.0e-3f;
/// The middle of the cut of the noise. Nothing was found to give it.
constexpr float NOISE_MIDDLE = 0.5f;
/// The noise repeats every so many units, times the scale of the body.
constexpr double NOISE_REPEAT = 100.0;
/// What the numbers of a body are held between, so that no cell leaves what its 16 bits can hold and no power is taken
/// of nothing: how narrow the sun's share may be, as for the lamps; the powers; how thick, by unit of length; a colour.
constexpr float NARROWEST_LOBE = 0.99f;
constexpr float LEAST_POWER = 1.0f / 64.0f;
constexpr float MOST_POWER = 64.0f;
constexpr float THICKEST = 10.0f;
/// The colours of the files go up to 255.
constexpr float BRIGHTEST = 1024.0f;
constexpr float STRONGEST = 16.0f;
constexpr float LEAST_NOISE_SCALE = 1.0e-3f;
/// LampRecord::kind.z: the lamp lights the fog.
constexpr uint32_t LAMP_LIGHTS_FOG = 2;

// ---------------------------------------------------------------------------------------------------------------
// The blocks, row by row
// ---------------------------------------------------------------------------------------------------------------

/// Register 0 of every step.
struct GridBlock {
    Row unread0[4];
    /// From view space to the world: the noise and the heights of the fogs without a body are read there.
    Row toWorld[3];
    Row unread1;
    /// From the view space of this frame to that of the frame before.
    Row toViewBefore[3];
    Row unread2[5];
    /// The way the sunlight travels, in view space.
    Row sunDirection;
    /// x and y: the width and the height of the view at the distance z.
    Row viewSize;
    /// x: the far end; z: the slices; w: the number of the frame, held as a float.
    Row grid;
    /// x: how narrow the light of a lamp is in the fog; y: how strong.
    Row lamps;
    /// x and y: 1 / the cells across and up.
    Row cell;
    /// The last cell on each axis.
    Words last;
    /// y: the time of the noise.
    Row moment;
    /// x: how many fogs without a body; w not 0: a limit by column is read, which nothing here makes.
    Words switches;
    Row globalFogs[MAX_GLOBAL_FOGS][GLOBAL_FOG_ROWS];
};

static_assert(sizeof(GridBlock) == FOG_GRID_BYTES);
static_assert(offsetof(GridBlock, toViewBefore) == 8 * ROW_BYTES);
static_assert(offsetof(GridBlock, sunDirection) == 16 * ROW_BYTES);
static_assert(offsetof(GridBlock, switches) == 23 * ROW_BYTES);

/// Register 1 of the step of a body.
struct BodyBlock {
    Row unread0[4];
    /// From view space to the box of the body, a side of 1 around 0.
    Row toBox[3];
    Row unread1[5];
    Row size;
    Row unread2;
    /// What the sun adds toward itself, times the tint below. That the colour of the sun of a body goes here is a guess.
    Row sunColour;
    Row colour;
    Row shadeColour;
    /// x: how thick, by unit of length; w: the share that stays in the shadow.
    Row density;
    Row sunTint;
    /// The two reads of the noise: x, y, z the drift, w the scale.
    Row noise[2];
    /// x, y: the cut of the noise and its middle; z, w: the soft edge, its share of half the longest side and its power.
    Row edge;
    /// The fade toward the top: from, to, power.
    Row top;
    /// Near the eye: distance, length, what stays.
    Row nearFade;
    /// Far away: distance, length, factor.
    Row farChange;
    /// x: how narrow the sun's share is; y: how strong.
    Row sun;
    /// The first cell the program is run over.
    Words firstCell;
};

static_assert(sizeof(BodyBlock) == FOG_BODY_BYTES);
static_assert(offsetof(BodyBlock, size) == 12 * ROW_BYTES);
static_assert(offsetof(BodyBlock, density) == 17 * ROW_BYTES);
static_assert(offsetof(BodyBlock, firstCell) == 26 * ROW_BYTES);

/// Pixel stage, register 1, of the draw over the screen.
struct ScreenFogBlock {
    Row unread[8];
    /// x: the far end of the grid.
    Row farEnd;
};

static_assert(sizeof(ScreenFogBlock) == FOG_SCREEN_BYTES);

/// The registers.
constexpr uint32_t GRID_BLOCK_REGISTER = 0;
constexpr uint32_t BODY_BLOCK_REGISTER = 1;
/// The maps of the sun for a body, the cells of the lamps for the step of the lamps.
constexpr uint32_t THIRD_BLOCK_REGISTER = 2;
constexpr uint32_t BLEND_GRID_IMAGE = 1;
/// The noise for a body, the kept grid for the blend.
constexpr uint32_t NOISE_IMAGE = 2;
constexpr uint32_t BLEND_KEPT_IMAGE = 2;
constexpr uint32_t DITHER_IMAGE = 3;
constexpr uint32_t MAPS_IMAGE = 5;
/// Two depths between which a fog without a body is left out, by column: the same in both leaves nothing out.
constexpr uint32_t GLOBAL_CUT_FROM_IMAGE = 6;
constexpr uint32_t GLOBAL_CUT_TO_IMAGE = 7;
constexpr uint32_t GLOBAL_RAMP_IMAGE = 8;
/// Other maps, and the limit by column: named by the programs, read by nothing that is switched on.
constexpr uint32_t FIRST_UNREAD_IMAGE = 9;
constexpr uint32_t LAST_UNREAD_IMAGE = 11;
constexpr uint32_t LINEAR_SAMPLER = 1;
constexpr uint32_t DITHER_SAMPLER = 2;
constexpr uint32_t NOISE_SAMPLER = 3;
constexpr uint32_t MAPS_SAMPLER = 5;

constexpr uint32_t SCREEN_BLOCK_REGISTER = 1;
constexpr uint32_t SCREEN_DEPTH_IMAGE = 0;
constexpr uint32_t SCREEN_GRID_IMAGE = 16;
constexpr uint32_t SCREEN_DEPTH_SAMPLER = 0;
constexpr uint32_t SCREEN_GRID_SAMPLER = 13;

// ---------------------------------------------------------------------------------------------------------------
// Small sums
// ---------------------------------------------------------------------------------------------------------------

float Dot(const Vector3& a, const Vector3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

bool IsNumber(const Vector3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool IsNumbers(const Matrix& matrix) {
    return std::all_of(matrix.m.begin(), matrix.m.end(), [](float number) { return std::isfinite(number); });
}

Row AsRow(const Vector3& v) {
    return { v.x, v.y, v.z, 0.0f };
}

Row AsColour(const Vector3& v) {
    return { std::clamp(v.x, 0.0f, BRIGHTEST), std::clamp(v.y, 0.0f, BRIGHTEST), std::clamp(v.z, 0.0f, BRIGHTEST), 0.0f };
}

/// The view of a frame as the fog reads it: its three axes and the eye, all in ground space.
struct Eye {
    Vector3 right;
    Vector3 up;
    Vector3 forward;
    Vector3 place;
};

Eye EyeOf(const Matrix& groundToView) {
    const auto axis = [&](uint32_t i) { return Vector3{ At(groundToView, 0, i), At(groundToView, 1, i), At(groundToView, 2, i) }; };
    const Vector3 move = { At(groundToView, MATRIX_MOVE_ROW, 0), At(groundToView, MATRIX_MOVE_ROW, 1), At(groundToView, MATRIX_MOVE_ROW, 2) };
    Eye eye = { axis(0), axis(1), axis(2), {} };
    const auto back = [&](uint32_t row) { return -(move.x * At(groundToView, row, 0) + move.y * At(groundToView, row, 1) + move.z * At(groundToView, row, 2)); };

    // Without a move the eye is at 0 to the bit, not at minus 0.
    if (move.x != 0.0f || move.y != 0.0f || move.z != 0.0f) {
        eye.place = { back(0), back(1), back(2) };
    }

    return eye;
}

/// The three axes of a body in ground space.
std::array<Vector3, 3> AxesOf(const FogBody& body) {
    float x = body.turn[0];
    float y = body.turn[1];
    float z = body.turn[2];
    float w = body.turn[3];
    const float length = std::sqrt(x * x + y * y + z * z + w * w);

    if (!std::isfinite(length) || length == 0.0f) {
        x = y = z = 0.0f;
        w = 1.0f;
    } else if (std::fabs(length - 1.0f) > TURN_SLACK) {
        x /= length;
        y /= length;
        z /= length;
        w /= length;
    }

    return { Vector3{ 1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w) }, Vector3{ 2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w) },
        Vector3{ 2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y) } };
}

float Side(const Vector3& size, uint32_t axis) {
    return axis == 0 ? size.x : axis == 1 ? size.y : size.z;
}

PassView Held(const PassView& view) {
    return { std::clamp(view.tangentAcross, NARROWEST_VIEW, WIDEST_VIEW), std::clamp(view.tangentUp, NARROWEST_VIEW, WIDEST_VIEW) };
}

uint32_t GridSide(uint32_t setting, uint32_t screen) {
    return std::min(std::clamp(setting, SMALLEST_FOG_GRID, LARGEST_FOG_GRID), screen);
}

uint32_t Groups(uint32_t cells, uint32_t group) {
    return (cells + group - 1) / group;
}

/// A body the fog can show: numbers, a size, some fog.
bool IsFog(const FogBody& body, const FogValues& values) {
    // One number that is none in a cell goes down its whole column in the sum, and over the picture.
    const float alone[] = { body.density, body.shadeDensity, body.sunLobe, body.sunStrength, body.edgeShare, body.edgePower, body.topFrom, body.topTo, body.topPower,
        body.nearDistance, body.nearLength, body.nearFloor, body.farDistance, body.farLength, body.farFactor, body.noiseScale, body.noiseContrast };
    const bool numbers = IsNumber(body.place) && IsNumber(body.size) && IsNumber(body.colour) && IsNumber(body.shadeColour) && IsNumber(body.sunColour)
        && IsNumber(body.noiseDrift) && IsNumber(body.noiseSecondDrift) && std::all_of(body.turn.begin(), body.turn.end(), [](float number) { return std::isfinite(number); })
        && std::all_of(std::begin(alone), std::end(alone), [](float number) { return std::isfinite(number); });
    return numbers && body.size.x > 0.0f && body.size.y > 0.0f && body.size.z > 0.0f && body.density * values.densityScale > 0.0f;
}

/// The cells from a to b of n, one more at each end.
void Span(float from, float to, uint32_t count, uint32_t& first, uint32_t& cells) {
    const float most = static_cast<float>(count) + 2.0f;
    const int32_t low = std::max(0, static_cast<int32_t>(std::floor(std::clamp(from, -2.0f, most))) - 1);
    const int32_t high = std::min(static_cast<int32_t>(count), static_cast<int32_t>(std::ceil(std::clamp(to, -2.0f, most))) + 1);
    first = static_cast<uint32_t>(std::min(low, static_cast<int32_t>(count)));
    cells = high > low ? static_cast<uint32_t>(high - low) : 0;
}

/**
 * The cells the box of a body can reach, from its eight corners in view space. A corner behind the eye or too near to it
 * leaves the whole width and height.
 *
 * @param nearest  the depth along the view of its nearest corner
 * @return false when it reaches none
 */
bool Reach(const FogBody& body, const Eye& eye, const PassView& view, const FogPlan& plan, FogPlannedBody& planned, float& nearest) {
    const std::array<Vector3, 3> axes = AxesOf(body);
    const Vector3 fromEye = { body.place.x - eye.place.x, body.place.y - eye.place.y, body.place.z - eye.place.z };
    nearest = 1.0e9f;
    float farthest = -1.0e9f;
    float left = 1.0e9f;
    float right = -1.0e9f;
    float top = 1.0e9f;
    float bottom = -1.0e9f;
    bool behind = false;

    for (uint32_t corner = 0; corner < 8; corner++) {
        Vector3 place = fromEye;

        for (uint32_t axis = 0; axis < 3; axis++) {
            const float half = (corner >> axis & 1 ? 0.5f : -0.5f) * Side(body.size, axis);
            place.x += axes[axis].x * half;
            place.y += axes[axis].y * half;
            place.z += axes[axis].z * half;
        }

        const float depth = Dot(eye.forward, place);
        nearest = std::min(nearest, depth);
        farthest = std::max(farthest, depth);

        if (depth < NEAREST_CORNER) {
            behind = true;
            continue;
        }

        const float across = Dot(eye.right, place) / (depth * 2 * view.tangentAcross) + 0.5f;
        const float down = 0.5f - Dot(eye.up, place) / (depth * 2 * view.tangentUp);
        left = std::min(left, across);
        right = std::max(right, across);
        top = std::min(top, down);
        bottom = std::max(bottom, down);
    }

    if (behind) {
        left = top = 0.0f;
        right = bottom = 1.0f;
    }

    if (!(farthest > 0.0f)) {
        return false;
    }

    const float slices = static_cast<float>(plan.slices);
    Span(std::clamp(left, -1.0f, 2.0f) * plan.width, std::clamp(right, -1.0f, 2.0f) * plan.width, plan.width, planned.firstCell[0], planned.cells[0]);
    Span(std::clamp(top, -1.0f, 2.0f) * plan.height, std::clamp(bottom, -1.0f, 2.0f) * plan.height, plan.height, planned.firstCell[1], planned.cells[1]);
    Span(std::cbrt(std::max(nearest, 0.0f) / plan.farEnd) * slices - 1, std::cbrt(farthest / plan.farEnd) * slices, plan.slices, planned.firstCell[2], planned.cells[2]);
    return planned.cells[0] != 0 && planned.cells[1] != 0 && planned.cells[2] != 0;
}

/// How far the eye is from the nearest a body can be: under 0 inside the ball around it.
float Nearness(const FogBody& body, const Eye& eye) {
    const Vector3 fromEye = { body.place.x - eye.place.x, body.place.y - eye.place.y, body.place.z - eye.place.z };
    return std::sqrt(Dot(fromEye, fromEye)) - 0.5f * std::sqrt(Dot(body.size, body.size));
}

FogGridStep& Add(FogPlan& plan, FogStep step) {
    FogGridStep& added = plan.steps[plan.stepCount++];
    added = {};
    added.step = step;
    return added;
}

FogGridStep& AddProgram(FogPlan& plan, FogStep step, std::string_view container, uint32_t entry, const std::array<uint32_t, 3>& cells, const std::array<uint32_t, 3>& group) {
    FogGridStep& added = Add(plan, step);
    added.program = { container, entry, Stage::Compute };
    added.groups = { Groups(cells[0], group[0]), Groups(cells[1], group[1]), Groups(cells[2], group[2]) };
    added.blocks = FOG_BLOCK_GRID;
    return added;
}

Picture KeptPicture(uint32_t which) {
    return which ? Picture::FogGridKeptB : Picture::FogGridKeptA;
}

float FloatAt(std::span<const std::byte> bytes, size_t at) {
    float number;
    std::memcpy(&number, bytes.data() + at, sizeof(number));
    return number;
}

Vector3 ThreeAt(std::span<const std::byte> bytes, size_t at) {
    return { FloatAt(bytes, at), FloatAt(bytes, at + 4), FloatAt(bytes, at + 8) };
}

/// Where the parts of a body in a file of fogs hold what is read of them.
constexpr size_t FILE_COLOUR = 0;
constexpr size_t FILE_DENSITY = 12;
constexpr size_t FILE_PLACE = 28;
constexpr size_t FILE_TURN = 44;
constexpr size_t FILE_RADIUS = 60;
constexpr size_t FILE_FLAGS = 88;
constexpr size_t FILE_LEVEL = 96;
constexpr size_t FILE_NUMBER = 100;
constexpr size_t MORE_SIZE = 4;
/// The three of the noise: a guess.
constexpr size_t MORE_NOISE_SCALE = 16;
constexpr size_t MORE_NOISE_DRIFT = 20;
constexpr size_t MORE_NOISE_SECOND_DRIFT = 32;
constexpr size_t MORE_NUMBER = 68;
/// The second part is floats alone, but the number that joins it: by their place among them. Measured or deduced: the
/// colour in the shadow, the fades near and far. A guess: the others. Number 18, behind the share of the edge, is not read: its
/// meaning is not known (FOG_BALL_EDGE_POWER).
constexpr size_t SECOND_SUN_COLOUR = 0;
constexpr size_t SECOND_SUN_LOBE = 3;
constexpr size_t SECOND_SUN_STRENGTH = 4;
constexpr size_t SECOND_SHADE_DENSITY = 6;
constexpr size_t SECOND_NOISE_CONTRAST = 7;
constexpr size_t SECOND_SHADE_COLOUR = 11;
constexpr size_t SECOND_TOP = 14;
constexpr size_t SECOND_EDGE = 17;
constexpr size_t SECOND_NUMBER = 19;
constexpr size_t SECOND_NEAR = 20;
constexpr size_t SECOND_FAR = 24;

bool WordOf(std::span<const std::byte> bytes, size_t at, size_t size, uint32_t& word) {
    word = 0;

    if (bytes.size() < size) {
        return false;
    }

    std::memcpy(&word, bytes.data() + at, sizeof(word));
    return true;
}

} // namespace

// ---------------------------------------------------------------------------------------------------------------
// The settings and the pictures
// ---------------------------------------------------------------------------------------------------------------

bool FogKept::operator==(const FogKept& other) const {
    return this->holds == other.holds && this->last == other.last && this->width == other.width && this->height == other.height && this->slices == other.slices
        && this->screenWidth == other.screenWidth && this->screenHeight == other.screenHeight && this->farEnd == other.farEnd
        && this->view.tangentAcross == other.view.tangentAcross && this->view.tangentUp == other.view.tangentUp;
}

bool HasFog(const FogSettings& settings) {
    return settings.volumeFog && settings.graphicsComputeEffects > 0;
}

uint32_t FogSlices(const FogSettings& settings) {
    return HasFog(settings) ? SLICES[std::min(settings.graphicsComputeEffects, SLICE_LEVELS) - 1] : 0;
}

uint32_t DescribeFogPictures(const FogSettings& settings, uint32_t width, uint32_t height, std::span<PictureDescription> to) {
    if (!HasFog(settings) || to.size() < FOG_PICTURES || width == 0 || height == 0) {
        return 0;
    }

    PictureDescription grid;
    grid.picture = Picture::FogGrid;
    grid.name = "fog grid";
    grid.format = PictureFormat::RGBA16Float;
    grid.scale = PictureScale::Own;
    grid.width = GridSide(settings.gridWidth, width);
    grid.height = GridSide(settings.gridHeight, height);
    grid.depth = FogSlices(settings);
    grid.writer = PASS_FOG_GRID;
    grid.readers = PASS_FOG_GRID | PASS_FOG_SCREEN | PASS_BLENDED;
    grid.hasNeutral = true;
    grid.bytes = static_cast<uint64_t>(grid.width) * grid.height * grid.depth * PictureFormatBytes(grid.format);
    to[0] = grid;

    if (settings.blend == FogBlend::Off) {
        return 1;
    }

    PictureDescription kept = grid;
    kept.picture = Picture::FogGridKeptA;
    kept.name = "fog grid kept A";
    kept.readers = PASS_FOG_GRID;
    kept.kept = true;
    to[1] = kept;
    kept.picture = Picture::FogGridKeptB;
    kept.name = "fog grid kept B";
    to[2] = kept;
    return FOG_PICTURES;
}

uint64_t FogPictureBytes(const FogSettings& settings, uint32_t width, uint32_t height) {
    std::array<PictureDescription, FOG_PICTURES> pictures;
    const uint32_t count = DescribeFogPictures(settings, width, height, pictures);
    uint64_t bytes = 0;

    for (uint32_t i = 0; i < count; i++) {
        bytes += pictures[i].bytes;
    }

    return bytes;
}

// ---------------------------------------------------------------------------------------------------------------
// The bodies of a file
// ---------------------------------------------------------------------------------------------------------------

bool FogBodyNumber(std::span<const std::byte> first, uint32_t& number) {
    return WordOf(first, FILE_NUMBER, FOG_FILE_BODY_BYTES, number);
}

bool FogMoreNumber(std::span<const std::byte> more, uint32_t& number) {
    return WordOf(more, MORE_NUMBER, FOG_FILE_MORE_BYTES, number);
}

bool FogSecondNumber(std::span<const std::byte> second, uint32_t& number) {
    return WordOf(second, SECOND_NUMBER * sizeof(float), FOG_FILE_SECOND_BYTES, number);
}

bool ReadFogBody(std::span<const std::byte> first, std::span<const std::byte> more, std::span<const std::byte> second, const Vector3& origin, FogBody& body) {
    body = {};

    if (first.size() < FOG_FILE_BODY_BYTES || (!more.empty() && more.size() < FOG_FILE_MORE_BYTES) || (!second.empty() && second.size() < FOG_FILE_SECOND_BYTES)) {
        return false;
    }

    const Vector3 world = ThreeAt(first, FILE_PLACE);
    const Vector3 radius = ThreeAt(first, FILE_RADIUS);
    body.place = { world.x - origin.x, world.y - origin.y, world.z - origin.z };
    body.turn = { FloatAt(first, FILE_TURN), FloatAt(first, FILE_TURN + 4), FloatAt(first, FILE_TURN + 8), FloatAt(first, FILE_TURN + 12) };
    // A body without its part of more has only radii, which were not seen to be its shape.
    body.size = { radius.x, radius.x, radius.y };
    body.colour = ThreeAt(first, FILE_COLOUR);
    body.shadeColour = body.colour;
    body.density = FloatAt(first, FILE_DENSITY);
    WordOf(first, FILE_FLAGS, FOG_FILE_BODY_BYTES, body.flags);
    WordOf(first, FILE_LEVEL, FOG_FILE_BODY_BYTES, body.level);

    if (!more.empty()) {
        body.size = ThreeAt(more, MORE_SIZE);
        body.noiseScale = FloatAt(more, MORE_NOISE_SCALE);
        body.noiseDrift = ThreeAt(more, MORE_NOISE_DRIFT);
        body.noiseSecondDrift = ThreeAt(more, MORE_NOISE_SECOND_DRIFT);
    }

    if (!second.empty()) {
        const auto number = [&](size_t i) { return FloatAt(second, i * sizeof(float)); };
        const auto three = [&](size_t i) { return Vector3{ number(i), number(i + 1), number(i + 2) }; };
        body.sunColour = three(SECOND_SUN_COLOUR);
        body.sunLobe = number(SECOND_SUN_LOBE);
        body.sunStrength = number(SECOND_SUN_STRENGTH);
        body.shadeDensity = number(SECOND_SHADE_DENSITY);
        body.noiseContrast = number(SECOND_NOISE_CONTRAST);
        body.shadeColour = three(SECOND_SHADE_COLOUR);
        body.topFrom = number(SECOND_TOP);
        body.topTo = number(SECOND_TOP + 1);
        body.topPower = number(SECOND_TOP + 2);
        body.edgeShare = number(SECOND_EDGE);
        // The number behind the share is not the power, and nothing is known to read it.
        body.edgePower = body.flags & FOG_BODY_CUT_BY_SHADOW ? FOG_BALL_EDGE_POWER : FOG_BOX_EDGE_POWER;
        body.nearDistance = number(SECOND_NEAR);
        body.nearLength = number(SECOND_NEAR + 1);
        body.nearFloor = number(SECOND_NEAR + 2);
        body.farDistance = number(SECOND_FAR);
        body.farLength = number(SECOND_FAR + 1);
        body.farFactor = number(SECOND_FAR + 2);
    }

    return true;
}

// ---------------------------------------------------------------------------------------------------------------
// The steps
// ---------------------------------------------------------------------------------------------------------------

FogPlan PlanFog(const FogSettings& settings, const SceneFrame& frame, const PassView& view, const FogValues& values, const FogInputs& inputs,
    const FogKept& before) {
    FogPlan plan;
    const uint32_t screenWidth = frame.frame.width;
    const uint32_t screenHeight = frame.frame.height;

    if (!HasFog(settings) || screenWidth == 0 || screenHeight == 0) {
        return plan;
    }

    plan.drawn = true;
    plan.width = GridSide(settings.gridWidth, screenWidth);
    plan.height = GridSide(settings.gridHeight, screenHeight);
    plan.slices = FogSlices(settings);
    plan.farEnd = values.farEnd;
    Add(plan, FogStep::Clear);

    const bool numbers = IsNumbers(frame.frame.groundToView) && std::isfinite(view.tangentAcross) && std::isfinite(view.tangentUp) && view.tangentAcross > 0.0f
        && view.tangentUp > 0.0f && std::isfinite(values.farEnd) && values.farEnd > 0.0f && std::isfinite(values.densityScale);

    if (!numbers) {
        // Nothing but the clear: a grid of zeros, and nothing kept of it.
        plan.farEnd = 1.0f;
        return plan;
    }

    const PassView held = Held(view);
    const Eye eye = EyeOf(frame.frame.groundToView);
    const std::array<uint32_t, 3> all = { plan.width, plan.height, plan.slices };

    plan.globalFogs = std::min<uint32_t>(static_cast<uint32_t>(inputs.globalFogs.size()), MAX_GLOBAL_FOGS);

    if (plan.globalFogs) {
        FogGridStep& step = AddProgram(plan, FogStep::Global, GLOBAL_CONTAINER, 0, all, COLUMN_GROUP);
        step.inPlace = true;
        step.reads = FOG_READS_DITHER | FOG_READS_SUN_RAMP;
    }

    // The bodies: those in reach that show in some cell, in the order they were given, which is the order they are added in.
    const uint32_t most = std::min(settings.maxBodies, MAX_FOG_BODIES);
    std::array<float, MAX_FOG_BODIES> nearness = {};

    for (size_t i = 0; i < inputs.bodies.size() && most > 0; i++) {
        const FogBody& body = inputs.bodies[i];

        if (!IsFog(body, values) || body.level > settings.volumeFogLevel) {
            continue;
        }

        const float distance = Nearness(body, eye);
        FogPlannedBody planned;
        planned.index = static_cast<uint32_t>(i);

        if (!std::isfinite(distance)) {
            continue;
        }

        // The far end is a depth along the view, not a distance from the eye: a body far to the side is still in reach.
        float nearest = 0.0f;
        const bool reached = Reach(body, eye, held, plan, planned, nearest);

        if (!settings.cullBodies) {
            if (nearest > plan.farEnd) {
                continue;
            }

            planned.firstCell = {};
            planned.cells = all;
        } else if (!reached) {
            continue;
        }

        const bool cut = (body.flags & FOG_BODY_CUT_BY_SHADOW) != 0;
        planned.entry = (cut ? BODY_BALL : 0) | (cut && settings.bodyShadows && inputs.sunMaps > 0 ? BODY_SHADOW : 0) | (inputs.noise ? BODY_NOISE : 0);

        if (plan.bodyCount == most) {
            // Full: the farthest one taken so far gives its place to a nearer one.
            const uint32_t farthest = static_cast<uint32_t>(std::max_element(nearness.begin(), nearness.begin() + most) - nearness.begin());

            if (!(distance < nearness[farthest])) {
                continue;
            }

            std::copy(plan.bodies.begin() + farthest + 1, plan.bodies.begin() + most, plan.bodies.begin() + farthest);
            std::copy(nearness.begin() + farthest + 1, nearness.begin() + most, nearness.begin() + farthest);
            plan.bodyCount--;
        }

        nearness[plan.bodyCount] = distance;
        plan.bodies[plan.bodyCount++] = planned;
    }

    for (uint32_t i = 0; i < plan.bodyCount; i++) {
        const FogPlannedBody& planned = plan.bodies[i];
        FogGridStep& step = AddProgram(plan, FogStep::Body, BODY_CONTAINER, planned.entry, planned.cells, BODY_GROUP);
        step.inPlace = true;
        step.body = i;
        step.blocks |= FOG_BLOCK_BODY | (planned.entry & BODY_SHADOW ? FOG_BLOCK_SUN_SHADOWS : 0);
        step.reads = FOG_READS_DITHER | (planned.entry & BODY_SHADOW ? FOG_READS_SUN_MAPS : 0) | (planned.entry & BODY_NOISE ? FOG_READS_NOISE : 0);
    }

    // The lamps multiply by the fog the cells hold: after all that adds any.
    if (settings.lamps && inputs.lamps && (plan.bodyCount || plan.globalFogs)) {
        FogGridStep& step = AddProgram(plan, FogStep::Lamps, LAMPS_CONTAINER, 0, all, COLUMN_GROUP);
        step.inPlace = true;
        step.blocks |= FOG_BLOCK_LIGHT_CELLS;
        step.reads = FOG_READS_DITHER | FOG_READS_LAMP_LISTS;
    }

    if (settings.blend != FogBlend::Off) {
        FogKept now;
        now.holds = true;
        now.width = plan.width;
        now.height = plan.height;
        now.slices = plan.slices;
        now.screenWidth = screenWidth;
        now.screenHeight = screenHeight;
        now.farEnd = plan.farEnd;
        now.view = held;
        now.last = before.last;

        // The old grid is read with the far end and the width of the view of this frame: any other makes it another grid.
        FogKept same = now;
        same.last = before.last;
        plan.blends = before == same && before.last < 2 && !inputs.startAgain && IsNumbers(frame.frame.previousGroundToView);
        plan.startsAgain = !plan.blends;
        plan.moved = true;
        now.last = plan.blends ? 1 - before.last : 0;

        if (plan.blends) {
            FogGridStep& blend = AddProgram(plan, FogStep::Blend, BLEND_CONTAINER, static_cast<uint32_t>(settings.blend) - 1, all, BLEND_GROUP);
            blend.written = KeptPicture(now.last);
            blend.from = KeptPicture(before.last);
            blend.reads = FOG_READS_GRID | FOG_READS_KEPT;
            FogGridStep& keep = Add(plan, FogStep::Keep);
            keep.from = blend.written;
            keep.written = Picture::FogGrid;
        } else {
            FogGridStep& keep = Add(plan, FogStep::Keep);
            keep.from = Picture::FogGrid;
            keep.written = KeptPicture(now.last);
        }

        plan.kept = now;
    }

    FogGridStep& sum = AddProgram(plan, FogStep::Sum, SUM_CONTAINER, 2 * std::min(settings.graphicsComputeEffects, SLICE_LEVELS) - 1, { plan.width, plan.height, 1 }, COLUMN_GROUP);
    sum.inPlace = true;
    return plan;
}

// ---------------------------------------------------------------------------------------------------------------
// The filling
// ---------------------------------------------------------------------------------------------------------------

bool FillFogGrid(const SceneFrame& frame, const PassView& view, const FogPlan& plan, const FogValues& values, const FogMoment& moment,
    std::span<const GlobalFog> globalFogs, std::span<std::byte> to) {
    GridBlock block = {};

    if (!plan.drawn || plan.width == 0 || plan.height == 0 || plan.slices == 0) {
        return false;
    }

    const Matrix& toView = frame.frame.groundToView;
    const PassView held = Held(view);
    const Eye eye = EyeOf(toView);
    const Vector3& origin = frame.frame.origin;
    const Vector3& sun = frame.frame.light.sunDirection;

    // A place of view space in the world: the axes of the view across, the eye in the world last.
    block.toWorld[0] = { eye.right.x, eye.up.x, eye.forward.x, eye.place.x + origin.x };
    block.toWorld[1] = { eye.right.y, eye.up.y, eye.forward.y, eye.place.y + origin.y };
    block.toWorld[2] = { eye.right.z, eye.up.z, eye.forward.z, eye.place.z + origin.z };

    if (plan.blends) {
        // Back to ground space, then into the view before: in doubles, the two moves nearly cancel far from the origin.
        const Matrix& before = frame.frame.previousGroundToView;

        for (uint32_t i = 0; i < 3; i++) {
            double turned[3];
            double move = At(before, MATRIX_MOVE_ROW, i);

            for (uint32_t k = 0; k < 3; k++) {
                turned[k] = 0.0;

                for (uint32_t j = 0; j < 3; j++) {
                    turned[k] += static_cast<double>(At(toView, j, k)) * At(before, j, i);
                }

                move -= static_cast<double>(At(toView, MATRIX_MOVE_ROW, k)) * turned[k];
            }

            block.toViewBefore[i] = { static_cast<float>(turned[0]), static_cast<float>(turned[1]), static_cast<float>(turned[2]), static_cast<float>(move) };
        }
    }

    // A way of the sun that is no number lights no body toward the sun.
    if (IsNumber(sun)) {
        block.sunDirection = { Dot(eye.right, sun), Dot(eye.up, sun), Dot(eye.forward, sun), 0.0f };
    }

    block.viewSize = { 2 * held.tangentAcross, 2 * held.tangentUp, 1.0f, 0.0f };
    block.grid = { plan.farEnd, 0.0f, static_cast<float>(plan.slices), plan.moved ? static_cast<float>(moment.frameNumber % FRAME_NUMBERS) : 0.0f };
    block.lamps = { std::isfinite(values.lampLobe) ? std::clamp(values.lampLobe, 0.0f, 0.99f) : 0.0f, std::isfinite(values.lampStrength) ? values.lampStrength : 0.0f, 0.0f, 0.0f };
    block.cell = { 1.0f / static_cast<float>(plan.width), 1.0f / static_cast<float>(plan.height), 0.0f, 0.0f };
    block.last = { plan.width - 1, plan.height - 1, plan.slices - 1, 0 };
    // The time of the noise is in the drifts of each body (FillFogBody): the programs multiply them by this.
    block.moment = { 0.0f, 1.0f, 0.0f, 0.0f };

    const uint32_t count = std::min<uint32_t>({ plan.globalFogs, static_cast<uint32_t>(globalFogs.size()), MAX_GLOBAL_FOGS });
    block.switches.x = count;

    for (uint32_t i = 0; i < count; i++) {
        for (uint32_t row = 0; row < GLOBAL_FOG_ROWS; row++) {
            const std::array<float, 4>& from = globalFogs[i].rows[row];
            const auto number = [](float value) { return std::isfinite(value) ? value : 0.0f; };
            block.globalFogs[i][row] = { number(from[0]), number(from[1]), number(from[2]), number(from[3]) };
        }
    }

    return Give(block, to);
}

bool FillFogBody(const SceneFrame& frame, const FogPlannedBody& planned, const FogBody& body, const FogValues& values, const FogMoment& moment, std::span<std::byte> to) {
    if (!IsFog(body, values)) {
        return false;
    }

    const Eye eye = EyeOf(frame.frame.groundToView);
    const std::array<Vector3, 3> axes = AxesOf(body);
    const Vector3 toEye = { eye.place.x - body.place.x, eye.place.y - body.place.y, eye.place.z - body.place.z };
    const bool noise = (planned.entry & BODY_NOISE) != 0;
    BodyBlock block = {};

    for (uint32_t axis = 0; axis < 3; axis++) {
        const float side = Side(body.size, axis);
        block.toBox[axis] = { Dot(axes[axis], eye.right) / side, Dot(axes[axis], eye.up) / side, Dot(axes[axis], eye.forward) / side, Dot(axes[axis], toEye) / side };
    }

    block.size = AsRow(body.size);
    block.sunColour = AsColour(body.sunColour);
    block.colour = AsColour(body.colour);
    block.shadeColour = AsColour(body.shadeColour);
    block.density = { std::min(body.density * values.densityScale, THICKEST), 0.0f, 0.0f, std::clamp(body.shadeDensity, 0.0f, 1.0f) };
    block.sunTint = { 1.0f, 1.0f, 1.0f, 0.0f };

    // The noise repeats, so each drift is given as how far it has gone since the last whole repeat, counted in doubles:
    // the time may grow for as long as it likes, and nothing jumps.
    if (noise) {
        const float scale = std::max(body.noiseScale, LEAST_NOISE_SCALE);
        const double repeat = NOISE_REPEAT * scale;
        const double time = std::isfinite(moment.time) ? moment.time : 0.0;
        const auto gone = [&](float drift) { return static_cast<float>(std::fmod(drift * time, repeat)); };
        block.noise[0] = { gone(body.noiseDrift.x), gone(body.noiseDrift.y), gone(body.noiseDrift.z), scale };
        block.noise[1] = { gone(body.noiseSecondDrift.x), gone(body.noiseSecondDrift.y), gone(body.noiseSecondDrift.z), scale };
    }

    block.edge = { noise ? body.noiseContrast : 0.0f, noise ? NOISE_MIDDLE : 0.0f, body.edgeShare, std::clamp(body.edgePower, LEAST_POWER, MOST_POWER) };
    block.top = { body.topFrom, body.topTo, std::clamp(body.topPower, LEAST_POWER, MOST_POWER), 0.0f };
    block.nearFade = { body.nearDistance, body.nearLength, body.nearFloor, 0.0f };
    block.farChange = { body.farDistance, body.farLength, body.farFactor, 0.0f };
    block.sun = { std::clamp(body.sunLobe, 0.0f, NARROWEST_LOBE), std::clamp(body.sunStrength, 0.0f, STRONGEST), 0.0f, 0.0f };
    block.firstCell = { planned.firstCell[0], planned.firstCell[1], planned.firstCell[2], 0 };
    return Give(block, to);
}

bool FillFogScreen(const FogPlan& plan, std::span<std::byte> to) {
    if (!plan.drawn || !(plan.farEnd > 0.0f)) {
        return false;
    }

    ScreenFogBlock block = {};
    block.farEnd.x = plan.farEnd;
    return Give(block, to);
}

bool FillFogStepRecord(const SceneFrame& frame, const FogSlots& slots, const FogBlocks& blocks, const FogGridStep& step, std::span<std::byte> to) {
    if (step.program.container.empty()) {
        return false;
    }

    Record record = MakeUnreadRecord(blocks.unread, frame.black, frame.nearestSampler);

    record.blocks[GRID_BLOCK_REGISTER] = blocks.grid;
    record.samplers[LINEAR_SAMPLER] = frame.frame.clampSampler;

    if (step.reads & FOG_READS_DITHER) {
        record.images[DITHER_IMAGE] = slots.dither;
        record.samplers[DITHER_SAMPLER] = slots.ditherSampler;
    }

    for (uint32_t image = FIRST_UNREAD_IMAGE; image <= LAST_UNREAD_IMAGE; image++) {
        record.images[image] = frame.black;
    }

    switch (step.step) {
        case FogStep::Global:
            // Read at the numbers of the grid's cells, so outside this small picture: the bounded reads the device is
            // asked for (Passes.h) give the same nothing in both, which cuts nothing.
            record.images[GLOBAL_CUT_FROM_IMAGE] = frame.black;
            record.images[GLOBAL_CUT_TO_IMAGE] = frame.black;
            record.images[GLOBAL_RAMP_IMAGE] = slots.sunRamp;
            break;
        case FogStep::Body:
            record.blocks[BODY_BLOCK_REGISTER] = blocks.body;

            if (step.blocks & FOG_BLOCK_SUN_SHADOWS) {
                record.blocks[THIRD_BLOCK_REGISTER] = blocks.sunShadows;
                record.images[MAPS_IMAGE] = frame.shadowMaps;
                record.samplers[MAPS_SAMPLER] = frame.shadowSampler;
            }

            if (step.reads & FOG_READS_NOISE) {
                record.images[NOISE_IMAGE] = slots.noise;
                record.samplers[NOISE_SAMPLER] = slots.noiseSampler;
            }

            break;
        case FogStep::Lamps:
            record.blocks[THIRD_BLOCK_REGISTER] = blocks.lightCells;
            break;
        case FogStep::Blend:
            record.images[BLEND_GRID_IMAGE] = slots.grid;
            record.images[BLEND_KEPT_IMAGE] = step.from == Picture::FogGridKeptB ? slots.keptB : slots.keptA;
            break;
        case FogStep::Clear:
        case FogStep::Keep:
        case FogStep::Sum:
            break;
    }

    return Give(record, to);
}

bool FillFogLamp(const SceneFrame& frame, const Lamp& lamp, std::span<std::byte> to) {
    LampRecord record;

    if (to.size() < sizeof(record) || !FillLamp(frame, lamp, std::as_writable_bytes(std::span(&record, 1)))) {
        return false;
    }

    record.kind.z |= LAMP_LIGHTS_FOG;
    return Give(record, to);
}

// ---------------------------------------------------------------------------------------------------------------
// The fog over the screen
// ---------------------------------------------------------------------------------------------------------------

ProgramPair FogScreenPrograms(const FogSettings& settings) {
    return { { SCREEN_VERTEX, 0, Stage::Vertex }, { SCREEN_PIXEL, std::min<uint32_t>(static_cast<uint32_t>(settings.screenFilter), 3), Stage::Pixel } };
}

bool FillFogScreenPixelRecord(const SceneFrame& frame, const FogSlots& slots, uint64_t screen, uint64_t unread, std::span<std::byte> to) {
    Record record = MakeUnreadRecord(unread, frame.black, frame.nearestSampler);

    record.blocks[SCREEN_BLOCK_REGISTER] = screen;
    record.images[SCREEN_DEPTH_IMAGE] = frame.viewDepth;
    record.images[SCREEN_GRID_IMAGE] = slots.grid;
    record.samplers[SCREEN_DEPTH_SAMPLER] = frame.nearestSampler;
    record.samplers[SCREEN_GRID_SAMPLER] = frame.frame.clampSampler;
    return Give(record, to);
}

bool FillFogScreenVertexRecord(uint64_t unread, std::span<std::byte> to) {
    return Give(MakeUnreadRecord(unread, 0, 0), to);
}

void GiveFogGrid(const FogPlan& plan, const FogSlots& slots, const FogValues& values, SceneFrame& frame) {
    frame.frame.fogGrid = plan.drawn ? slots.grid : frame.blackVolume;
    // The readers divide by it.
    frame.fogGridFar = plan.drawn ? plan.farEnd : std::max(values.farEnd, 1.0f);
}

} // namespace ModernPrograms
