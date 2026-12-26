// The checks of the ground seen from far: the choice of programs, the places of what the blocks hold, written here a second
// time as rows, the axes of the light, the records, and with a player's files what the programs read.

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>
#include "engine/graphics/device/modern-programs/Container.h"
#include "engine/graphics/device/modern-programs/FarGround.h"
#include "engine/graphics/device/modern-programs/Passes.h"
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
        printf("wrong: far ground: %s\n", what);
    }
}

constexpr std::byte UNTOUCHED{ 0xA5 };
constexpr uint64_t UNREAD = 0x1000;
constexpr double SIDE = 1600.0 / 3.0;
constexpr FarGroundKind COLOURS = { true, false };
constexpr FarGroundKind PREPASS = { true, true };
constexpr FarGroundPixelBlocks PIXEL_BLOCKS = { 0x2000, 0x3000, 0x4000, 0x5000, 0x6000, 0x7000, UNREAD };
constexpr FarGroundVertexBlocks VERTEX_BLOCKS = { 0x8000, 0x9000, UNREAD };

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

/// The common frame, with an origin that is off the ground too.
Frame FarFrame() {
    Frame frame = SomeFrame().frame;
    frame.origin.z = 24.0f;
    return frame;
}

FarGroundTile SomeTile() {
    FarGroundTile tile;
    tile.corner = { 633.0f, 1266.0f, 56.0f };
    tile.colours = 70;
    tile.normals = 71;
    return tile;
}

Bytes PlaceOf(const Frame& frame, const FarGroundTile& tile) {
    return Filled(FAR_GROUND_PLACE_BYTES, [&](std::span<std::byte> to) { return FillFarGroundPlace(frame, tile, to); }, "the block of a tile");
}

/// What the program makes of a vertex: a row of the block times (place, 1).
double Times(const Bytes& block, size_t row, double x, double y, double z) {
    return FloatAt(block, row, 0) * x + FloatAt(block, row, 1) * y + FloatAt(block, row, 2) * z + FloatAt(block, row, 3);
}

void CheckChoice() {
    const ProgramPair masked = ChooseFarGroundPrograms(COLOURS);
    Expect(masked.vertex == ProgramName{ "terrainlow", 4, Stage::Vertex } && masked.pixel == ProgramName{ "terrainlow", 14, Stage::Pixel }, "the colours with the mask");
    const ProgramPair plain = ChooseFarGroundPrograms({ false, false });
    Expect(plain.vertex == masked.vertex && plain.pixel == ProgramName{ "terrainlow", 12, Stage::Pixel }, "the colours without the mask");

    for (const bool mask : { false, true }) {
        const ProgramPair before = ChooseFarGroundPrograms({ mask, true });
        ProgramPair motion;
        Expect(before.vertex == ProgramName{ "prepassterrainlow", 0, Stage::Vertex } && before.pixel == ProgramName{ "prepassterrainlow", 0, Stage::Pixel }, "the prepass");
        Expect(NameMotionPrograms(before, motion) && motion.vertex.entry == 1 && motion.pixel.entry == 1 && motion.pixel.container == "prepassterrainlow", "the motion is named");
    }
}

