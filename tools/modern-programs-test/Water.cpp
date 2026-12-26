// The checks of the water that need no graphics device: the surface of a sheet, the choice of programs by setting, the steps
// of a frame, the places of what the blocks hold, written here a second time as rows, the records, and with a player's
// files what the programs read.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <numbers>
#include <set>
#include <vector>
#include "engine/graphics/device/modern-programs/Container.h"
#include "engine/graphics/device/modern-programs/Translate.h"
#include "engine/graphics/device/modern-programs/Water.h"
#include "tools/modern-programs-test/Blocks.h"
#include "tools/modern-programs-test/Test.h"

namespace ModernProgramsTest {

using namespace ModernPrograms;

namespace {

uint32_t g_failures = 0;

void Expect(bool right, const char* what) {
    if (!right) {
        g_failures++;
        printf("wrong: water: %s\n", what);
    }
}

constexpr std::byte UNTOUCHED{ 0xA5 };
constexpr uint64_t UNREAD = 0x1000;
constexpr float NO_NUMBER = std::numeric_limits<float>::quiet_NaN();
constexpr double CELL = 1600.0 / 3.0 / 128.0;

/// Fills memory of the right size with a guard behind it, then memory one byte short, which must stay as it was.
template <typename Fill>
Bytes Filled(size_t size, const Fill& fill, const char* what) {
    constexpr size_t GUARD = 32;
    Bytes bytes(size + GUARD, UNTOUCHED);
    Expect(fill(std::span<std::byte>(bytes.data(), size)), what);
    Expect(std::all_of(bytes.begin() + static_cast<ptrdiff_t>(size), bytes.end(), [](std::byte byte) { return byte == UNTOUCHED; }), "a fill wrote past its size");

    Bytes small(size, UNTOUCHED);
    Expect(!fill(std::span<std::byte>(small.data(), size - 1)), "a fill refuses memory that is too small");
    Expect(std::all_of(small.begin(), small.end(), [](std::byte byte) { return byte == UNTOUCHED; }), "a refused fill writes nothing");

    bytes.resize(size);
    return bytes;
}

WaterLiquid SomeLiquid() {
    WaterLiquid liquid;

    for (uint32_t i = 0; i < LIQUID_NUMBERS; i++) {
        liquid.numbers[i] = 0.25f + 0.125f * static_cast<float>(i);
    }

    // The turns: a quarter for the wide layers, none for the third matrix.
    liquid.numbers[1] = 90.0f;
    liquid.numbers[3] = 2.0f;
    liquid.numbers[5] = 0.0f;
    return liquid;
}

WaterLight SomeLight() {
    WaterLight light;
    light.riverClose = { 0.11f, 0.12f, 0.13f };
    light.riverFar = { 0.21f, 0.22f, 0.23f };
    light.oceanClose = { 0.31f, 0.32f, 0.33f };
    light.oceanFar = { 0.41f, 0.42f, 0.43f };
    light.riverCloseOpacity = 0.45f;
    light.riverFarOpacity = 0.75f;
    light.oceanCloseOpacity = 0.55f;
    light.oceanFarOpacity = 0.95f;
    light.glint = { 0.8f, 0.7f, 0.6f };
    light.reflected = { 0.5f, 0.6f, 0.7f };
    return light;
}

const WaterSettings BEST;
const WaterHas ALL;

// ---------------------------------------------------------------------------------------------------------------

void CheckKinds() {
    Expect(KindOfLiquid({ 1, 1, 0, "proceduralRiverDepthTex" }) == LiquidKind::River, "a river is taken");
    Expect(KindOfLiquid({ 1, 1, 0, "PROCEDURALOCEANDEPTHTEX" }) == LiquidKind::Ocean, "an ocean is taken, whatever the capitals");
    Expect(KindOfLiquid({ 1, 1, 0, "proceduralWmoWaterTex" }) == LiquidKind::River, "the liquid of buildings takes the river colours");
    Expect(KindOfLiquid({ 2, 0, 1, "proceduralRiverDepthTex" }) == LiquidKind::Other, "lava stays with the older drawing");
    Expect(KindOfLiquid({ 3, 1, 0, "proceduralRiverDepthTex" }) == LiquidKind::Other, "another material is not taken");
    Expect(KindOfLiquid({ 1, 1, 3, "proceduralRiverDepthTex" }) == LiquidKind::Other, "another vertex format is not taken");
    Expect(KindOfLiquid({ 1, 3, 0, "proceduralRiverDepthTex" }) == LiquidKind::Other, "other flags are not taken");
    Expect(KindOfLiquid({ 1, 1, 0, "some\\file.blp" }) == LiquidKind::Other, "a liquid with a file for its depth is not taken");
    Expect(KindOfLiquid({ 1, 1, 0, "" }) == LiquidKind::Other, "a liquid without a depth name is not taken");
}

void CheckGroundSheet() {
    // Three cells by two, from the cell (2, 1) of its chunk.
    const float heights[12] = { 5.0f, 5.5f, 6.0f, 6.5f, 7.0f, NO_NUMBER, 8.0f, 8.5f, 9.0f, 9.5f, 10.0f, 99.0f };
    const uint8_t depths[12] = { 0, 32, 64, 128, 255, 1, 2, 3, 4, 5, 6, 7 };
    // Cells 0, 2 and 3 of six: the last corner, with its height of 99, is touched by no cell.
    const uint8_t cells[1] = { 0b001101 };
    GroundSheet sheet;
    // 15 chunks and 30 chunks from the middle of the map.
    sheet.corner = { 500.0f, 1000.0f };
    sheet.column = 2;
    sheet.row = 1;
    sheet.columns = 3;
    sheet.rows = 2;
    sheet.level = 4.0f;
    sheet.heights = heights;
    sheet.depths = depths;
    sheet.cells = cells;
    sheet.origin = { 400.0f, 900.0f, 1.0f };

    uint32_t vertexCount = 0;
    uint32_t indexCount = 0;
    Expect(GroundSheetSize(sheet, vertexCount, indexCount) && vertexCount == 12 && indexCount == 36, "the size of a sheet of the ground");

    std::vector<WaterVertex> vertices(13, WaterVertex{ { -1.0f, -1.0f, -1.0f }, {}, {}, {} });
    std::vector<uint16_t> indices(37, 0xABCD);
    WaterMesh mesh;
    Expect(BuildGroundSheet(sheet, {}, std::span(vertices).first(12), std::span(indices).first(36), mesh), "a sheet of the ground is built");
    Expect(mesh.vertices == 12 && mesh.indices == 18, "a sheet has two triangles for each cell that is there");
    Expect(vertices[12].place[0] == -1.0f && indices[36] == 0xABCD && indices[18] == 0xABCD, "a sheet writes what it says and no more");

    const WaterVertex& first = vertices[0];
    Expect(first.place[0] == static_cast<float>((120 - 1) * CELL - 400.0) && first.place[1] == static_cast<float>((240 - 2) * CELL - 900.0) && first.place[2] == 4.0f, "the first vertex of a sheet, minus its origin");
    const WaterVertex& other = vertices[6];
    Expect(other.place[0] == static_cast<float>((120 - 2) * CELL - 400.0) && other.place[1] == static_cast<float>((240 - 4) * CELL - 900.0) && other.place[2] == 7.0f, "rows go down the first axis, columns down the second");
    Expect(other.coordinates[0] == static_cast<float>((120 - 2) * CELL) * 0.06f && other.coordinates[1] == static_cast<float>((240 - 4) * CELL) * 0.06f, "the coordinates are the world place, whatever the origin");
    Expect(first.colour[0] == 1.0f && first.colour[1] == 1.0f && first.colour[2] == 1.0f && first.colour[3] == 1.0f, "the colour of a vertex is white");
    Expect(vertices[0].depth[1] == 0.0f && vertices[1].depth[1] == 0.5f && vertices[2].depth[1] == 1.0f && vertices[3].depth[1] == 1.0f && vertices[4].depth[1] == 1.0f && vertices[0].depth[0] == 0.0f,
        "the depth share is the byte over 64, 1 at most");
    Expect(vertices[5].place[2] == 3.0f, "a height that is no number is the level");

    const uint16_t wanted[18] = { 0, 1, 5, 0, 5, 4, 2, 3, 7, 2, 7, 6, 4, 5, 9, 4, 9, 8 };
    Expect(std::equal(std::begin(wanted), std::end(wanted), indices.begin()), "the triangles of the cells that are there, in order");
    Expect(mesh.lowest == 4.0f && mesh.highest == 9.5f, "the heights of a sheet are those of the corners its cells touch");

    std::vector<WaterVertex> again(12);
    std::vector<uint16_t> againIndices(36);
    WaterMesh againMesh;
    BuildGroundSheet(sheet, {}, again, againIndices, againMesh);
    Expect(std::memcmp(again.data(), vertices.data(), 12 * sizeof(WaterVertex)) == 0 && std::equal(againIndices.begin(), againIndices.begin() + 18, indices.begin()), "the same sheet gives the same bytes");

    // Refusals write nothing.
    std::vector<WaterVertex> small(11, WaterVertex{ { -1.0f, -1.0f, -1.0f }, {}, {}, {} });
    WaterMesh untouched;
    untouched.vertices = 77;
    Expect(!BuildGroundSheet(sheet, {}, small, indices, untouched) && small[0].place[0] == -1.0f && untouched.vertices == 77, "a sheet refuses memory one vertex short");
    Expect(!BuildGroundSheet(sheet, {}, vertices, std::span(indices).first(35), untouched) && untouched.vertices == 77, "a sheet refuses memory one index short");

    GroundSheet wide = sheet;
    wide.column = 6;
    Expect(!GroundSheetSize(wide, vertexCount, indexCount) && !BuildGroundSheet(wide, {}, vertices, indices, untouched), "a sheet that leaves its chunk is refused");
    GroundSheet empty = sheet;
    empty.rows = 0;
    Expect(!BuildGroundSheet(empty, {}, vertices, indices, untouched), "a sheet without a row is refused");
    GroundSheet shortHeights = sheet;
    shortHeights.heights = std::span(heights).first(11);
    Expect(!BuildGroundSheet(shortHeights, {}, vertices, indices, untouched), "a sheet whose heights end early is refused");
    GroundSheet shortCells = sheet;
    shortCells.cells = {};
    shortCells.depths = std::span(depths).first(3);
    Expect(!BuildGroundSheet(shortCells, {}, vertices, indices, untouched), "a sheet whose depths end early is refused");
    GroundSheet nowhere = sheet;
    nowhere.corner.x = NO_NUMBER;
    Expect(!BuildGroundSheet(nowhere, {}, vertices, indices, untouched) && untouched.vertices == 77, "a sheet at a place that is no number is refused");

    // Without heights, depths or cells: flat at its level, the far colour, every cell.
    GroundSheet flat;
    flat.corner = { 0.0f, 0.0f };
    flat.level = 12.0f;
    std::vector<WaterVertex> all(GROUND_SHEET_VERTICES);
    std::vector<uint16_t> allIndices(GROUND_SHEET_INDICES);
    Expect(BuildGroundSheet(flat, {}, all, allIndices, mesh) && mesh.vertices == 81 && mesh.indices == 384 && all[80].place[2] == 12.0f && all[40].depth[1] == 1.0f && mesh.lowest == 12.0f && mesh.highest == 12.0f,
        "a sheet without heights is flat at its level, whole, in the far colour");
    Expect(allIndices[383] == 79 && *std::max_element(allIndices.begin(), allIndices.end()) == 80, "the indices of a whole sheet stay in its vertices");

    const uint8_t none[1] = { 0 };
    GroundSheet hollow = sheet;
    hollow.cells = none;
    Expect(BuildGroundSheet(hollow, {}, vertices, indices, mesh) && mesh.indices == 0 && mesh.lowest == 4.0f, "a sheet without a cell draws nothing");

    WaterValues deep;
    deep.fullDepth = 128.0f;
    BuildGroundSheet(sheet, deep, vertices, indices, mesh);
    Expect(vertices[2].depth[1] == 0.5f, "the depth at which the far colour is whole is a value");
}

/// The corners two chunks share are the same bytes from both sides, all over a map and along both axes, with the corner of each chunk rounded
/// its own way.
void CheckSharedCorners() {
    std::vector<WaterVertex> nearSide(GROUND_SHEET_VERTICES);
    std::vector<WaterVertex> farSide(GROUND_SHEET_VERTICES);
    std::vector<uint16_t> indices(GROUND_SHEET_INDICES);
    constexpr float CHUNK = 1600.0f / 3.0f / 16.0f;
    constexpr uint32_t SIDE = GROUND_SHEET_SIDE + 1;
    uint32_t apart = 0;

    const auto build = [&](Vector2 corner, std::vector<WaterVertex>& to) {
        GroundSheet sheet;
        WaterMesh mesh;
        sheet.origin = { 534.0f, -1068.0f, 3.0f };
        sheet.corner = corner;
        apart += !BuildGroundSheet(sheet, {}, to, indices, mesh);
    };

    for (int chunk = -511; chunk < 512; chunk++) {
        // The one counts from the middle of the map, the other down from its corner.
        const float here = chunk * CHUNK;
        const float next = 51200.0f / 3.0f - (513 - chunk) * CHUNK;
        build({ here, here }, nearSide);
        build({ next, here }, farSide);

        for (uint32_t i = 0; i < SIDE; i++) {
            apart += std::memcmp(&nearSide[GROUND_SHEET_SIDE * SIDE + i], &farSide[i], sizeof(WaterVertex)) != 0;
        }

        build({ here, next }, farSide);

        for (uint32_t i = 0; i < SIDE; i++) {
            apart += std::memcmp(&nearSide[i * SIDE + GROUND_SHEET_SIDE], &farSide[i * SIDE], sizeof(WaterVertex)) != 0;
        }
    }

    Expect(apart == 0, "two chunks give the corners they share the same bytes");
}

void CheckChoice() {
    const WaterChoice best = ChooseWater(BEST, ALL, true, false);
    Expect(best.drawn && best.programs.vertex == ProgramName{ "procwater", 0, Stage::Vertex } && best.programs.pixel == ProgramName{ "procwaterabove", 0, Stage::Pixel }, "the programs of the best water");
    Expect(best.readsScene && best.readsDepth && !best.readsReflection && best.seesThrough && best.mirrorsScene, "the best water reads the scene and the depth");
    Expect(best.reflectionServed == 2 && best.ripplesServed == 0 && !best.halfCopy, "the second mirror picture and the ripples are not served yet");
    Expect(ChooseWater(BEST, ALL, false, false).programs.pixel.entry == 1, "without a list of fogs the program that mixes none");

    const WaterChoice under = ChooseWater(BEST, ALL, true, true);
    Expect(under.programs.pixel == ProgramName{ "procwaterbelow", 0, Stage::Pixel } && under.readsScene && under.seesThrough && !under.mirrorsScene && under.reflectionServed == 0, "from under the surface");
    Expect(ChooseWater(BEST, ALL, false, true).programs.pixel.entry == 1, "from under without a list of fogs");

    WaterSettings off = BEST;
    off.waterDetail = 0;
    const WaterChoice none = ChooseWater(off, ALL, true, false);
    Expect(!HasWater(off) && !none.drawn && none == WaterChoice{}, "off names nothing");
    Expect(HasWater(BEST), "the best water is on");

    WaterSettings cheap = BEST;
    cheap.waterDetail = 1;
    cheap.refraction = 0;
    const WaterChoice low = ChooseWater(cheap, ALL, true, false);
    Expect(low.drawn && !low.readsScene && !low.seesThrough && !low.mirrorsScene && low.readsDepth && low.programs == best.programs, "one mirrored colour and no refraction go without the copy of the scene");
    Expect(low.reflectionServed == 1 && ChooseWater(BEST, { true, false }, true, false) == low, "a caller without a copy is served the same");

    WaterSettings sky = BEST;
    sky.waterDetail = 1;
    const WaterChoice skyOnly = ChooseWater(sky, ALL, true, false);
    Expect(skyOnly.readsScene && skyOnly.seesThrough && !skyOnly.mirrorsScene && skyOnly.reflectionServed == 1 && skyOnly.halfCopy, "level 1 mirrors the colour of the sky and is seen through half a copy");
    sky.refraction = 1;
    Expect(ChooseWater(sky, ALL, true, false).halfCopy && ChooseWater(sky, ALL, true, true).halfCopy, "the lower refraction without a mirror asks for half a copy");
    WaterSettings half = BEST;
    half.refraction = 1;
    Expect(ChooseWater(half, ALL, true, false).halfCopy && ChooseWater(half, ALL, true, true).halfCopy && ChooseWater(half, ALL, true, false).mirrorsScene, "the lower refraction asks for half a copy, mirrored or not");
    half.refraction = 0;
    Expect(!ChooseWater(half, ALL, true, false).halfCopy, "the best mirror alone asks for the whole copy");
    half.waterDetail = 2;
    Expect(ChooseWater(half, ALL, true, false).halfCopy && ChooseWater(half, ALL, true, false).mirrorsScene, "the mirror of level 2 alone is served by half a copy");
    half.reflectionMode = 2;
    half.waterDetail = 3;
    Expect(ChooseWater(half, ALL, true, false).halfCopy, "the lesser of the two settings counts for the size too");
    WaterSettings two = BEST;
    two.waterDetail = 2;
    Expect(ChooseWater(two, ALL, true, false) == best, "level 3 is served as level 2");
    two.waterDetail = 3;
    two.reflectionMode = 1;
    const WaterChoice lesser = ChooseWater(two, ALL, true, false);
    Expect(!lesser.mirrorsScene && lesser.reflectionServed == 1 && lesser.seesThrough && !lesser.halfCopy, "the mirror is that of the lesser of the two settings");

    const WaterChoice blind = ChooseWater(cheap, { false, true }, true, false);
    Expect(!blind.readsDepth && !blind.readsScene && !blind.readsReflection, "the lowest goes without any of the three pictures");

    WaterSettings opaque = BEST;
    opaque.refraction = 0;
    const WaterChoice mirror = ChooseWater(opaque, ALL, true, false);
    Expect(mirror.readsScene && !mirror.seesThrough && mirror.mirrorsScene, "without refraction the copy is still mirrored");
    WaterSettings dull = BEST;
    dull.reflectionMode = 0;
    const WaterChoice clear = ChooseWater(dull, ALL, true, false);
    Expect(clear.readsScene && clear.seesThrough && !clear.mirrorsScene && clear.reflectionServed == 0, "without reflection the copy is still seen through, and nothing is mirrored");
    dull.refraction = 0;
    Expect(!ChooseWater(dull, ALL, true, false).readsScene, "without refraction and reflection no copy is read");
    Expect(!ChooseWater(opaque, ALL, true, true).readsScene, "from under without refraction no copy is read");

    // The steps.
    Expect(PlanWater({}).count == 0, "no sheet, no step");
    const WaterChoice both[2] = { low, best };
    const WaterPlan plan = PlanWater(both);
    Expect(plan.count == 2 && plan.steps[0] == WaterStep::CopyScene && plan.steps[1] == WaterStep::Draw, "the copy, then the sheets");
    const WaterPlan lowPlan = PlanWater(std::span(&low, 1));
    Expect(lowPlan.count == 1 && lowPlan.steps[0] == WaterStep::Draw && !lowPlan.halfCopy, "the cheap level plans no copy");
    Expect(!plan.halfCopy, "one choice that wants the whole copy has it");
    const WaterChoice halves[3] = { skyOnly, low, none };
    Expect(PlanWater(halves).halfCopy && PlanWater(halves).count == 2, "half a copy when no choice wants more");
    const WaterChoice mixed[2] = { skyOnly, best };
    Expect(!PlanWater(mixed).halfCopy, "half and whole is whole");
    Expect(PlanWater(std::span(&none, 1)).count == 0, "off plans nothing");
}

void CheckVertexBlock() {
    const SceneFrame frame = SomeFrame();
    const WaterLiquid liquid = SomeLiquid();
    WaterView view;
    view.eye = { 10.0f, 20.0f, 30.0f };
    view.cutPlane = { 0.0f, 1.0f, 0.0f, -2.0f };
    WaterPlace place;
    place.toGround.m[12] = 100.0f;
    place.toGround.m[13] = 200.0f;
    place.toGround.m[14] = 300.0f;
    WaterValues values;
    values.firstSpeed = 0.125f;
    values.secondSpeed = 0.25f;
    values.foamRate = 0.5f;
    const WaterMoment moment = { 9.0 };

    const Bytes block = Filled(WATER_VERTEX_BLOCK_BYTES, [&](std::span<std::byte> to) { return FillWaterVertex(frame, view, place, liquid, values, moment, to); }, "the vertex block of the water");
    Expect(RowIs(block, 0, 1, 0, 0, 0) && RowIs(block, 1, 0, 1, 0, 0) && RowIs(block, 2, 0, 0, 1, 0) && RowIs(block, 3, 90, 180, 270, 1), "from the vertices to the world around the eye");
    // The view of SomeFrame: right is -y, up is z, forward is x, from (10, 20, 30).
    Expect(RowIs(block, 4, 0, 0, 1, 0) && RowIs(block, 5, -1, 0, 0, 0) && RowIs(block, 6, 0, 1, 0, 0) && RowIs(block, 7, 20 - 200, -30 + 300, -10 + 100, 1), "from the vertices to the view");
    Expect(RowIs(block, 12, 1.5f, 0, 0, 0) && RowIs(block, 13, 0, 2.5f, 0, 0) && RowIs(block, 14, 0, 0, 1.25f, 1) && RowIs(block, 15, 0, 0, -0.5f, 0), "from the view to clip space");
    Expect(RowsAreZero(block, 8, 11) && RowIs(block, 16, 0, 1, 0, -2), "the plane that cuts");

    const float size = liquid.numbers[0];
    Expect(RowIsNear(block, 17, 0, size, 0, 0) && RowIsNear(block, 18, -size, 0, 0, 0) && RowIs(block, 20, 0, 0, 0, 1), "the first wide layer: its size and its turn");
    Expect(RowIsNear(block, 21, 0, size, 0, 0) && RowIsNear(block, 22, -size, 0, 0, 0) && RowIs(block, 24, 0, 0, 0, 1), "the second wide layer");
    Expect(RowIs(block, 25, 1, 0, 0, 0) && RowIs(block, 26, 0, liquid.numbers[2], 0, 0) && RowIs(block, 28, 0, 0, 0, 1), "the depth pair");
    Expect(RowIs(block, 29, 2, 0, 0, 0) && RowIs(block, 30, -0.0f, 2, 0, 0) && RowIs(block, 32, 0, 0, 0, 1), "the third matrix");
    // 9 seconds: the foam at half its rate, after a whole period of pi; shifts of 1.125 and 2.25, brought back to a repeat of one half.
    Expect(Near(FloatAt(block, 33, 0), static_cast<float>(4.5 - std::numbers::pi)) && Near(FloatAt(block, 33, 1), 0.125f) && Near(FloatAt(block, 33, 2), 0.25f) && FloatAt(block, 33, 3) == 2.0f, "the time of the foam and the two shifts");
    Expect(RowsAreZero(block, 34, 35), "the rows of the ripples are not written");

    // A long time changes nothing of what a short one gives at the same place of the period.
    const auto shiftAt = [&](double time, const WaterLiquid& of) {
        Bytes bytes(WATER_VERTEX_BLOCK_BYTES);
        FillWaterVertex(frame, view, place, of, values, { time }, bytes);
        return FloatAt(bytes, 33, 1);
    };

    Expect(std::abs(shiftAt(4.0e9 + 1.0, liquid) - shiftAt(1.0, liquid)) < 1.0e-4f && shiftAt(4.0e9 + 1.0, liquid) < 0.5f, "after years the shift is still within one repeat");
    Expect(shiftAt(0.0, liquid) == 0.0f, "at time 0 nothing is shifted");
    WaterLiquid turned = liquid;
    turned.numbers[5] = 30.0f;
    Expect(Near(shiftAt(9.0, turned), 1.125f), "through a turn that is no quarter the shift is not brought back");
    Expect(shiftAt(static_cast<double>(NO_NUMBER), liquid) == 0.0f, "a time that is no number shifts nothing");

    Expect(Near(FloatAt(block, 33, 1) + FloatAt(block, 33, 2), 0.375f), "the two shifts");
    // Two equal speeds: the program adds the first and takes the second away from a layer read mirrored, so the two
    // must come with opposite signs to slide against each other.
    WaterValues equal;
    equal.firstSpeed = equal.secondSpeed = 0.125f;
    Bytes against(WATER_VERTEX_BLOCK_BYTES);
    FillWaterVertex(frame, view, place, turned, equal, { 1.0 }, against);
    Expect(Near(FloatAt(against, 33, 1), 0.125f) && Near(FloatAt(against, 33, 2), -0.125f), "equal speeds slide the two layers against each other");
    FillWaterVertex(frame, view, place, liquid, equal, { 1.0 }, against);
    Expect(Near(FloatAt(against, 33, 1), 0.125f) && Near(FloatAt(against, 33, 2), 0.375f), "and the same within one repeat");

    // The flow, a guess: the patterns glide along its direction, so the first layer loses it and the second, read
    // mirrored, gains it. 30 degrees, a wide layer of size 1 without a turn, a third matrix of size one quarter.
    WaterLiquid flowing = liquid;
    flowing.numbers[0] = 1.0f;
    flowing.numbers[1] = 0.0f;
    flowing.numbers[3] = 0.25f;
    flowing.flowDirection = 30.0f;
    flowing.flowSpeed = 2.0f;
    WaterValues scaled = values;
    scaled.flowScale = 0.0625f;
    Bytes flowed(WATER_VERTEX_BLOCK_BYTES);
    FillWaterVertex(frame, view, place, flowing, scaled, { 2.0 }, flowed);
    const float along = 0.25f * std::cos(30.0f * 3.14159265f / 180);
    const float across = 0.25f * std::sin(30.0f * 3.14159265f / 180);
    Expect(Near(FloatAt(flowed, 20, 0), 4.0f - along) && Near(FloatAt(flowed, 20, 1), 4.0f - across) && FloatAt(flowed, 20, 3) == 1.0f, "a flow carries the first layer along its direction");
    Expect(Near(FloatAt(flowed, 24, 0), along) && Near(FloatAt(flowed, 24, 1), across) && FloatAt(flowed, 24, 3) == 1.0f, "and the second, read mirrored");
    // The wide layers turned a quarter: the move is in their turned coordinates.
    flowing.numbers[1] = 90.0f;
    FillWaterVertex(frame, view, place, flowing, scaled, { 2.0 }, flowed);
    Expect(Near(FloatAt(flowed, 20, 0), across) && Near(FloatAt(flowed, 20, 1), 4.0f - along) && Near(FloatAt(flowed, 24, 0), 4.0f - across) && Near(FloatAt(flowed, 24, 1), along), "a flow through a turned layer");
    // Brought back at a repeat of the third matrix, 4 here, never at 1.
    flowing.numbers[1] = 0.0f;
    flowing.flowDirection = 0.0f;
    FillWaterVertex(frame, view, place, flowing, scaled, { 40.0 }, flowed);
    Expect(Near(FloatAt(flowed, 20, 0), 3.0f) && Near(FloatAt(flowed, 24, 0), 1.0f) && FloatAt(flowed, 20, 1) == 0.0f, "a flow is brought back at a repeat of the third matrix");

    // A building that stands turned a quarter: its first axis is the second of the ground.
    WaterPlace stood;
    stood.toGround.m[0] = 0.0f;
    stood.toGround.m[1] = 1.0f;
    stood.toGround.m[4] = -1.0f;
    stood.toGround.m[5] = 0.0f;
    Bytes standing(WATER_VERTEX_BLOCK_BYTES);
    FillWaterVertex(frame, view, stood, liquid, values, moment, standing);
    Expect(RowIsNear(standing, 0, 0, 1, 0, 0) && RowIsNear(standing, 1, -1, 0, 0, 0) && RowIs(standing, 2, 0, 0, 1, 0) && RowIs(standing, 3, -10, -20, -30, 1), "a turned building around the eye");
    Expect(RowIsNear(standing, 4, -1, 0, 0, 0) && RowIsNear(standing, 5, 0, 0, -1, 0) && RowIsNear(standing, 6, 0, 1, 0, 0), "a turned building to the view");

    // The waves of the row. What the program makes of the block: a place, through the matrix of its layer, moved, through the third.
    WaterLiquid sea = liquid;
    sea.numbers[0] = 3.0f;
    sea.numbers[1] = 30.0f;
    sea.numbers[3] = 1.0f;
    sea.numbers[4] = 2.5f;
    sea.numbers[5] = 90.0f;
    sea.numbers[7] = 1.0f;
    sea.numbers[8] = 0.25f;
    WaterValues ofRow;
    ofRow.wavesOfRow = true;
    ofRow.firstSpeed = 0.75f;
    Bytes waves(WATER_VERTEX_BLOCK_BYTES);
    const auto wavesAt = [&](double time) { FillWaterVertex(frame, view, place, sea, ofRow, { time }, waves); };
    // Yards of one repeat of the fine waves of a layer, and their yards a second.
    const auto fineYards = [&](uint32_t layer) { return 533.33333f / (32.0f * FloatAt(waves, 33, 3) * FloatAt(waves, layer, 1) * FloatAt(waves, 29, 0)); };
    const auto yardsASecond = [&](uint32_t layer, uint32_t shift) { return 533.33333f * FloatAt(waves, 33, shift) / FloatAt(waves, layer, 1); };
    wavesAt(1.0);
    Expect(Near(fineYards(17), 66.66667f) && Near(fineYards(21), 26.66667f), "the waves of a sea repeat every 67 and 27 yards");
    Expect(Near(yardsASecond(17, 1), 1.0f), "the wide ones slide by a yard a second");
    // The program takes the second shift away from the ground read mirrored: what is left of a whole repeat goes the other way.
    Expect(std::abs(533.33333f * (1.0f - FloatAt(waves, 33, 2)) / 2.5f - 0.4f) < 1.0e-3f, "and the others by 0.4, against them");
    Expect(RowIsNear(waves, 17, 0, 1, 0, 0) && RowIsNear(waves, 18, -1, 0, 0, 0) && RowIsNear(waves, 29, 1, 0, 0, 0), "along the second axis of the ground, and the foam keeps its size");
    Expect(Near(FloatAt(waves, 33, 0), 1.0f / 3.0f), "the foam sways at a third of the time");
    // Where the fine waves are in their picture must be the same as without bringing the shift back, before and after each return.
    const auto isSmooth = [&](double period) {
        bool smooth = true;

        for (const double time : { 0.4 * period, 0.6 * period, 1.3 * period, 2.7 * period, 5.6 * period, 90.2 * period }) {
            wavesAt(time);
            const double repeats = 32.0 * FloatAt(waves, 33, 3);
            const double apart = repeats * (time * sea.numbers[7] / 533.33333 - FloatAt(waves, 33, 1));
            smooth &= std::abs(apart - std::round(apart)) < 1.0e-3 && FloatAt(waves, 33, 1) <= 5.0f;
        }

        return smooth;
    };
    Expect(isSmooth(533.33333), "the waves of a sea never jump");
    sea.numbers[8] = 0.2f;
    Expect(isSmooth(533.33333), "nor those whose share is no whole part of a repeat");
    sea.numbers[7] = 0.5f;
    sea.numbers[8] = 0.5f;
    wavesAt(1.0);
    Expect(Near(fineYards(17), 33.33333f) && Near(fineYards(21), 13.33333f) && Near(yardsASecond(17, 1), 0.5f), "those of a pond have half the size and half the speed");
    sea.numbers[7] = 0.0f;
    wavesAt(100.0);
    Expect(FloatAt(waves, 33, 1) == 0.0f && FloatAt(waves, 33, 2) == 0.0f, "a row without a speed stands still");
    sea.numbers[4] = 0.0f;
    wavesAt(1.0);
    Expect(RowIsNear(waves, 29, 0, 1, 0, 0) && RowIsNear(waves, 17, 3 * std::cos(std::numbers::pi_v<float> / 6), 1.5f, 0, 0) && FloatAt(waves, 33, 3) == 1.0f && FloatAt(waves, 33, 1) == 0.75f, "a row without a second size keeps one size and the given speeds");

    // The third matrix turned a quarter.
    WaterLiquid quarter = liquid;
    quarter.numbers[5] = 90.0f;
    Bytes quartered(WATER_VERTEX_BLOCK_BYTES);
    FillWaterVertex(frame, view, place, quarter, values, moment, quartered);
    Expect(RowIsNear(quartered, 29, 0, 2, 0, 0) && RowIsNear(quartered, 30, -2, 0, 0, 0), "the third matrix turned a quarter");
    quarter.numbers[3] = NO_NUMBER;
    FillWaterVertex(frame, view, place, quarter, values, moment, quartered);
    Expect(RowIsNear(quartered, 29, 0, 1, 0, 0) && FloatAt(quartered, 33, 3) == 1.0f, "a size that is no number is 1");

    // A mesh at the origin of the frame, as the sheets of the ground with that origin: the view of the frame as it is.
    Bytes plain(WATER_VERTEX_BLOCK_BYTES);
    FillWaterVertex(frame, view, {}, liquid, values, moment, plain);
    Expect(RowIs(plain, 3, -10, -20, -30, 1) && RowIs(plain, 7, 20, -30, -10, 1), "without a move the view of the frame is given as it is");
}

void CheckPixelBlock() {
    SceneFrame frame = SomeFrame();
    const Fog fogs[3] = {};
    frame.frame.fogs = fogs;
    const WaterLiquid liquid = SomeLiquid();
    const WaterLight light = SomeLight();
    WaterView view;
    view.eye = { 10.0f, 20.0f, 30.0f };
    const WaterChoice best = ChooseWater(BEST, ALL, true, false);

    const Bytes block = Filled(WATER_PIXEL_BLOCK_BYTES, [&](std::span<std::byte> to) { return FillWaterPixel(frame, view, best, liquid, {}, light, to); }, "the pixel block of the water");
    Expect(RowIs(block, 0, -0.0f, -0.6f, 0.8f, 0), "toward the sun, in the world's axes");
    Expect(RowsAreZero(block, 1, 2) && RowsAreZero(block, 6, 7), "no fade of the sun and no second light");
    Expect(RowIs(block, 3, 0.1f, 0.2f, 0.3f, 0) && RowIs(block, 4, 0.5f, 0.25f, 0.125f, 0) && RowIs(block, 5, 0.8f, 0.7f, 0.6f, 64), "the light of the frame, and the sun's own colour for the glint");
    Expect(RowIs(block, 8, 0, 0, 0, 0) && RowIs(block, 9, 0, 0, 0, 1) && RowIs(block, 10, 1, 2, 0, 3), "the fogs mixed and the grid");
    // An axis of the world through the view of SomeFrame and its projection.
    Expect(RowIs(block, 16, 0, 0, 1.25f, 1) && RowIs(block, 17, -1.5f, 0, 0, 0) && RowIs(block, 18, 0, 2.5f, 0, 0) && RowIs(block, 19, 0, 0, -0.5f, 0), "from the world around the eye to clip space");
    Expect(RowIs(block, 26, 0.5f, -0.5f, 0.5f, 0.5f) && RowIs(block, 31, 0.5f, 0.6f, 0.7f, 0), "to the pictures of the screen, and the colour mirrored");
    Expect(RowIs(block, 32, 0.11f, 0.12f, 0.13f, 0.45f) && RowIs(block, 33, 0.21f, 0.22f, 0.23f, 0.75f), "the colours of a river");
    Expect(RowIs(block, 36, 0, liquid.numbers[11], 0, 0) && RowIs(block, 38, 0, liquid.numbers[13], 0, liquid.numbers[14]) && RowIs(block, 39, 0, 0, 0, 0.5f), "the foam and the waves of the liquid, and the glint");
    Expect(RowsAreZero(block, 11, 15) && RowsAreZero(block, 20, 25) && RowsAreZero(block, 27, 30) && RowsAreZero(block, 34, 35) && RowIs(block, 37, 0, 0, 0, 0) && RowsAreZero(block, 40, 43), "the rows no program of the water reads");

    const auto filled = [&](const SceneFrame& of, const WaterView& from, const WaterChoice& choice, const WaterLiquid& with, const WaterLight& lit, const WaterValues& values = {}) {
        Bytes bytes(WATER_PIXEL_BLOCK_BYTES);
        FillWaterPixel(of, from, choice, with, values, lit, bytes);
        return bytes;
    };

    WaterLiquid ocean = liquid;
    ocean.kind = LiquidKind::Ocean;
    const Bytes sea = filled(frame, view, best, ocean, light);
    Expect(RowIs(sea, 32, 0.31f, 0.32f, 0.33f, 0.55f) && RowIs(sea, 33, 0.41f, 0.42f, 0.43f, 0.95f), "the colours of an ocean");
    Expect(RowsThatDiffer(block, sea) == std::set<size_t>{ 32, 33 }, "an ocean differs from a river by its colours alone");

    // The cheap level: opaque, and every mirrored ray outside the screen.
    WaterSettings cheap = BEST;
    cheap.waterDetail = 1;
    cheap.refraction = 0;
    const Bytes low = filled(frame, view, ChooseWater(cheap, ALL, true, false), liquid, light);
    Expect(FloatAt(low, 32, 3) == 1.0f && FloatAt(low, 33, 3) == 1.0f && FloatAt(low, 32, 0) == 0.11f, "without the copy the water is opaque in its own colour");
    Expect(RowsAreZero(low, 16, 18) && RowIs(low, 19, 2, 2, 0, 1), "without the copy the mirrored ray lands outside the screen");
    Expect(RowsThatDiffer(block, low) == std::set<size_t>{ 16, 17, 18, 19, 32, 33 }, "the cheap level changes the mirror and the opacity alone");

    WaterSettings dull = BEST;
    dull.reflectionMode = 0;
    const Bytes clear = filled(frame, view, ChooseWater(dull, ALL, true, false), liquid, light);
    Expect(RowIs(clear, 19, 2, 2, 0, 1) && FloatAt(clear, 32, 3) == 0.45f && RowIs(clear, 31, 0, 0, 0, 0), "without reflection the water is still seen through and mirrors no colour");
    dull.reflectionMode = 1;
    Expect(RowIs(filled(frame, view, ChooseWater(dull, ALL, true, false), liquid, light), 31, 0.5f, 0.6f, 0.7f, 0), "the one colour mirrored");

    // Linear light: the program from above raises the two colours itself, so it is given what it raises back to them;
    // the one from under raises nothing, and nobody raises the mirrored colour.
    SceneFrame linear = frame;
    linear.frame.light.linear = true;
    const Bytes raised = filled(linear, view, best, liquid, light);
    const auto back = [](float stored) { return std::pow(stored, 2.2f); };
    Expect(Near(back(FloatAt(raised, 32, 0)), 0.11f) && Near(back(FloatAt(raised, 32, 2)), 0.13f) && Near(back(FloatAt(raised, 33, 1)), 0.22f) && FloatAt(raised, 32, 0) > 0.3f, "in linear light the colours from above are undone first");
    Expect(FloatAt(raised, 32, 3) == 0.45f && FloatAt(raised, 33, 3) == 0.75f && RowIs(raised, 31, 0.5f, 0.6f, 0.7f, 0) && RowsThatDiffer(block, raised) == std::set<size_t>{ 32, 33 }, "in linear light nothing else changes");
    const WaterChoice below = ChooseWater(BEST, ALL, true, true);
    Expect(RowIs(filled(linear, view, below, liquid, light), 32, 0.11f, 0.12f, 0.13f, 0.45f) && RowIs(filled(linear, view, below, liquid, light), 33, 0.21f, 0.22f, 0.23f, 0.75f), "in linear light the colours from under are given as they are");

    // What is no number or no power.
    WaterValues dullGlint;
    dullGlint.glintPower = 0.0f;
    Expect(FloatAt(filled(frame, view, best, liquid, light, dullGlint), 5, 3) == 1.0f, "the glint keeps a power");
    dullGlint.glintPower = NO_NUMBER;
    dullGlint.glintStrength = NO_NUMBER;
    Expect(FloatAt(filled(frame, view, best, liquid, light, dullGlint), 5, 3) == 1.0f && FloatAt(filled(frame, view, best, liquid, light, dullGlint), 39, 3) == 0.0f, "a power and a strength that are no numbers");
    WaterLiquid broken = liquid;
    broken.numbers[11] = NO_NUMBER;
    broken.numbers[14] = NO_NUMBER;
    const Bytes mended = filled(frame, view, best, broken, light);
    Expect(FloatAt(mended, 36, 1) == 0.0f && FloatAt(mended, 38, 3) == 1.0f, "a number of the liquid that is none takes its neutral value");

    WaterView other = view;
    other.clipUpIsPictureTop = false;
    other.fogGrid = false;
    const Bytes turned = filled(frame, other, best, liquid, light);
    Expect(RowIs(turned, 26, 0.5f, 0.5f, 0.5f, 0.5f) && RowIs(turned, 9, 0, 0, 0, 0), "the other way up, and without the fog grid");
    SceneFrame sized = frame;
    sized.frame.width = 8;
    sized.frame.height = 4;
    other.viewportShift = 0.5f;
    Expect(RowIs(filled(sized, other, best, liquid, light), 26, 0.5f, 0.5f, 0.5625f, 0.625f), "a viewport half a pixel off: the middle of the pixel is read");
    other.viewportShift = NO_NUMBER;
    Expect(RowIs(filled(sized, other, best, liquid, light), 26, 0.5f, 0.5f, 0.5f, 0.5f), "a shift that is no number moves nothing");
    sized.frame.width = 0;
    other.viewportShift = 0.5f;
    Expect(RowIs(filled(sized, other, best, liquid, light), 26, 0.5f, 0.5f, 0.5f, 0.625f), "a screen without a width moves nothing across");

    // Fogs: none still counts one, so that the program that mixes them never draws nothing; five are four.
    SceneFrame bare = frame;
    bare.frame.fogs = {};
    Expect(RowIs(filled(bare, view, best, liquid, light), 10, 0, 0, 0, 1), "a frame without fogs still names one");
    const Fog five[5] = {};
    SceneFrame foggy = frame;
    foggy.frame.fogs = five;
    Expect(RowIs(filled(foggy, view, best, liquid, light), 10, 1, 2, 3, 4), "at most four fogs are mixed");

    WaterLight odd = light;
    odd.riverCloseOpacity = 7.0f;
    odd.riverFarOpacity = NO_NUMBER;
    odd.reflected = { NO_NUMBER, 0.5f, 0.5f };
    odd.riverClose.y = NO_NUMBER;
    const Bytes held = filled(frame, view, best, liquid, odd);
    Expect(FloatAt(held, 32, 3) == 1.0f && FloatAt(held, 33, 3) == 1.0f && FloatAt(held, 31, 0) == 0.0f && FloatAt(held, 32, 1) == 0.0f, "an opacity is held between 0 and 1, and a colour that is no number is dark");

    WaterValues sharp;
    sharp.glintPower = 20.0f;
    sharp.glintStrength = 0.75f;
    Expect(FloatAt(filled(frame, view, best, liquid, light, sharp), 5, 3) == 20.0f && FloatAt(filled(frame, view, best, liquid, light, sharp), 39, 3) == 0.75f, "how sharp and how strong the glint is are values");
}

WaterSlots SomeSlots() {
    return { 60, 61, 59 };
}

constexpr WaterPictures SOME_PICTURES = { 62, 63 };
constexpr WaterBlocks SOME_BLOCKS = { 0x2000, 0x3000, 0x4000, 0x5000, 0x6000, UNREAD };

void CheckRecords() {
    const SceneFrame frame = SomeFrame();
    const WaterChoice best = ChooseWater(BEST, ALL, true, false);

    const Bytes pixel = Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillWaterPixelRecord(frame, best, SomeSlots(), SOME_PICTURES, SOME_BLOCKS, to); }, "the pixel record of the water");
    Expect(AddressAt(pixel, 8) == 0x3000 && AddressAt(pixel, 40) == 0x4000 && AddressAt(pixel, 48) == 0x5000 && AddressAt(pixel, 64) == 0x6000, "the blocks of the pixel record");

