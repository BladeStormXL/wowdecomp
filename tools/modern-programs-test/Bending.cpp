// The checks of the particles that bend what is behind them, which need no graphics device: which emitters, the programs by
// setting, the size of the heights, the steps, what the blocks make of a drop when the sums of the program are done here a second
// time, the records, and with a player's files what the programs read.

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <limits>
#include <set>
#include <string>
#include <vector>
#include "engine/graphics/device/modern-programs/Bending.h"
#include "engine/graphics/device/modern-programs/Container.h"
#include "engine/graphics/device/modern-programs/Translate.h"
#include "tools/modern-programs-test/Blocks.h"
#include "tools/modern-programs-test/Test.h"

namespace ModernProgramsTest {

using namespace ModernPrograms;

namespace {

uint32_t g_failures = 0;

void Expect(bool right, const char* what) {
    if (!right) {
        g_failures++;
        printf("wrong: bending: %s\n", what);
    }
}

constexpr std::byte UNTOUCHED{ 0xA5 };
constexpr uint64_t UNREAD = 0x1000;
constexpr float NO_NUMBER = std::numeric_limits<float>::quiet_NaN();
constexpr BendBlocks SOME_BLOCKS = { 0x2000, 0x3000, 0x4000, 0x5000, 0x6000, 0x7000, 0x8000, UNREAD };
constexpr uint32_t SCENE_COPY = 41;
constexpr uint32_t HEIGHTS = 42;
constexpr BendTexture SOME_TEXTURE = { 43, true, false };

/// Fills memory of the right size, then memory one byte short, which must stay as it was.
template <typename Fill>
Bytes Filled(size_t size, const Fill& fill, const char* what) {
    Bytes bytes(size + 16, UNTOUCHED);
    Expect(fill(std::span(bytes).first(size)) && std::all_of(bytes.begin() + static_cast<ptrdiff_t>(size), bytes.end(), [](std::byte byte) { return byte == UNTOUCHED; }), what);
    Bytes small(size, UNTOUCHED);
    Expect(!fill(std::span(small).first(size - 1)) && std::ranges::all_of(small, [](std::byte byte) { return byte == UNTOUCHED; }), "memory that is too small stays as it is");
    bytes.resize(size);
    return bytes;
}

void CheckEmitters() {
    // The flags of drops, of a splash and of waves of heat, then of flames, of sparks and of a stock emitter.
    Expect(EmitterBends(0x62920204) && EmitterBends(0x629A1200) && EmitterBends(0x00920229) && EmitterBends(0x64BB0221), "an emitter with the flag bends");
    Expect(!EmitterBends(0x74830224) && !EmitterBends(0x60820204) && !EmitterBends(0), "an emitter without the flag does not");
    Expect(!EmitterBends(0x72920204), "an emitter of three textures never bends");
}

void CheckChoice() {
    const BendChoice best = ChooseBending({}, {});
    Expect(best.drawn && best.readsDepth && !best.halfHeights && best.heights.pixel.entry == 18 && best.heights.vertex.entry == 0 && best.apply.pixel.entry == 0, "the default bends, with soft edges and whole heights");
    Expect(best.heights.pixel.stage == Stage::Pixel && best.heights.vertex.stage == Stage::Vertex && best.apply.pixel.stage == Stage::Pixel && best.apply.vertex.stage == Stage::Vertex, "the stages");
    Expect(ChooseBending({ 1 }, {}).halfHeights && ChooseBending({ 9 }, {}) == best, "the lower setting halves the heights, and there is none above the best");
    const BendChoice hard = ChooseBending({ 1 }, { false, true, false });
    Expect(hard.drawn && !hard.readsDepth && !hard.halfHeights && hard.heights.pixel.entry == 16, "without the picture of the depth the edges are hard and the heights whole");

    for (const BendChoice& none : { ChooseBending({ 0 }, {}), ChooseBending({}, { true, false, false }), ChooseBending({}, { true, true, true }) }) {
        Expect(none == BendChoice() && DescribeHeights(none, 800, 400) == BendPicture() && PlanBending(none, 5).count == 0, "off, without a copy of the scene and under a liquid nothing is made or drawn");
    }

    Expect(DescribeHeights(best, 1920, 1080) == BendPicture{ 1920, 1080, 1920 * 1080 * 2 } && DescribeHeights(ChooseBending({ 1 }, {}), 801, 401) == BendPicture{ 401, 201, 401 * 201 * 2 }, "the size of the heights");
    Expect(DescribeHeights(best, 0, 1080) == BendPicture() && DescribeHeights(ChooseBending({ 1 }, {}), 0xFFFFFFFF, 1).width == 0x80000000u, "a picture without a width, and the widest");

    const BendPlan plan = PlanBending(best, 1);
    Expect(plan.count == 4 && plan.steps == std::array{ BendStep::ClearHeights, BendStep::DrawHeights, BendStep::CopyScene, BendStep::Apply } && PlanBending(best, 0).count == 0, "the steps, none without a particle");
}

/// The sums of the program that draws over the screen, for one pixel of the heights. How far away the scene is read, in shares of
/// the picture.
Vector2 Moved(const std::vector<float>& heights, uint32_t width, uint32_t x, uint32_t y, const Bytes& block) {
    const auto folded = [&](uint32_t column, uint32_t row) {
        const float height = heights[row * width + column];
        return height * 2.0f > 1.0f ? 0.5f / height : height * 2.0f;
    };
    const float right = folded(x + 1, y);
    const float left = folded(x - 1, y);
    const float under = folded(x, y + 1);
    const float over = folded(x, y - 1);

    if (right == 0.0f || left == 0.0f || under == 0.0f || over == 0.0f) {
        return {};
    }

    const float across = left - right;
    const float up = under - over;
    const float along = 1.0f / std::sqrt(across * across + up * up + 1.0f);
    const float ratio = FloatAt(block, 1, 0);
    const float turn = std::sqrt(1.0f - ratio * ratio * (1.0f - along * along)) - ratio * along;
    const float ahead = turn * along + ratio;
    return { -across * along * turn * FloatAt(block, 0, 2) / ahead, -up * along * turn * FloatAt(block, 0, 3) / ahead };
}

/// A round drop in the middle of a picture, a third of its height wide, its thickest place `most`.
std::vector<float> Drop(uint32_t width, uint32_t height, float most) {
    std::vector<float> heights(static_cast<size_t>(width) * height);

    for (uint32_t y = 0; y < height; y++) {
        for (uint32_t x = 0; x < width; x++) {
            const float far = std::hypot(static_cast<float>(x) + 0.5f - static_cast<float>(width) / 2.0f, static_cast<float>(y) + 0.5f - static_cast<float>(height) / 2.0f) * 6.0f / static_cast<float>(height);
            heights[y * width + x] = far < 1.0f ? most * (1.0f - far * far) : 0.0f;
        }
    }

    return heights;
}

void CheckBend() {
    const auto pixelBlock = [](uint32_t width, uint32_t height, const BendValues& values) {
        return Filled(BEND_APPLY_PIXEL_BYTES, [&](std::span<std::byte> to) { return FillBendApplyPixel({ width, height, 0 }, values, to); }, "the pixel block of the draw over the screen");
    };
    const Bytes block = pixelBlock(320, 180, {});
    const std::vector<float> drop = Drop(320, 180, 0.45f);
    // A place halfway to the edge on each side of the middle.
    const Vector2 left = Moved(drop, 320, 145, 90, block);
    const Vector2 right = Moved(drop, 320, 174, 90, block);
    const Vector2 over = Moved(drop, 320, 160, 75, block);
    const Vector2 under = Moved(drop, 320, 160, 104, block);
    Expect(left.x > 0.0f && right.x < 0.0f && over.y > 0.0f && under.y < 0.0f, "a drop shows what is nearer its middle, on its four sides");
    Expect(Near(left.x, -right.x) && Near(over.y, -under.y) && std::abs(left.x * 320.0f - over.y * 180.0f) < 0.02f * left.x * 320.0f, "as many pixels across as down");
    // The same heights as a part of a picture of 1080 lines: a drop 60 lines wide.
    const float lines = Moved(drop, 320, 160, 75, pixelBlock(1920, 1080, {})).y * 1080.0f;
    Expect(lines > 1.0f && lines < 15.0f, "the bend is seen and stays in the drop");
    Expect(Moved(drop, 320, 20, 20, block).x == 0.0f && Moved(drop, 320, 20, 20, block).y == 0.0f, "no bend beside the drop");

    // The same drop in a picture of twice the lines, and in heights of half the lines.
    const Vector2 finer = Moved(Drop(640, 360, 0.45f), 640, 290, 180, pixelBlock(640, 360, {}));
    Expect(std::abs(finer.x - left.x) < 0.06f * left.x, "the bend has the same share of the picture at another size");

    // Past one half the slope turns: a thick drop spreads in its middle.
    Expect(Moved(Drop(320, 180, 3.0f), 320, 145, 90, block).x < 0.0f, "a thick drop bends the other way in its middle");

    const Bytes chosen = pixelBlock(100, 50, { 0.5f, 1.08f, 0.0f });
    Expect(RowIsNear(chosen, 0, 0.01f, 0.02f, 0.025f, -0.05f) && RowIs(chosen, 1, 0.5f, 0, 0, 0), "the rows of the pixel block");

    for (const BendValues& bad : { BendValues{ 0.0f, -1.0f, 0.0f }, BendValues{ 1.0f, NO_NUMBER, 0.0f }, BendValues{ NO_NUMBER, std::numeric_limits<float>::infinity(), 0.0f } }) {
        Expect(RowsThatDiffer(pixelBlock(320, 180, bad), block).empty(), "a value out of its bounds is the default");
    }

    Expect(FloatAt(pixelBlock(0, 0, {}), 0, 0) == 1.0f && std::isfinite(FloatAt(pixelBlock(0, 0, {}), 0, 2)), "a picture without a size divides by nothing");
}

void CheckBlocks() {
    const Bytes places = Filled(BEND_PLACES_BYTES, [](std::span<std::byte> to) { return FillBendPlaces(to); }, "the vertex block of the heights");
    Expect(RowsAreZero(places, 0, 11), "nothing before the places");

    for (const size_t first : { 12u, 15u }) {
        Expect(RowIs(places, first, 1, 0, 0, 0) && RowIs(places, first + 1, 0, 1, 0, 0) && RowIs(places, first + 2, 0, 0, 1, 0), "the corners stay where they are");
    }

    const auto surface = [](float form) { return Filled(BEND_SURFACE_BYTES, [&](std::span<std::byte> to) { return FillBendSurface({ 0.75f, 0.2f, form }, to); }, "the pixel block of the heights"); };
    Expect(RowsAreZero(surface(0.0f), 0, 7) && RowIs(surface(0.5f), 7, 0, 0, 0, 0.5f) && RowIs(surface(2.0f), 7, 0, 0, 0, 0) && RowIs(surface(NO_NUMBER), 7, 0, 0, 0, 0), "the form of the soft edge");

    const Bytes screen = Filled(BEND_SCREEN_BYTES, [](std::span<std::byte> to) { return FillBendScreen({ 400, 200, 0 }, to); }, "the screen block of the heights");
    Expect(RowIsNear(screen, 1, 1.0f / 400.0f, 1.0f / 200.0f, 0, 0), "a pixel of the heights finds its place by their size");

    const auto vertex = [](uint32_t width, float shift) { return Filled(BEND_APPLY_VERTEX_BYTES, [&](std::span<std::byte> to) { return FillBendApplyVertex(width, 4, shift, to); }, "the vertex block of the draw over the screen"); };
    Expect(RowsAreZero(vertex(8, 0.0f), 0, 1) && RowIs(vertex(8, 0.5f), 0, 0, 0, 0.0625f, 0.125f) && RowsAreZero(vertex(8, 0.5f), 1, 1), "a viewport half a pixel off: the middle of the pixel is read");
    Expect(RowsAreZero(vertex(8, NO_NUMBER), 0, 1) && RowIs(vertex(0, 0.5f), 0, 0, 0, 0.5f, 0.125f), "a shift that is no number moves nothing, and a picture without a width divides by nothing");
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

struct Records {
    Bytes heightsVertex;
    Bytes heightsPixel;
    Bytes applyVertex;
    Bytes applyPixel;
};

Records RecordsOf(const SceneFrame& frame, const BendChoice& choice) {
    return { Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillBendHeightsVertexRecord(frame, SOME_BLOCKS, to); }, "the vertex record of the heights"),
        Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillBendHeightsPixelRecord(frame, choice, SOME_TEXTURE, SOME_BLOCKS, to); }, "the pixel record of the heights"),
        Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillBendApplyVertexRecord(frame, SOME_BLOCKS, to); }, "the vertex record of the draw over the screen"),
        Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillBendApplyPixelRecord(frame, SCENE_COPY, HEIGHTS, SOME_BLOCKS, to); }, "the pixel record of the draw over the screen") };
}