void CheckPlace() {
    const Frame frame = FarFrame();
    const FarGroundTile tile = SomeTile();
    const Bytes block = PlaceOf(frame, tile);
    const Matrix& view = frame.groundToView;
    bool places = true;
    bool pictures = true;

    for (const double south : { 0.0, 0.5, 1.0 }) {
        for (const double east : { 0.0, 0.25, 1.0 }) {
            const double x = -south * SIDE;
            const double y = -east * SIDE;
            const double z = 47.0;
            // The same place as ground space has it, as the vertices of the near ground come.
            const double ground[3] = { tile.corner.x - frame.origin.x + x, tile.corner.y - frame.origin.y + y, tile.corner.z - frame.origin.z + z };

            for (size_t row = 0; row < 3; row++) {
                const double wanted = view.m[row] * ground[0] + view.m[4 + row] * ground[1] + view.m[8 + row] * ground[2] + view.m[12 + row];
                places &= std::abs(Times(block, row, x, y, z) - wanted) < 1.0e-3;
            }

            // u from y and v from x, by a scale in the first two numbers and a move in the last two.
            for (const size_t row : { 4, 5 }) {
                pictures &= std::abs((y - FloatAt(block, 6, 1)) * FloatAt(block, row, 1) + FloatAt(block, row, 3) - east) < 1.0e-6;
                pictures &= std::abs((x - FloatAt(block, 6, 0)) * FloatAt(block, row, 0) + FloatAt(block, row, 2) - south) < 1.0e-6;
            }
        }
    }

    Expect(places, "a vertex of a tile falls where the near ground has the same place");
    Expect(pictures, "the pictures start at the north west corner and end at the south east one, in both passes");
    Expect(RowIs(block, 3, 0.0f, 0.0f, 0.0f, 1.0f), "the last row of the matrix leaves w at 1");
    Expect(RowsAreZero(block, 6, 6), "nothing more is taken from a vertex");

    // The origin moves, and the view with it: the vertices and the block stay.
    Frame moved = frame;
    moved.origin = { 164.0f, 72.0f, 40.0f };

    for (size_t i = 0; i < 3; i++) {
        moved.groundToView.m[12 + i] += 64.0f * view.m[i] - 128.0f * view.m[4 + i] + 16.0f * view.m[8 + i];
    }

    Expect(RowsThatDiffer(block, PlaceOf(moved, tile)).empty(), "an origin that moves with the view changes nothing");

    const Matrix ground = FarGroundToGround(frame, tile);
    Expect(ground.m[0] == 1.0f && ground.m[5] == 1.0f && ground.m[10] == 1.0f && ground.m[12] == 533.0f && ground.m[13] == 1066.0f && ground.m[14] == 32.0f && ground.m[15] == 1.0f, "the way to ground space is a move");
}

/// A slanted view a few yards from a tile that is far from the origin: the products of the sum are thousands of yards and nearly
/// cancel, so a sum in float loses the place of the tile beside the near ground.
void CheckFarFromOrigin() {
    Frame frame = FarFrame();
    // Turned by 3-4-5 about the up, then by 5-12-13 about the right.
    const double turn[3][3] = { { -0.8, -0.6 * 5.0 / 13.0, 0.6 * 12.0 / 13.0 }, { 0.6, -0.8 * 5.0 / 13.0, 0.8 * 12.0 / 13.0 }, { 0.0, 12.0 / 13.0, 5.0 / 13.0 } };
    const double eye[3] = { 16003.0, -11994.0, 411.0 };
    FarGroundTile tile = SomeTile();
    tile.corner = { 16100.0f, -11800.0f, 424.0f };

    for (size_t i = 0; i < 3; i++) {
        double move = 0.0;

        for (size_t axis = 0; axis < 3; axis++) {
            frame.groundToView.m[axis * 4 + i] = static_cast<float>(turn[axis][i]);
            move -= eye[axis] * turn[axis][i];
        }

        frame.groundToView.m[12 + i] = static_cast<float>(move);
    }

    const Bytes block = PlaceOf(frame, tile);
    const Matrix& view = frame.groundToView;
    const double corner[3] = { tile.corner.x - frame.origin.x, tile.corner.y - frame.origin.y, tile.corner.z - frame.origin.z };
    double worst = 0.0;

    for (size_t row = 0; row < 3; row++) {
        const double wanted = view.m[row] * corner[0] + view.m[4 + row] * corner[1] + view.m[8 + row] * corner[2] + view.m[12 + row];
        worst = std::max(worst, std::abs(FloatAt(block, row, 3) - wanted));
    }

    Expect(worst < 5.0e-5, "far from the origin the corner of a tile keeps its place");
}