    for (const uint32_t block : { 0u, 2u, 3u, 4u, 7u, 9u, 15u }) {
        Expect(AddressAt(pixel, block * 8) == UNREAD, "a register the water does not read names the unread block");
    }

    Expect(ImageAt(pixel, 0) == 60 && ImageAt(pixel, 3) == 60 && ImageAt(pixel, 5) == 62 && ImageAt(pixel, 6) == frame.viewDepth && ImageAt(pixel, 7) == 63 && ImageAt(pixel, 16) == frame.frame.fogGrid, "the pictures of the pixel record");
    Expect(ImageAt(pixel, 1) == frame.black && ImageAt(pixel, 4) == frame.black && ImageAt(pixel, 8) == frame.black, "the pictures no level serves are the black one");
    Expect(SamplerAt(pixel, 0) == frame.frame.clampSampler && SamplerAt(pixel, 3) == frame.frame.clampSampler && SamplerAt(pixel, 5) == frame.frame.layerSampler && SamplerAt(pixel, 7) == frame.frame.layerSampler
        && SamplerAt(pixel, 6) == frame.nearestSampler && SamplerAt(pixel, 13) == frame.frame.clampSampler, "the samplers of the pixel record");

    WaterSettings cheap = BEST;
    cheap.waterDetail = 1;
    cheap.refraction = 0;
    Bytes low(RECORD_BYTES);
    FillWaterPixelRecord(frame, ChooseWater(cheap, { false, true }, true, false), SomeSlots(), SOME_PICTURES, SOME_BLOCKS, low);
    Expect(ImageAt(low, 0) == frame.black && ImageAt(low, 3) == frame.black && ImageAt(low, 6) == 61 && ImageAt(low, 5) == 62, "the lowest binds flat pictures for the scene and the depth");