void CheckRecords() {
    const SceneFrame frame = SomeFrame();
    const Records soft = RecordsOf(frame, ChooseBending({}, {}));
    Expect(AddressAt(soft.heightsVertex, 0) == 0x2000 && AddressAt(soft.heightsVertex, 24) == 0x7000 && AddressAt(soft.heightsVertex, 32) == 0x8000 && AddressAt(soft.heightsVertex, 8) == UNREAD, "the blocks of the vertex record of the heights");
    Expect(AddressAt(soft.heightsPixel, 0) == 0x3000 && AddressAt(soft.heightsPixel, 48) == 0x4000 && ImageAt(soft.heightsPixel, 0) == 43 && ImageAt(soft.heightsPixel, 10) == frame.viewDepth, "what the pixel record of the heights names");
    Expect(SamplerAt(soft.heightsPixel, 0) == frame.clampUSampler && SamplerAt(soft.heightsPixel, 10) == frame.nearestSampler, "its samplers");
    Expect(AddressAt(soft.applyVertex, 8) == 0x5000 && AddressAt(soft.applyPixel, 8) == 0x6000, "the blocks of the draw over the screen");
    Expect(ImageAt(soft.applyPixel, 0) == SCENE_COPY && ImageAt(soft.applyPixel, 1) == HEIGHTS && SamplerAt(soft.applyPixel, 0) == frame.frame.clampSampler && SamplerAt(soft.applyPixel, 1) == frame.frame.clampSampler, "its pictures");
    const Records hard = RecordsOf(frame, ChooseBending({}, { false, true, false }));
    Expect(ImageAt(hard.heightsPixel, 10) == frame.black && AddressAt(hard.heightsPixel, 0) == UNREAD && AddressAt(hard.heightsPixel, 48) == UNREAD && ImageAt(hard.heightsPixel, 0) == 43, "without the depth the record names the texture alone");
}

