#include "engine/graphics/device/modern-programs/Water.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <numbers>
#include "engine/graphics/device/modern-programs/SceneBlocks.h"

namespace ModernPrograms {

namespace {

constexpr std::string_view VERTEX_FILE = "procwater";
constexpr std::string_view ABOVE_FILE = "procwaterabove";
constexpr std::string_view BELOW_FILE = "procwaterbelow";
/// The entry of both pixel files that does not mix the list of fogs.
constexpr uint32_t WITHOUT_LIST = 1;

constexpr uint32_t WATER_MATERIAL = 1;
constexpr uint32_t WATER_MATERIAL_FLAGS = 1;
constexpr uint32_t WATER_VERTEX_FORMAT = 0;
constexpr std::string_view RIVER_NAME = "proceduralriverdepthtex";
constexpr std::string_view OCEAN_NAME = "proceduraloceandepthtex";
constexpr std::string_view BUILDING_NAME = "proceduralwmowatertex";

/// The side of a tile of the map, of a chunk and of a cell, in yards.
constexpr float TILE = 1600.0f / 3.0f;
constexpr float CHUNK = TILE / 16;
constexpr float CELL = CHUNK / 8;
/// The coordinates of a vertex are its world place times this: the vertex program divides them by 32, which leaves one
/// repeat a tile.
constexpr float COORDINATES_A_YARD = 0.06f;
/// A cell of a building's sheet whose low bits are all set has no liquid.
constexpr uint8_t BUILDING_CELL_EMPTY = 0x0F;
/// The foam reads the coordinates of the first layer this many times finer.
constexpr double FOAM_FINER = 228.0;
/// What the program from above raises a colour to in linear light.
constexpr float RAISED_TO = 2.2f;
constexpr float LEAST_GLINT_POWER = 1.0f;

/// The numbers of a liquid's row.
constexpr uint32_t WIDE_SIZE = 0;
constexpr uint32_t WIDE_TURN = 1;
constexpr uint32_t DEPTH_SIZE = 2;
constexpr uint32_t THIRD_SIZE = 3;
constexpr uint32_t THIRD_TURN = 5;
constexpr uint32_t FOAM = 10;
constexpr uint32_t WAVES_SECOND = 13;
constexpr uint32_t WAVES = 14;
constexpr uint32_t GLINT_SUN = 16;
constexpr uint32_t GLINT = 17;

/// Vertex stage, register 1.
struct WaterVertexBlock {
    /// From the space of the vertices to the world's axes around the eye, a row an axis of that space, then its move.
    Row toEye[4];
    Row toView[4];
    Row unread0[4];
    Row toClip[4];
    Row cutPlane;
    /// The two wide layers of waves, the depth pair, and the matrix both layers go through after their shift. Of each
    /// the third row is not read.
    Row first[4];
    Row second[4];
    Row depth[4];
    Row third[4];
    /// x the time of the foam, y and z the shifts of the two layers, w the size of the third matrix again.
    Row moment;
    Row unread1[2];
};

static_assert(sizeof(WaterVertexBlock) == WATER_VERTEX_BLOCK_BYTES);
static_assert(offsetof(WaterVertexBlock, toClip) == 12 * ROW_BYTES);
static_assert(offsetof(WaterVertexBlock, first) == 17 * ROW_BYTES);
static_assert(offsetof(WaterVertexBlock, moment) == 33 * ROW_BYTES);

/// Pixel stage, register 1.
struct WaterPixelBlock {
    Row towardSun;
    /// A fade of the sun's light with the distance to a place: off.
    Row fadeCentre;
    Row fade;
    Row ambient;
    Row sunColour;
    /// w how sharp the glint is.
    Row glintColour;
    /// A second light from a direction: dark.
    Row secondLight[2];
    /// x the first fog mixed.
    Row firstFog;
    /// w the fog grid is read.
    Row grid;
    /// x, y, z the other fogs mixed, w how many in all.
    Row otherFogs;
    Row unread0[5];
    /// From the world's axes around the eye to clip space, for the place a mirrored ray lands on the screen.
    Row eyeToClip[4];
    Row unread1[6];
    /// From clip space to the pictures of the screen: x and y scale, z and w move.
    Row toPicture;
    Row unread2[4];
    Row reflected;
    /// The colour and, in w, the opacity.
    Row close;
    Row far;
    Row unread3[2];
    /// y the foam at the banks.
    Row foam;
    Row unread4;
    /// y and w the strength of the waves.
    Row waves;
    /// z the glint spread by the sun's colour, w the sharp one.
    Row glint;
    /// Read by the programs with ripples alone.
    Row unread5[4];
};

static_assert(sizeof(WaterPixelBlock) == WATER_PIXEL_BLOCK_BYTES);
static_assert(offsetof(WaterPixelBlock, eyeToClip) == 16 * ROW_BYTES);
static_assert(offsetof(WaterPixelBlock, toPicture) == 26 * ROW_BYTES);
static_assert(offsetof(WaterPixelBlock, reflected) == 31 * ROW_BYTES);
static_assert(offsetof(WaterPixelBlock, foam) == 36 * ROW_BYTES);
static_assert(offsetof(WaterPixelBlock, glint) == 39 * ROW_BYTES);

constexpr uint32_t WATER_BLOCK_REGISTER = 1;
constexpr uint32_t SCENE_COPY_IMAGE = 0;
constexpr uint32_t MIRRORED_IMAGE = 3;
constexpr uint32_t WAVES_IMAGE = 5;
constexpr uint32_t VIEW_DEPTH_IMAGE = 6;
constexpr uint32_t FOAM_IMAGE = 7;
constexpr uint32_t FOG_GRID_SAMPLER = 13;

/// A row of the matrix as it is held: what one axis of the space it starts from becomes, or its move.
Row HeldRow(const Matrix& matrix, uint32_t row) {
    return { At(matrix, row, 0), At(matrix, row, 1), At(matrix, row, 2), At(matrix, row, 3) };
}

bool SameLetters(std::string_view name, std::string_view lower) {
    return std::ranges::equal(name, lower, [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == b; });
}

float NumberOr(float number, float otherwise) {
    return std::isfinite(number) ? number : otherwise;
}

Vector3 NumbersOr(const Vector3& v, float otherwise) {
    return { NumberOr(v.x, otherwise), NumberOr(v.y, otherwise), NumberOr(v.z, otherwise) };
}

float Share(float number) {
    return std::clamp(NumberOr(number, 1.0f), 0.0f, 1.0f);
}

/// A matrix of coordinates that sizes and turns, as four rows.
void Turned(float size, float degrees, Row rows[4]) {
    const float turn = degrees * 3.14159265f / 180;
    rows[0] = { size * std::cos(turn), size * std::sin(turn), 0.0f, 0.0f };
    rows[1] = { -size * std::sin(turn), size * std::cos(turn), 0.0f, 0.0f };
    rows[2] = { 0.0f, 0.0f, 1.0f, 0.0f };
    rows[3] = { 0.0f, 0.0f, 0.0f, 1.0f };
}

/// What is left of a number after its whole part, 0 for one that is none.
double Part(double number) {
    return std::isfinite(number) ? number - std::floor(number) : 0.0;
}

/// A colour that the program brings back to itself by raising it.
float Unraised(float number) {
    return std::pow(std::max(number, 0.0f), 1.0f / RAISED_TO);
}

/// The least number of repeats of the layers that is a whole number of repeats of the foam too, 0 when none is near.
double WholeWithFoam(double repeat) {
    for (uint32_t count = 1; repeat > 0.0 && count <= 64; count++) {
        const double foam = count * repeat * FOAM_FINER;

        if (std::abs(foam - std::round(foam)) < 1e-6) {
            return count * repeat;
        }
    }

    return 0.0;
}

/// A turn of whole quarters: a shift of one repeat stays one repeat through it.
bool WholeQuarters(float degrees) {
    return std::isfinite(degrees) && std::fmod(degrees, 90.0f) == 0.0f;
}

/// Writes the two triangles of the cells that are there. @p there says whether a cell is.
template <typename There>
uint32_t WriteCells(uint32_t columns, uint32_t rows, const There& there, std::span<uint16_t> indices) {
    uint32_t count = 0;

    for (uint32_t row = 0; row < rows; row++) {
        for (uint32_t column = 0; column < columns; column++) {
            if (!there(row * columns + column)) {
                continue;
            }

            const uint32_t a = row * (columns + 1) + column;
            const uint32_t b = a + 1;
            const uint32_t e = a + columns + 1;
            const uint32_t g = e + 1;

            for (const uint32_t index : { a, b, g, a, g, e }) {
                indices[count++] = static_cast<uint16_t>(index);
            }
        }
    }

    return count;
}

bool Sound(const GroundSheet& sheet) {
    const uint32_t corners = (sheet.columns + 1u) * (sheet.rows + 1u);
    const uint32_t cells = static_cast<uint32_t>(sheet.columns) * sheet.rows;
    return sheet.columns > 0 && sheet.rows > 0 && sheet.column + sheet.columns <= GROUND_SHEET_SIDE && sheet.row + sheet.rows <= GROUND_SHEET_SIDE
        && (sheet.heights.empty() || sheet.heights.size() >= corners) && (sheet.depths.empty() || sheet.depths.size() >= corners)
        && (sheet.cells.empty() || sheet.cells.size() >= (cells + 7) / 8) && std::isfinite(sheet.level) && std::isfinite(sheet.corner.x)
        && std::isfinite(sheet.corner.y) && std::isfinite(sheet.origin.x) && std::isfinite(sheet.origin.y) && std::isfinite(sheet.origin.z);
}

bool Sound(const BuildingSheet& sheet) {
    if (sheet.columns == 0 || sheet.rows == 0 || sheet.columns >= BUILDING_SHEET_VERTICES || sheet.rows >= BUILDING_SHEET_VERTICES) {
        return false;
    }

    const uint64_t corners = (static_cast<uint64_t>(sheet.columns) + 1) * (static_cast<uint64_t>(sheet.rows) + 1);
    const uint64_t cells = static_cast<uint64_t>(sheet.columns) * sheet.rows;
    return corners <= BUILDING_SHEET_VERTICES && sheet.heights.size() >= corners && (sheet.cells.empty() || sheet.cells.size() >= cells)
        && std::isfinite(sheet.corner.x) && std::isfinite(sheet.corner.y) && std::isfinite(sheet.corner.z);
}

} // namespace

bool HasWater(const WaterSettings& settings) {
    return settings.waterDetail > 0;
}

LiquidKind KindOfLiquid(const LiquidTable& table) {
    if (table.material != WATER_MATERIAL || table.materialFlags != WATER_MATERIAL_FLAGS || table.vertexFormat != WATER_VERTEX_FORMAT) {
        return LiquidKind::Other;
    }

    if (SameLetters(table.depthName, OCEAN_NAME)) {
        return LiquidKind::Ocean;
    }

    return SameLetters(table.depthName, RIVER_NAME) || SameLetters(table.depthName, BUILDING_NAME) ? LiquidKind::River : LiquidKind::Other;
}

bool GroundSheetSize(const GroundSheet& sheet, uint32_t& vertices, uint32_t& indices) {
    if (!Sound(sheet)) {
        return false;
    }

    vertices = (sheet.columns + 1u) * (sheet.rows + 1u);
    indices = static_cast<uint32_t>(sheet.columns) * sheet.rows * 6;
    return true;
}

bool BuildingSheetSize(const BuildingSheet& sheet, uint32_t& vertices, uint32_t& indices) {
    if (!Sound(sheet)) {
        return false;
    }

    vertices = (sheet.columns + 1) * (sheet.rows + 1);
    indices = sheet.columns * sheet.rows * 6;
    return true;
}

bool BuildGroundSheet(const GroundSheet& sheet, const WaterValues& values, std::span<WaterVertex> vertices, std::span<uint16_t> indices, WaterMesh& mesh) {
    uint32_t corners = 0;
    uint32_t most = 0;

    if (!GroundSheetSize(sheet, corners, most) || vertices.size() < corners || indices.size() < most) {
        return false;
    }

    const float full = values.fullDepth > 0.0f ? values.fullDepth : 1.0f;
    WaterMesh made;
    made.vertices = corners;
    made.lowest = made.highest = sheet.level;

    for (uint32_t row = 0; row <= sheet.rows; row++) {
        for (uint32_t column = 0; column <= sheet.columns; column++) {
            const uint32_t corner = row * (sheet.columns + 1u) + column;
            // The first axis of the world runs down the rows, the second down the columns.
            const float x = sheet.corner.x - (sheet.row + row) * CELL;
            const float y = sheet.corner.y - (sheet.column + column) * CELL;
            const float height = sheet.heights.empty() ? sheet.level : NumberOr(sheet.heights[corner], sheet.level);
            const float share = sheet.depths.empty() ? 1.0f : std::min(1.0f, sheet.depths[corner] / full);
            vertices[corner] = { { x - sheet.origin.x, y - sheet.origin.y, height - sheet.origin.z }, { 1.0f, 1.0f, 1.0f, 1.0f }, { x * COORDINATES_A_YARD, y * COORDINATES_A_YARD }, { 0.0f, share } };
        }
    }

    const auto there = [&](uint32_t cell) { return sheet.cells.empty() || (sheet.cells[cell / 8] >> (cell % 8) & 1) != 0; };
    made.indices = WriteCells(sheet.columns, sheet.rows, there, indices);
    bool first = true;

    // The heights of the corners no cell touches are not those of the surface: only what is drawn counts.
    for (uint32_t i = 0; i < made.indices; i++) {
        const float height = vertices[indices[i]].place[2] + sheet.origin.z;
        made.lowest = first ? height : std::min(made.lowest, height);
        made.highest = first ? height : std::max(made.highest, height);
        first = false;
    }

    mesh = made;
    return true;
}

bool BuildBuildingSheet(const BuildingSheet& sheet, const WaterValues& values, std::span<WaterVertex> vertices, std::span<uint16_t> indices, WaterMesh& mesh) {
    uint32_t corners = 0;
    uint32_t most = 0;

    if (!BuildingSheetSize(sheet, corners, most) || vertices.size() < corners || indices.size() < most) {
        return false;
    }

    const float share = Share(values.buildingDepth);
    WaterMesh made;
    made.vertices = corners;
    made.lowest = made.highest = sheet.corner.z;

    for (uint32_t row = 0; row <= sheet.rows; row++) {
        for (uint32_t column = 0; column <= sheet.columns; column++) {
            const uint32_t corner = row * (sheet.columns + 1) + column;
            const float x = sheet.corner.x + column * CELL;
            const float y = sheet.corner.y + row * CELL;
            const float height = NumberOr(sheet.heights[corner], sheet.corner.z);
            vertices[corner] = { { x, y, height }, { 1.0f, 1.0f, 1.0f, 1.0f }, { x * COORDINATES_A_YARD, y * COORDINATES_A_YARD }, { 0.0f, share } };
        }
    }

    const auto there = [&](uint32_t cell) { return sheet.cells.empty() || (sheet.cells[cell] & BUILDING_CELL_EMPTY) != BUILDING_CELL_EMPTY; };
    made.indices = WriteCells(sheet.columns, sheet.rows, there, indices);
    bool first = true;

    for (uint32_t i = 0; i < made.indices; i++) {
        const float height = vertices[indices[i]].place[2];
        made.lowest = first ? height : std::min(made.lowest, height);
        made.highest = first ? height : std::max(made.highest, height);
        first = false;
    }

    mesh = made;
    return true;
}

WaterChoice ChooseWater(const WaterSettings& settings, const WaterHas& has, bool listFogs, bool under) {
    WaterChoice choice;

    if (!HasWater(settings)) {
        return choice;
    }

    // The mirror: 0 nothing, 1 one colour, 2 the scene, 3 the scene from a copy of the size of the screen.
    const uint32_t mirror = std::min(settings.waterDetail, settings.reflectionMode);
    // The lowest water holds what is seen through it to the lower refraction.
    const uint32_t through = std::min(settings.refraction, settings.waterDetail >= 2 ? 2u : 1u);
    choice.drawn = true;
    choice.programs.vertex = { VERTEX_FILE, 0, Stage::Vertex };
    choice.programs.pixel = { under ? BELOW_FILE : ABOVE_FILE, listFogs ? 0 : WITHOUT_LIST, Stage::Pixel };
    choice.readsDepth = has.viewDepth;
    choice.seesThrough = has.sceneCopy && through > 0;
    // Seen from under, the surface mirrors nothing.
    choice.mirrorsScene = has.sceneCopy && mirror >= 2 && !under;
    choice.readsScene = choice.seesThrough || choice.mirrorsScene;
    // One copy serves both: its size is that of what is seen through, and of the mirror when nothing is.
    choice.halfCopy = choice.readsScene && !(choice.seesThrough ? through >= 2 : mirror >= 3);
    choice.reflectionServed = under ? 0 : choice.mirrorsScene ? 2 : std::min(mirror, 1u);
    return choice;
}

WaterPlan PlanWater(std::span<const WaterChoice> choices) {
    WaterPlan plan;
    const bool drawn = std::ranges::any_of(choices, [](const WaterChoice& choice) { return choice.drawn; });

    if (std::ranges::any_of(choices, [](const WaterChoice& choice) { return choice.drawn && choice.readsScene; })) {
        plan.steps[plan.count++] = WaterStep::CopyScene;
        plan.halfCopy = std::ranges::all_of(choices, [](const WaterChoice& choice) { return !choice.drawn || !choice.readsScene || choice.halfCopy; });
    }

    if (drawn) {
        plan.steps[plan.count++] = WaterStep::Draw;
    }

    return plan;
}

bool FillWaterVertex(const SceneFrame& frame, const WaterView& view, const WaterPlace& place, const WaterLiquid& liquid, const WaterValues& values, const WaterMoment& moment, std::span<std::byte> to) {
    WaterVertexBlock block = {};
    const Matrix& toGround = place.toGround;
    const Matrix& toView = frame.frame.groundToView;

    for (uint32_t row = 0; row < MATRIX_SIDE; row++) {
        block.toEye[row] = HeldRow(toGround, row);
        block.toClip[row] = HeldRow(frame.frame.viewToClip, row);

        // The space of the vertices to ground space, then to the view: the move last, so that no move adds nothing.
        const auto through = [&](uint32_t i) {
            const float turned = At(toGround, row, 0) * At(toView, 0, i) + At(toGround, row, 1) * At(toView, 1, i) + At(toGround, row, 2) * At(toView, 2, i);
            return row == MATRIX_MOVE_ROW ? At(toView, MATRIX_MOVE_ROW, i) + turned : turned;
        };

        block.toView[row] = { through(0), through(1), through(2), row == MATRIX_MOVE_ROW ? 1.0f : 0.0f };
    }

    block.toEye[MATRIX_MOVE_ROW] = { At(toGround, MATRIX_MOVE_ROW, 0) - view.eye.x, At(toGround, MATRIX_MOVE_ROW, 1) - view.eye.y, At(toGround, MATRIX_MOVE_ROW, 2) - view.eye.z, 1.0f };
    block.cutPlane = { view.cutPlane[0], view.cutPlane[1], view.cutPlane[2], view.cutPlane[3] };

    const auto number = [&](uint32_t i) { return NumberOr(liquid.numbers[i], WaterLiquid{}.numbers[i]); };
    const float thirdSize = number(THIRD_SIZE);
    Turned(number(WIDE_SIZE), number(WIDE_TURN), block.first);
    Turned(number(WIDE_SIZE), number(WIDE_TURN), block.second);
    block.depth[0] = { 1.0f, 0.0f, 0.0f, 0.0f };
    block.depth[1] = { 0.0f, number(DEPTH_SIZE), 0.0f, 0.0f };
    block.depth[3] = { 0.0f, 0.0f, 0.0f, 1.0f };
    Turned(thirdSize, number(THIRD_TURN), block.third);

    // The shifts go through the third matrix: one repeat of it is 1 / its size, and only a turn of whole quarters keeps
    // a repeat whole. Then the shift is brought back to one repeat, and never grows with the time.
    const double repeat = thirdSize > 0.0f && WholeQuarters(number(THIRD_TURN)) ? 1.0 / static_cast<double>(thirdSize) : 0.0;
    const auto shift = [&](float speed) {
        const double moved = static_cast<double>(NumberOr(speed, 0.0f)) * moment.time;
        return static_cast<float>(repeat > 0.0 ? Part(moved / repeat) * repeat : std::isfinite(moved) ? moved + 0.0 : 0.0);
    };

    // The foam sways with the sine of 4 times and the cosine of 2 times this: both come back after pi.
    const double foamTime = std::isfinite(moment.time) ? std::fmod(moment.time, std::numbers::pi) : 0.0;
    // The program adds the first shift and takes the second away, and reads the second layer mirrored: the same sign
    // would move both the same way, as one sheet. So the second is turned, and two speeds above 0 slide against each other.
    block.moment = { static_cast<float>(foamTime), shift(values.firstSpeed), shift(-values.secondSpeed), thirdSize };

    // A guess: the flow carries both layers, and the foam with the first, along its direction.
    const double flowed = static_cast<double>(NumberOr(liquid.flowSpeed, 0.0f)) * static_cast<double>(NumberOr(values.flowScale, 0.0f)) * moment.time;

    if (flowed != 0.0 && std::isfinite(flowed)) {
        const double direction = static_cast<double>(NumberOr(liquid.flowDirection, 0.0f)) * std::numbers::pi / 180;
        const double x = flowed * std::cos(direction);
        const double y = flowed * std::sin(direction);
        // Brought back to one repeat as the shifts are, a repeat that is whole for the foam as well.
        const double whole = WholeWithFoam(repeat);
        const auto held = [&](double moved) { return static_cast<float>(whole > 0.0 ? Part(moved / whole) * whole : moved); };
        // A pattern glides by what its coordinates lose. The second layer reads the ground mirrored.
        block.first[3] = { held(-(x * block.first[0].x + y * block.first[1].x)), held(-(x * block.first[0].y + y * block.first[1].y)), 0.0f, 1.0f };
        block.second[3] = { held(x * block.second[0].x + y * block.second[1].x), held(x * block.second[0].y + y * block.second[1].y), 0.0f, 1.0f };
    }

    return Give(block, to);
}

bool FillWaterPixel(const SceneFrame& frame, const WaterView& view, const WaterChoice& choice, const WaterLiquid& liquid, const WaterValues& values, const WaterLight& light, std::span<std::byte> to) {
    WaterPixelBlock block = {};
    const Light& sun = frame.frame.light;
    const Matrix& toView = frame.frame.groundToView;
    const Matrix& toClip = frame.frame.viewToClip;

    block.towardSun = { -sun.sunDirection.x, -sun.sunDirection.y, -sun.sunDirection.z, 0.0f };
    block.ambient = WithW(sun.skyAmbient, 0.0f);
    block.sunColour = WithW(sun.sunColour, 0.0f);
    block.glintColour = WithW(sun.sunColour, std::max(NumberOr(values.glintPower, LEAST_GLINT_POWER), LEAST_GLINT_POWER));
    block.grid = { 0.0f, 0.0f, 0.0f, view.fogGrid ? SWITCH_ON : 0.0f };

    // Never a count of 0 in the program that mixes the list: it draws nothing then.
    const uint32_t fogs = std::max(MixedFogs(frame.frame), 1u);
    const auto fog = [&](uint32_t i) { return i < fogs ? static_cast<float>(i) : 0.0f; };
    block.firstFog = { fog(0), 0.0f, 0.0f, 0.0f };
    block.otherFogs = { fog(1), fog(2), fog(3), static_cast<float>(fogs) };

    if (choice.mirrorsScene) {
        // An axis of the world through the view, then to clip space; the eye itself is where the view starts.
        for (uint32_t axis = 0; axis < MATRIX_SIDE; axis++) {
            const auto number = [&](uint32_t i) {
                return axis == MATRIX_MOVE_ROW ? At(toClip, MATRIX_MOVE_ROW, i) : At(toClip, 0, i) * At(toView, axis, 0) + At(toClip, 1, i) * At(toView, axis, 1) + At(toClip, 2, i) * At(toView, axis, 2);
            };

            block.eyeToClip[axis] = { number(0), number(1), number(2), number(3) };
        }
    } else {
        // Every mirrored ray lands outside the screen, where the program takes the one colour.
        block.eyeToClip[MATRIX_MOVE_ROW] = { 2.0f, 2.0f, 0.0f, 1.0f };
    }

    block.toPicture = { 0.5f, view.clipUpIsPictureTop ? -0.5f : 0.5f, 0.5f, 0.5f };
    // Nobody raises this one.
    block.reflected = choice.reflectionServed >= 1 ? WithW(NumbersOr(light.reflected, 0.0f), 0.0f) : Row{};

    const bool ocean = liquid.kind == LiquidKind::Ocean;
    // Opaque where nothing is seen through: the flat picture read in place of the scene then does not show.
    const auto opacity = [&](float given) { return choice.seesThrough ? Share(given) : 1.0f; };
    // In linear light the program from above raises the two colours itself: it is given what it raises back to them.
    // The one from under takes them as they are.
    const bool raised = sun.linear && choice.programs.pixel.container == ABOVE_FILE;
    const auto colour = [&](const Vector3& given) {
        const Vector3 sound = NumbersOr(given, 0.0f);
        return raised ? Vector3{ Unraised(sound.x), Unraised(sound.y), Unraised(sound.z) } : sound;
    };
    const auto number = [&](uint32_t i) { return NumberOr(liquid.numbers[i], WaterLiquid{}.numbers[i]); };
    block.close = WithW(colour(ocean ? light.oceanClose : light.riverClose), opacity(ocean ? light.oceanCloseOpacity : light.riverCloseOpacity));
    block.far = WithW(colour(ocean ? light.oceanFar : light.riverFar), opacity(ocean ? light.oceanFarOpacity : light.riverFarOpacity));
    block.foam = { 0.0f, number(FOAM), 0.0f, 0.0f };
    block.waves = { 0.0f, number(WAVES_SECOND), 0.0f, number(WAVES) };
    block.glint = { 0.0f, 0.0f, number(GLINT_SUN), number(GLINT) };
    return Give(block, to);
}

bool FillWaterVertexRecord(const WaterBlocks& blocks, const SceneFrame& frame, std::span<std::byte> to) {
    Record record = MakeUnreadRecord(blocks.unread, frame.black, frame.frame.clampSampler);
    record.blocks[WATER_BLOCK_REGISTER] = blocks.vertex;
    return Give(record, to);
}

bool FillWaterPixelRecord(const SceneFrame& frame, const WaterChoice& choice, const WaterSlots& slots, const WaterPictures& pictures, const WaterBlocks& blocks, std::span<std::byte> to) {
    Record record = MakeUnreadRecord(blocks.unread, frame.black, frame.frame.clampSampler);
    record.blocks[WATER_BLOCK_REGISTER] = blocks.pixel;
    record.blocks[PIXEL_SCENE_REGISTER] = blocks.scene;
    record.blocks[PIXEL_SCREEN_REGISTER] = blocks.screen;
    record.blocks[PIXEL_LIGHT_REGISTER] = blocks.light;

    const uint32_t scene = choice.readsScene ? slots.sceneCopy : frame.black;
    record.images[SCENE_COPY_IMAGE] = scene;
    record.images[MIRRORED_IMAGE] = scene;
    record.images[WAVES_IMAGE] = pictures.hasWaves ? pictures.waves : slots.flatWaves;
    record.images[VIEW_DEPTH_IMAGE] = choice.readsDepth ? frame.viewDepth : slots.farDepth;
    record.images[FOAM_IMAGE] = pictures.hasFoam ? pictures.foam : frame.black;
    record.images[FOG_GRID_IMAGE] = frame.frame.fogGrid;
    record.samplers[WAVES_IMAGE] = frame.frame.layerSampler;
    record.samplers[FOAM_IMAGE] = frame.frame.layerSampler;
    record.samplers[VIEW_DEPTH_IMAGE] = frame.nearestSampler;
    record.samplers[FOG_GRID_SAMPLER] = frame.frame.clampSampler;
    return Give(record, to);
}

} // namespace ModernPrograms