    // A liquid without its pictures: a still surface and no foam, never a grey.
    WaterPictures without = SOME_PICTURES;
    without.hasWaves = false;
    without.hasFoam = false;
    Bytes still(RECORD_BYTES);
    FillWaterPixelRecord(frame, best, SomeSlots(), without, SOME_BLOCKS, still);
    Expect(ImageAt(still, 5) == 59 && ImageAt(still, 7) == frame.black && ImageAt(pixel, 5) == 62 && ImageAt(pixel, 7) == 63, "a liquid without waves or foam binds the flat waves and the black");

    const Bytes vertex = Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillWaterVertexRecord(SOME_BLOCKS, frame, to); }, "the vertex record of the water");
    Expect(AddressAt(vertex, 8) == 0x2000 && AddressAt(vertex, 0) == UNREAD && AddressAt(vertex, 32) == UNREAD && ImageAt(vertex, 0) == frame.black, "the vertex record names its block alone");
}

struct Wanted {
    ProgramName program;
    /// What it may read, as Reads::places has it; and what it must read.
    std::set<uint32_t> may;
    std::set<uint32_t> must;
    const char* what = "";
};

bool SameName(std::string_view a, const std::string& b) {
    return std::ranges::equal(a, b, [](char x, char y) { return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y)); });
}