struct Wanted {
    ProgramName program;
    /// What it may read, as Reads::places has it; and what it must read.
    std::set<uint32_t> may;
    std::set<uint32_t> must;
};

bool SameName(std::string_view a, const std::string& b) {
    return std::ranges::equal(a, b, [](char x, char y) { return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y)); });
}

} // namespace

uint32_t RunBendingChecks() {
    g_failures = 0;
    CheckEmitters();
    CheckChoice();
    CheckBend();
    CheckBlocks();
    CheckRecords();
    return g_failures;
}

uint32_t RunBendingFolderChecks(const std::filesystem::path& folder, const Validator& validator) {
    namespace fs = std::filesystem;

    g_failures = 0;

    const SceneFrame frame = SomeFrame();
    const BendChoice best = ChooseBending({}, {});
    const BendChoice hard = ChooseBending({}, { false, true, false });
    const Records soft = RecordsOf(frame, best);
    std::set<uint32_t> corners = Named(soft.heightsVertex, frame.black);
    corners.insert({ 300, 301, 302, 303, 304, 305 });
    const std::vector<Wanted> wanted = {
        { best.heights.vertex, corners, { 0, 3, 4, 300, 301, 302, 303, 304, 305 } },
        { best.heights.pixel, Named(soft.heightsPixel, frame.black), { 0, 6, 100, 110, 200, 210 } },
        { hard.heights.pixel, Named(RecordsOf(frame, hard).heightsPixel, frame.black), { 100, 200 } },
        { best.apply.vertex, Named(soft.applyVertex, frame.black), { 1 } },
        { best.apply.pixel, Named(soft.applyPixel, frame.black), { 1, 100, 101, 200, 201 } },
    };
    std::vector<bool> done(wanted.size());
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

        for (size_t i = 0; i < wanted.size(); i++) {
            const Wanted& one = wanted[i];

            if (done[i] || !SameName(one.program.container, name) || one.program.stage != container.ProgramStage()) {
                continue;
            }

            done[i] = true;
            Bytes program;
            Translation translation;
            std::string message;

            if (!container.Program(one.program.entry, program, &message) || !Translate(program, {}, translation, &message)) {
                Expect(false, "a program is in its file and translates");
                printf("       %s %u: %s\n", name.c_str(), one.program.entry, message.c_str());
                continue;
            }

            Expect(translation.stage == one.program.stage && translation.readsRecords, "a program is of its stage and reads its record");
            Expect(!validator.Available() || validator.Validate(translation.spirv, message), "a program is valid once translated");
            const Reads reads = ReadsOf(translation.spirv, one.program.stage);
            const bool within = std::includes(one.may.begin(), one.may.end(), reads.places.begin(), reads.places.end()) && std::includes(reads.places.begin(), reads.places.end(), one.must.begin(), one.must.end());
            Expect(within, "a program reads what its record gives, all of what it must and nothing else");

            if (!within) {
                printf("       %s %u reads:", name.c_str(), one.program.entry);

                for (const uint32_t place : reads.places) {
                    printf(" %u", place);
                }

                printf("\n");
            }
        }
    }

    const auto checked = std::ranges::count(done, true);
    Expect(checked == static_cast<ptrdiff_t>(wanted.size()), "every program is in the folder");
    printf("programs of the folder that bend: %d checked\n", static_cast<int>(checked));
    return g_failures;
}

} // namespace ModernProgramsTest