void CheckPixelBlocks() {
    const Frame frame = FarFrame();
    const Bytes screen = Filled(FAR_GROUND_SCREEN_BYTES, [&](std::span<std::byte> to) { return FillFarGroundScreen(frame, to); }, "the block of the screen");
    // z and w are added to the place of a pixel.
    Expect(RowIs(screen, 0, 1.0f / 800.0f, 1.0f / 400.0f, 0.0f, 0.0f) && RowIs(screen, 1, 1.0f / 800.0f, 1.0f / 400.0f, 0.0f, 0.0f), "the size of the screen, for the lights and for the mask, and nothing added");

    // The view looks along x: right is -y, up is z.
    const Bytes turn = Filled(FAR_GROUND_TURN_BYTES, [&](std::span<std::byte> to) { return FillFarGroundTurn(frame, to); }, "the block of the turn");
    Expect(RowIs(turn, 0, 0.0f, -1.0f, 0.0f, 0.0f) && RowIs(turn, 1, 0.0f, 0.0f, 1.0f, 0.0f) && RowIs(turn, 2, 1.0f, 0.0f, 0.0f, 0.0f), "the turn of the normals to view space");

    const Bytes light = Filled(FAR_GROUND_LIGHT_BYTES, [&](std::span<std::byte> to) { return FillFarGroundLight(frame, to); }, "the block of the light");
    Bytes near(GROUND_LIGHT_BYTES);
    FillGroundLight(frame, near);
    Expect(RowIsNear(light, 3, 0.0f, 0.6f, -0.8f, FloatAt(near, 3, 3)) && RowIsNear(light, 10, 0.0f, 0.0f, 1.0f, FloatAt(near, 10, 3)), "the sun and the up are in the world's axes");
    Expect(RowIsNear(near, 3, -0.6f, -0.8f, 0.0f, FloatAt(near, 3, 3)) && RowIsNear(near, 10, 0.0f, 1.0f, 0.0f, FloatAt(near, 10, 3)), "those of the near ground are in view space");
    Expect(RowsThatDiffer(light, near) == std::set<size_t>{ 3, 10 }, "all else of the light is that of the near ground");

    Frame turned = frame;
    turned.groundToView = Matrix();
    Bytes again(FAR_GROUND_LIGHT_BYTES);
    FillFarGroundLight(turned, again);
    Expect(again == light, "the light of the far ground does not turn with the view");
}

void CheckRecords() {
    const Frame frame = FarFrame();
    const FarGroundTile tile = SomeTile();
    const Bytes colours = Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillFarGroundPixelRecord(frame, tile, COLOURS, PIXEL_BLOCKS, to); }, "the pixel record of the colours");
    Expect(AddressAt(colours, 8) == 0x2000 && AddressAt(colours, 24) == 0x4000 && AddressAt(colours, 40) == 0x5000 && AddressAt(colours, 56) == 0x6000 && AddressAt(colours, 64) == 0x7000 && AddressAt(colours, 0) == UNREAD && AddressAt(colours, 16) == UNREAD,
        "the blocks of the colours");
    Expect(ImageAt(colours, 0) == 70 && ImageAt(colours, 1) == 71 && ImageAt(colours, 11) == frame.light0 && ImageAt(colours, 12) == frame.shadowMask && ImageAt(colours, 13) == frame.light1, "the pictures of the colours");

    const Bytes prepass = Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillFarGroundPixelRecord(frame, tile, PREPASS, PIXEL_BLOCKS, to); }, "the pixel record of the prepass");
    Expect(AddressAt(prepass, 8) == 0x3000 && AddressAt(prepass, 24) == UNREAD && AddressAt(prepass, 64) == UNREAD && ImageAt(prepass, 1) == 71, "the prepass has the turn in the place of the screen");

    bool clamps = true;

    for (uint32_t sampler = 0; sampler < RECORD_SAMPLERS; sampler++) {
        clamps &= SamplerAt(colours, sampler) == frame.clampSampler && SamplerAt(prepass, sampler) == frame.clampSampler;
    }

    Expect(clamps, "no picture of a tile repeats");

    const Bytes vertex = Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillFarGroundVertexRecord(frame, VERTEX_BLOCKS, to); }, "the vertex record");
    Expect(AddressAt(vertex, 16) == 0x8000 && AddressAt(vertex, 8) == 0x8000 + 6 * ROW && AddressAt(vertex, 32) == 0x9000 && AddressAt(vertex, 0) == UNREAD, "the vertex record names the tile, its corner and the projection");
}