/// What a record gives: the blocks that are not the unread one, the pictures that are not the black one, every sampler.
std::set<uint32_t> Named(const Bytes& record, uint32_t black) {
    std::set<uint32_t> named;

    for (uint32_t block = 0; block < RECORD_BLOCK_ADDRESSES; block++) {
        if (AddressAt(record, block * 8) != UNREAD) {
            named.insert(block);
        }
    }

    for (uint32_t image = 0; image < RECORD_IMAGES; image++) {
        if (ImageAt(record, image) != black) {
            named.insert(100 + image);
        }
    }

    for (uint32_t sampler = 0; sampler < RECORD_SAMPLERS; sampler++) {
        named.insert(200 + sampler);
    }

    return named;
}

} // namespace

uint32_t RunWaterChecks() {
    g_failures = 0;
    CheckKinds();
    CheckGroundSheet();
    CheckSharedCorners();
    CheckChoice();
    CheckVertexBlock();
    CheckPixelBlock();
    CheckRecords();
    return g_failures;
}

uint32_t RunWaterFolderChecks(const std::filesystem::path& folder, const Validator& validator) {
    namespace fs = std::filesystem;

    g_failures = 0;

    const SceneFrame frame = SomeFrame();
    std::vector<Wanted> wanted;

    for (const bool under : { false, true }) {
        for (const bool listFogs : { true, false }) {
            const WaterChoice choice = ChooseWater(BEST, ALL, listFogs, under);
            Bytes pixel(RECORD_BYTES);
            FillWaterPixelRecord(frame, choice, SomeSlots(), SOME_PICTURES, SOME_BLOCKS, pixel);
            // Seen from above: the scene twice, the waves, the depth, the foam, the grid. From under: no mirror, no foam.
            std::set<uint32_t> must = under ? std::set<uint32_t>{ 1, 5, 6, 8, 100, 105, 106, 116 } : std::set<uint32_t>{ 1, 5, 6, 8, 100, 103, 105, 106, 107, 116 };
            wanted.push_back({ choice.programs.pixel, Named(pixel, frame.black), must, under ? "a pixel program of the water from under" : "a pixel program of the water from above" });

            if (!under && listFogs) {
                Bytes vertex(RECORD_BYTES);
                FillWaterVertexRecord(SOME_BLOCKS, frame, vertex);
                std::set<uint32_t> may = Named(vertex, frame.black);
                may.insert({ 300, 301, 302, 303 });
                wanted.push_back({ choice.programs.vertex, may, { 1, 300, 301, 302, 303 }, "the vertex program of the water" });
            }
        }
    }

    std::set<std::pair<std::string_view, uint32_t>> found;
    std::set<uint32_t> capabilities;
    uint32_t checked = 0;
    std::error_code error;

    for (const fs::directory_entry& entry : fs::recursive_directory_iterator(folder, error)) {
        const std::string name = entry.path().stem().string();

        if (!entry.is_regular_file() || entry.path().extension() != ".bls" || std::ranges::none_of(wanted, [&](const Wanted& one) { return SameName(one.program.container, name); })) {
            continue;
        }

        const Bytes bytes = ReadFile(entry.path());
        Container container;

        if (!container.Open(bytes, nullptr)) {
            continue;
        }

        for (const Wanted& one : wanted) {
            const std::pair<std::string_view, uint32_t> key = { one.program.container, static_cast<uint32_t>(one.program.stage) * 100000 + one.program.entry };

            if (!SameName(one.program.container, name) || one.program.stage != container.ProgramStage() || found.count(key)) {
                continue;
            }

            found.insert(key);

            std::vector<std::byte> program;
            Translation translation;
            std::string message;
            const bool read = container.Present(one.program.entry) && container.Program(one.program.entry, program, nullptr);
            Expect(read, one.what);

            if (!read) {
                printf("       the folder has no entry %u of %s\n", one.program.entry, name.c_str());
                continue;
            }

            const bool translated = Translate(program, {}, translation, &message) && translation.stage == one.program.stage && translation.readsRecords;
            Expect(translated, "a program of the water translates, for its stage, and reads its record");

            if (!translated) {
                printf("       %s %u: %s\n", name.c_str(), one.program.entry, message.c_str());
                continue;
            }

            Expect(!validator.Available() || validator.Validate(translation.spirv, message), "a program of the water is valid once translated");
            const Reads reads = ReadsOf(translation.spirv, one.program.stage);
            const bool within = std::includes(one.may.begin(), one.may.end(), reads.places.begin(), reads.places.end())
                && std::includes(reads.places.begin(), reads.places.end(), one.must.begin(), one.must.end());
            Expect(within, one.what);

            if (!within) {
                printf("       %s %u reads:", name.c_str(), one.program.entry);

                for (const uint32_t place : reads.places) {
                    printf(" %u", place);
                }

                printf("\n");
            }

            Expect(!reads.bindings.count(22) && !reads.bindings.count(23), "no program of the water reads the lists of the lamps");
            capabilities.insert(reads.capabilities.begin(), reads.capabilities.end());
            checked++;
        }
    }

    for (const Wanted& one : wanted) {
        if (!found.count({ one.program.container, static_cast<uint32_t>(one.program.stage) * 100000 + one.program.entry })) {
            g_failures++;
            printf("wrong: water: the folder has no %s file %.*s\n", StageName(one.program.stage), static_cast<int>(one.program.container.size()), one.program.container.data());
        }
    }

    Expect(checked == wanted.size() && wanted.size() == 5, "every program of the water is checked");
    printf("water programs of the folder: %u checked; capabilities:", checked);

    for (const uint32_t capability : capabilities) {
        printf(" %u", capability);
    }

    printf("\n");
    return g_failures;
}

} // namespace ModernProgramsTest