struct Wanted {
    ProgramName program;
    /// All it reads, no more and no less: the blocks from 0, the pictures from 100, the samplers from 200, the locations of the
    /// vertices from 300.
    std::set<uint32_t> reads;
    const char* what = "";
};

bool SameName(std::string_view a, const std::string& b) {
    return std::ranges::equal(a, b, [](char x, char y) { return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y)); });
}

} // namespace

uint32_t RunFarGroundChecks() {
    g_failures = 0;
    CheckChoice();
    CheckPlace();
    CheckFarFromOrigin();
    CheckPixelBlocks();
    CheckRecords();
    return g_failures;
}

uint32_t RunFarGroundFolderChecks(const std::filesystem::path& folder, const Validator& validator) {
    namespace fs = std::filesystem;

    g_failures = 0;

    const std::set<uint32_t> vertex = { 1, 2, 4, 300 };
    const std::vector<Wanted> wanted = {
        { ChooseFarGroundPrograms(COLOURS).vertex, vertex, "the vertex program of the colours" },
        { ChooseFarGroundPrograms(PREPASS).vertex, vertex, "the vertex program of the prepass" },
        { ChooseFarGroundPrograms(COLOURS).pixel, { 1, 3, 5, 7, 8, 100, 101, 111, 112, 113, 200, 201, 211, 212 }, "the pixel program of the colours with the mask" },
        { ChooseFarGroundPrograms({ false, false }).pixel, { 1, 3, 5, 7, 8, 100, 101, 111, 113, 200, 201, 211 }, "the pixel program of the colours without the mask" },
        { ChooseFarGroundPrograms(PREPASS).pixel, { 1, 101, 201 }, "the pixel program of the prepass" },
    };

    std::vector<bool> found(wanted.size());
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

        for (size_t i = 0; i < wanted.size(); i++) {
            const Wanted& one = wanted[i];

            if (found[i] || !SameName(one.program.container, name) || one.program.stage != container.ProgramStage()) {
                continue;
            }

            found[i] = true;

            std::vector<std::byte> program;
            Translation translation;
            std::string message;
            const bool translated = container.Present(one.program.entry) && container.Program(one.program.entry, program, &message) && Translate(program, {}, translation, &message)
                && translation.stage == one.program.stage && translation.readsRecords;
            Expect(translated, "a chosen program is there, translates for its stage and reads its record");

            if (!translated) {
                printf("       %s %u: %s\n", name.c_str(), one.program.entry, message.c_str());
                continue;
            }

            Expect(!validator.Available() || validator.Validate(translation.spirv, message), "a chosen program is valid once translated");
            const Reads reads = ReadsOf(translation.spirv, one.program.stage);
            Expect(reads.places == one.reads, one.what);

            if (reads.places != one.reads) {
                printf("       %s %u reads:", name.c_str(), one.program.entry);

                for (const uint32_t place : reads.places) {
                    printf(" %u", place);
                }

                printf("\n");
            }

            checked++;
        }
    }

    Expect(checked == wanted.size(), "every program of the far ground is in the folder");
    printf("far ground programs of the folder: %u checked\n", checked);
    return g_failures;
}

} // namespace ModernProgramsTest
