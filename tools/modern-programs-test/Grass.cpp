// The checks of the standing grass that need no graphics device: where the plants of a made chunk stand and how they are
// turned, the runs and what a lower density draws of them, the programs by setting, the places of what the blocks hold,
// written here a second time, the records, the picture of the lamps and when it is made again; and with a player's files
// what the programs read.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <numbers>
#include <set>
#include <thread>
#include <vector>
#include "engine/graphics/device/modern-programs/Container.h"
#include "engine/graphics/device/modern-programs/Grass.h"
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
        printf("wrong: grass: %s\n", what);
    }
}

constexpr std::byte UNTOUCHED{ 0xA5 };
constexpr uint64_t UNREAD = 0x1000;
constexpr float PI = std::numbers::pi_v<float>;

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

// ---------------------------------------------------------------------------------------------------------------
// A made chunk
// ---------------------------------------------------------------------------------------------------------------

GrassDoodad Doodad(uint32_t model, uint32_t flags = 0) {
    GrassDoodad doodad;
    doodad.known = true;
    doodad.model = model;
    doodad.flags = flags;
    doodad.sizeLow = 0.67f;
    doodad.sizeHigh = 1.33f;
    return doodad;
}

/// A lawn: four doodads by percentages, nine plants a draw.
GrassEffect Lawn() {
    GrassEffect effect;
    effect.density = 9;
    effect.doodads = { Doodad(40), Doodad(10), Doodad(30), Doodad(20) };
    effect.weights = { 75.0f, 3.0f, 12.0f, 10.0f };
    return effect;
}

/// A bed of one flower.
GrassEffect Bed(uint32_t model, uint32_t flags = 0) {
    GrassEffect effect;
    effect.density = 4;
    effect.doodads[0] = Doodad(model, flags);
    effect.weights = { 100.0f, 0.0f, 0.0f, 0.0f };
    return effect;
}

struct MadeChunk {
    std::vector<float> heights = std::vector<float>(GRASS_CHUNK_VERTICES, 0.0f);
    std::vector<std::array<uint8_t, 3>> colours;
    GrassChunk chunk;

    MadeChunk() {
        this->chunk.column = 517;
        this->chunk.row = 498;
        this->chunk.corner = { 3666.6667f, -200.0f, 80.0f };
        this->chunk.heights = this->heights;
    }

    /// The ground as a plane: so much higher for each unit of the world's x and y.
    void Slope(float byX, float byY) {
        for (uint32_t i = 0; i < GRASS_CHUNK_VERTICES; i++) {
            const uint32_t line = i / 17;
            const uint32_t rest = i % 17;
            const float row = static_cast<float>(line) + (rest >= 9 ? 0.5f : 0.0f);
            const float column = rest >= 9 ? static_cast<float>(rest - 9) + 0.5f : static_cast<float>(rest);
            this->heights[i] = -row * GRASS_CELL_SIDE * byX - column * GRASS_CELL_SIDE * byY;
        }
    }
};

struct Planted {
    bool whole = false;
    std::vector<GrassInstance> plants;
    std::vector<GrassRun> runs;
    GrassPlanted counts;
};

/// What the cells of the first ten plants of the chunk of column 7 and row 3 make, each times 31 plus the next.
constexpr uint32_t SEEDED_CELLS = 2866051956u;
/// The same of where they stand in their cell, in 64ths of its side, down the rows then across the columns.
constexpr uint32_t SEEDED_PLACES = 2434303162u;

Planted Plant(const GrassChunk& chunk, const GrassPlanting& planting = {}) {
    Planted planted;
    planted.plants.resize(GRASS_MAX_PLANTS);
    planted.runs.resize(GRASS_MAX_RUNS);
    planted.whole = PlantGrass(chunk, planting, planted.plants, planted.runs, planted.counts);
    planted.plants.resize(planted.whole ? planted.counts.plants : 0);
    planted.runs.resize(planted.whole ? planted.counts.runs : 0);
    return planted;
}

bool SameBytes(const std::vector<GrassInstance>& a, const std::vector<GrassInstance>& b) {
    return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof(GrassInstance)) == 0);
}

const GrassRun* RunOf(const Planted& planted, uint32_t model) {
    const auto found = std::ranges::find_if(planted.runs, [&](const GrassRun& run) { return run.model == model; });
    return found == planted.runs.end() ? nullptr : &*found;
}

/// The cell a plant stands in: its row, then its column.
std::array<uint32_t, 2> CellOf(const GrassInstance& plant) {
    return { std::min(static_cast<uint32_t>(-plant.place[0] / GRASS_CELL_SIDE), GRASS_CELLS - 1), std::min(static_cast<uint32_t>(-plant.place[1] / GRASS_CELL_SIDE), GRASS_CELLS - 1) };
}

struct Three {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

Three FromBytes(const std::array<uint8_t, 3>& bytes) {
    return { static_cast<float>(bytes[0]) / 255.0f * 2.0f - 1.0f, static_cast<float>(bytes[1]) / 255.0f * 2.0f - 1.0f, static_cast<float>(bytes[2]) / 255.0f * 2.0f - 1.0f };
}

/// Where the turn of a plant brings a direction, as the vertex program turns a vertex: an axis times the sine of the angle
/// and the cosine of it are the quaternion.
Three Turned(const GrassInstance& plant, const Three& v) {
    const float angle = static_cast<float>(plant.angle) / 255.0f * PI;
    const Three axis = FromBytes(plant.axis);
    const float length = std::sqrt(axis.x * axis.x + axis.y * axis.y + axis.z * axis.z);
    const float s = std::sin(angle) / length;
    const float w = std::cos(angle);
    const Three q = { axis.x * s, axis.y * s, axis.z * s };
    const float dot = (q.x * v.x + q.y * v.y + q.z * v.z) * 2.0f;
    const float rest = w * w - (q.x * q.x + q.y * q.y + q.z * q.z);
    return { (q.y * v.z - q.z * v.y) * w * 2.0f + dot * q.x + rest * v.x, (q.z * v.x - q.x * v.z) * w * 2.0f + dot * q.y + rest * v.y,
        (q.x * v.y - q.y * v.x) * w * 2.0f + dot * q.z + rest * v.z };
}

bool Close(float a, float b, float within) {
    return std::fabs(a - b) <= within;
}

// ---------------------------------------------------------------------------------------------------------------
// The planting
// ---------------------------------------------------------------------------------------------------------------

void CheckPlanting() {
    const GrassEffect lawn = Lawn();

    // A flat lawn: every draw of a cell sets its nine plants.
    {
        MadeChunk made;
        made.chunk.effects[0] = &lawn;
        const Planted planted = Plant(made.chunk);
        Expect(planted.whole && planted.plants.size() == GRASS_FULL_DENSITY * 9 && planted.counts.turns == planted.plants.size(), "a flat lawn has all its plants");
        Expect(planted.runs.size() == 4 && planted.runs[0].model == 10 && planted.runs[1].model == 20 && planted.runs[2].model == 30 && planted.runs[3].model == 40,
            "the runs of a chunk are in the order of their models");

        uint32_t next = 0;
        bool joined = true;

        for (const GrassRun& run : planted.runs) {
            joined = joined && run.first == next && run.upTo[GRASS_DENSITY_STEPS - 1] == run.count && std::is_sorted(run.upTo.begin(), run.upTo.end());
            next += run.count;
        }

        Expect(joined && next == planted.plants.size(), "the runs follow each other and hold every plant");

        // The shares of the four doodads, as the table of the effect gives them.
        const auto share = [&](uint32_t model) { return static_cast<float>(RunOf(planted, model)->count) / static_cast<float>(planted.plants.size()); };
        Expect(Close(share(40), 0.75f, 0.03f) && Close(share(10), 0.03f, 0.015f) && Close(share(30), 0.12f, 0.03f) && Close(share(20), 0.10f, 0.03f), "the shares of the doodads of an effect");

        bool inside = true;
        bool upright = true;
        bool level = true;
        bool sized = true;
        std::set<uint8_t> angles;

        for (const GrassInstance& plant : planted.plants) {
            inside = inside && plant.place[0] <= 0.0f && plant.place[0] >= -GRASS_CHUNK_SIDE - 0.001f && plant.place[1] <= 0.0f && plant.place[1] >= -GRASS_CHUNK_SIDE - 0.001f
                && plant.place[2] == 0.0f;
            // A plant that does not lean is turned about the vertical alone: what points up still does.
            const Three up = Turned(plant, { 0.0f, 0.0f, 1.0f });
            upright = upright && Close(up.x, 0.0f, 0.02f) && Close(up.y, 0.0f, 0.02f) && Close(up.z, 1.0f, 0.02f);
            const Three normal = FromBytes(plant.normal);
            level = level && Close(normal.x, 0.0f, 0.01f) && Close(normal.y, 0.0f, 0.01f) && normal.z > 0.99f;
            const float size = static_cast<float>(plant.size) / 255.0f * 2.0f;
            sized = sized && size >= 0.66f && size <= 1.34f && plant.push == 64 && plant.colour == std::array<uint8_t, 4>{ 127, 127, 127, 255 };
            angles.insert(plant.angle);
        }

        Expect(inside, "every plant stands in its chunk, on the ground");
        Expect(upright, "a plant that does not lean turns about the vertical");
        Expect(level, "the normal of flat ground points up");
        Expect(sized, "the size, the push and the colour of a plant");
        Expect(angles.size() > 200, "the plants are turned by every angle");

        // Every part of the density brings the plants of its draws: nine each.
        bool parts = true;

        for (uint32_t step = 0; step < GRASS_DENSITY_STEPS; step++) {
            uint32_t sum = 0;

            for (const GrassRun& run : planted.runs) {
                sum += run.upTo[step];
            }

            parts = parts && sum == (step + 1) * GRASS_DENSITY_STEP * 9;
        }

        Expect(parts, "a part of the density brings the plants of its draws");

        uint32_t half = 0;
        uint32_t none = 0;
        uint32_t all = 0;
        uint32_t between = 0;

        for (const GrassRun& run : planted.runs) {
            half += GrassCount(run, {}, 128);
            none += GrassCount(run, {}, 0) + GrassCount(run, {}, 15);
            all += GrassCount(run, {}, 256) + GrassCount(run, {}, 4000);
            between += GrassCount(run, {}, 47);
        }

        Expect(half == 128 * 9 && none == 0 && all == 2 * planted.plants.size() && between == 32 * 9, "what a lower density draws of a run");

        // A lower density is the start of each run, and it is spread over the chunk as the whole is: its plants are those of
        // the first draws, not those of the first cells.
        const GrassRun& grass = *RunOf(planted, 40);
        std::set<std::array<uint32_t, 2>> early;
        std::set<std::array<uint32_t, 2>> whole;

        for (uint32_t i = 0; i < grass.count; i++) {
            whole.insert(CellOf(planted.plants[grass.first + i]));

            if (i < grass.upTo[GRASS_DENSITY_STEPS / 2 - 1]) {
                early.insert(CellOf(planted.plants[grass.first + i]));
            }
        }

        Expect(whole.size() > 55 && early.size() * 10 > whole.size() * 7 && early.size() < whole.size(), "half the density is spread over the whole chunk");

        // The same bytes again, and from several threads at once.
        Expect(SameBytes(planted.plants, Plant(made.chunk).plants), "the same chunk gives the same plants");

        std::array<Planted, 6> others;
        std::vector<std::thread> threads;

        for (Planted& other : others) {
            threads.emplace_back([&] { other = Plant(made.chunk); });
        }

        for (std::thread& thread : threads) {
            thread.join();
        }

        Expect(std::ranges::all_of(others, [&](const Planted& other) { return SameBytes(planted.plants, other.plants); }), "several threads plant the same chunk alike");

        // Another chunk of the map has other places; the same chunk elsewhere in the world has the same, from its corner.
        MadeChunk beside = made;
        beside.chunk.heights = beside.heights;
        beside.chunk.column++;
        Expect(!SameBytes(planted.plants, Plant(beside.chunk).plants), "another chunk is planted otherwise");

        // The sequence starts from the column in the low half of its seed and the row in the high half: the cells of the
        // first plants of a known chunk are known.
        MadeChunk seeded = made;
        seeded.chunk.heights = seeded.heights;
        seeded.chunk.column = 7;
        seeded.chunk.row = 3;
        const Planted fromSeed = Plant(seeded.chunk);
        uint32_t cells = 0;

        for (size_t i = 0; i < 10 && i < fromSeed.plants.size(); i++) {
            const std::array<uint32_t, 2> cell = CellOf(fromSeed.plants[i]);
            cells = cells * 31 + cell[0] * 8 + cell[1];
        }

        Expect(cells == SEEDED_CELLS, "the sequence of a chunk starts from its column and its row");

        if (cells != SEEDED_CELLS) {
            printf("       cells of the seed: %u\n", cells);
        }

        // In its cell a plant takes the first number of the sequence across the columns and the second down the rows.
        uint32_t places = 0;

        for (size_t i = 0; i < 10 && i < fromSeed.plants.size(); i++) {
            const std::array<uint32_t, 2> cell = CellOf(fromSeed.plants[i]);
            const float down = -fromSeed.plants[i].place[0] / GRASS_CELL_SIDE - static_cast<float>(cell[0]);
            const float across = -fromSeed.plants[i].place[1] / GRASS_CELL_SIDE - static_cast<float>(cell[1]);
            places = places * 31 + static_cast<uint32_t>(down * 64.0f);
            places = places * 31 + static_cast<uint32_t>(across * 64.0f);
        }

        Expect(places == SEEDED_PLACES, "the place of a plant in its cell: across from the first number, down from the second");

        if (places != SEEDED_PLACES) {
            printf("       places of the seed: %u\n", places);
        }

        // Two chunks do not sway alike with the same start of the phases, and a caller can still set the count the phases
        // are made from.
        Expect(GrassChunkPhase(7, 3) != GrassChunkPhase(8, 3) && GrassChunkPhase(7, 3) != GrassChunkPhase(7, 4) && GrassChunkPhase(7, 3) != GrassChunkPhase(3, 7),
            "each chunk has its own start of the phases");
        const GrassEffect oneKind = Bed(5);
        MadeChunk counted;
        counted.chunk.effects[0] = &oneKind;
        GrassPlanting own;
        own.phaseStart = 1000u - GrassChunkPhase(counted.chunk.column, counted.chunk.row);
        const Planted ownCount = Plant(counted.chunk, own);
        bool fromCount = ownCount.plants.size() == GRASS_FULL_DENSITY * 4;

        for (size_t i = 0; fromCount && i < ownCount.plants.size(); i++) {
            fromCount = ownCount.plants[i].phase == static_cast<uint8_t>(((1000u + static_cast<uint32_t>(i) + 1u) * 2654435761u) >> 24);
        }

        Expect(fromCount, "a caller's own count for the phases");

        // Ground too steep takes the two numbers of its place and no more: the plants after it are those of a chunk where
        // the same cells grow a doodad without a row, which takes as many.
        MadeChunk cliff;
        cliff.chunk.effects[0] = &lawn;

        for (uint32_t i = 0; i < GRASS_CHUNK_VERTICES; i++) {
            const uint32_t line = i / 17;
            const bool middle = i % 17 >= 9;
            cliff.heights[i] = middle ? (line < 4 ? (3.5f - static_cast<float>(line)) * 20.0f : 0.0f) : (line < 4 ? (4.0f - static_cast<float>(line)) * 20.0f : 0.0f);
        }

        GrassEffect ghost = lawn;

        for (GrassDoodad& doodad : ghost.doodads) {
            doodad.known = false;
        }

        MadeChunk levelled;
        levelled.chunk.effects[0] = &lawn;
        levelled.chunk.effects[1] = &ghost;

        for (uint32_t row = 0; row < 4; row++) {
            levelled.chunk.layers[row].fill(1);
        }

        const Planted onCliff = Plant(cliff.chunk);
        const Planted onLevel = Plant(levelled.chunk);
        const bool lowHalf = std::ranges::all_of(onCliff.plants, [](const GrassInstance& plant) { return CellOf(plant)[0] >= 4; });
        Expect(!onCliff.plants.empty() && onCliff.plants.size() < GRASS_FULL_DENSITY * 9 && lowHalf && SameBytes(onCliff.plants, onLevel.plants),
            "ground too steep takes two numbers of the sequence and no plant");

        // Each plant has the size and the push of its own doodad, and a number that is none gives 0.
        GrassEffect manySizes = lawn;
        const std::array<std::array<float, 3>, 4> given = { { { 1.5f, 1.6f, 4.0f }, { 0.2f, 0.3f, 0.0f }, { 1.0f, 1.1f, 3.0f }, { 0.6f, 0.7f, 2.0f } } };

        for (uint32_t i = 0; i < GRASS_DOODADS; i++) {
            manySizes.doodads[i].sizeLow = given[i][0];
            manySizes.doodads[i].sizeHigh = given[i][1];
            manySizes.doodads[i].push = given[i][2];
        }

        MadeChunk varied;
        varied.chunk.effects[0] = &manySizes;
        const Planted ofSizes = Plant(varied.chunk);
        bool own4 = ofSizes.runs.size() == 4;

        for (uint32_t i = 0; own4 && i < GRASS_DOODADS; i++) {
            const GrassRun* run = RunOf(ofSizes, manySizes.doodads[i].model);
            own4 = run != nullptr;

            for (uint32_t k = 0; own4 && k < run->count; k++) {
                const GrassInstance& plant = ofSizes.plants[run->first + k];
                const float size = static_cast<float>(plant.size) / 255.0f * 2.0f;
                own4 = size >= given[i][0] - 0.005f && size <= given[i][1] + 0.005f && plant.push == static_cast<uint8_t>(given[i][2] / 4.0f * 255.0f + 0.5f);
            }
        }

        Expect(own4, "a plant has the size and the push of its own doodad");

        GrassEffect noNumbers = Bed(5);
        noNumbers.doodads[0].push = std::numeric_limits<float>::quiet_NaN();
        noNumbers.doodads[0].sizeLow = std::numeric_limits<float>::quiet_NaN();
        MadeChunk unsized;
        unsized.chunk.effects[0] = &noNumbers;
        const Planted ofNone = Plant(unsized.chunk);
        Expect(!ofNone.plants.empty() && std::ranges::all_of(ofNone.plants, [](const GrassInstance& plant) { return plant.push == 0 && plant.size == 0; }),
            "a size and a push that are no numbers are 0");

        MadeChunk moved = made;
        moved.chunk.heights = moved.heights;
        moved.chunk.corner = { -9000.0f, 12000.0f, -300.0f };
        const Planted far = Plant(moved.chunk);
        bool same = far.plants.size() == planted.plants.size();

        for (size_t i = 0; same && i < far.plants.size(); i++) {
            same = Close(far.plants[i].place[0], planted.plants[i].place[0], 0.002f) && Close(far.plants[i].place[1], planted.plants[i].place[1], 0.002f)
                && far.plants[i].axis == planted.plants[i].axis && far.plants[i].angle == planted.plants[i].angle;
        }

        Expect(same, "the places of a chunk are counted from its corner");

        // The start of the phases changes the phases alone.
        GrassPlanting later;
        later.phaseStart = 77;
        const Planted phased = Plant(made.chunk, later);
        bool phases = phased.plants.size() == planted.plants.size();
        uint32_t differ = 0;

        for (size_t i = 0; phases && i < phased.plants.size(); i++) {
            GrassInstance one = phased.plants[i];
            differ += one.phase != planted.plants[i].phase ? 1 : 0;
            one.phase = planted.plants[i].phase;
            phases = std::memcmp(&one, &planted.plants[i], sizeof(one)) == 0;
        }

        Expect(phases && differ > planted.plants.size() / 2, "the start of the phases changes the phases alone");

        // Not enough room: nothing written, and what is needed is told.
        std::vector<GrassInstance> few(planted.plants.size() - 1);
        std::memset(static_cast<void*>(few.data()), 0xA5, few.size() * sizeof(GrassInstance));
        std::vector<GrassRun> runs(GRASS_MAX_RUNS);
        GrassPlanted needed;
        const bool refused = !PlantGrass(made.chunk, {}, few, runs, needed);
        const auto* bytes = static_cast<const unsigned char*>(static_cast<const void*>(few.data()));
        Expect(refused && needed.plants == planted.plants.size() && needed.runs == 4 && std::all_of(bytes, bytes + few.size() * sizeof(GrassInstance), [](unsigned char byte) { return byte == 0xA5; }),
            "too little room for the plants");

        std::vector<GrassInstance> room(GRASS_MAX_PLANTS);
        std::vector<GrassRun> threeRuns(3);
        Expect(!PlantGrass(made.chunk, {}, room, threeRuns, needed) && needed.runs == 4 && threeRuns[0].count == 0, "too little room for the runs");

        // Too few heights: no ground, no plant.
        MadeChunk bare = made;
        bare.chunk.heights = std::span<const float>(bare.heights).first(GRASS_CHUNK_VERTICES - 1);
        Expect(Plant(bare.chunk).whole && Plant(bare.chunk).plants.empty(), "a chunk without all its heights has no plant");

        // A model that is not there: its plants are left out, and every other one stands where it stood.
        GrassEffect lacking = lawn;
        lacking.doodads[2].model = GRASS_NO_MODEL;
        MadeChunk without = made;
        without.chunk.heights = without.heights;
        without.chunk.effects[0] = &lacking;
        const Planted fewer = Plant(without.chunk);
        bool kept = fewer.runs.size() == 3 && fewer.counts.turns == planted.counts.turns && !RunOf(fewer, 30);

        for (const uint32_t model : { 10u, 20u, 40u }) {
            const GrassRun* a = RunOf(planted, model);
            const GrassRun* b = RunOf(fewer, model);
            kept = kept && b && a->count == b->count && std::memcmp(&planted.plants[a->first], &fewer.plants[b->first], a->count * sizeof(GrassInstance)) == 0;
        }

        Expect(kept, "a model that is missing leaves the other plants where they stand");

        // A doodad the table does not know takes no turn.
        GrassEffect unknown = lawn;
        unknown.doodads[1].known = false;
        without.chunk.effects[0] = &unknown;
        const Planted skipped = Plant(without.chunk);
        Expect(skipped.runs.size() == 3 && !RunOf(skipped, 10) && skipped.counts.turns == skipped.plants.size() && skipped.counts.turns < planted.counts.turns, "a doodad without a row");

        // The plants of a draw: 8 for an effect that says 0, and never more than the limit.
        GrassEffect silent = lawn;
        silent.density = 0;
        without.chunk.effects[0] = &silent;
        Expect(Plant(without.chunk).plants.size() == GRASS_FULL_DENSITY * 8, "an effect without a density sets 8 plants a draw");
        silent.density = 100000;
        Expect(Plant(without.chunk).plants.size() == GRASS_MAX_PLANTS, "an effect never sets more than the limit");

        // Shares that are no shares.
        GrassEffect odd = lawn;
        odd.weights = { std::numeric_limits<float>::quiet_NaN(), -5.0f, 0.0f, std::numeric_limits<float>::infinity() };
        without.chunk.effects[0] = &odd;
        Expect(Plant(without.chunk).whole && Plant(without.chunk).plants.empty(), "shares that are no numbers plant nothing");
        odd.weights = { 0.0f, 0.0f, 1.0f, 0.0f };
        const Planted one = Plant(without.chunk);
        Expect(one.runs.size() == 1 && one.runs[0].model == 30 && one.plants.size() == GRASS_FULL_DENSITY * 9, "one share alone takes all the plants");

        // A lower planted density.
        GrassPlanting low;
        low.density = 64;
        const Planted thin = Plant(made.chunk, low);
        uint32_t quarter = 0;

        for (const GrassRun& run : thin.runs) {
            quarter += GrassCount(run, low, 16);
        }

        Expect(thin.plants.size() == 64 * 9 && quarter == 16 * 9, "a chunk planted with a lower density");
        low.density = 0;
        Expect(Plant(made.chunk, low).whole && Plant(made.chunk, low).plants.empty(), "a density of 0 plants nothing");
        low.density = 100000;
        Expect(SameBytes(Plant(made.chunk, low).plants, planted.plants), "the planted density is held to the full one");
    }

    // The colour of the ground, and a doodad that keeps its own.
    {
        const GrassEffect plain = Bed(5);
        const GrassEffect own = Bed(6, GRASS_OWN_COLOUR);
        MadeChunk made;
        made.colours.assign(GRASS_CHUNK_VERTICES, { 10, 20, 30 });
        made.chunk.colours = made.colours;
        made.chunk.effects[0] = &plain;
        const Planted coloured = Plant(made.chunk);
        Expect(!coloured.plants.empty() && std::ranges::all_of(coloured.plants, [](const GrassInstance& plant) { return plant.colour == std::array<uint8_t, 4>{ 10, 20, 30, 255 }; }),
            "a plant takes the colour of the ground under it");
        made.chunk.effects[0] = &own;
        const Planted kept = Plant(made.chunk);
        Expect(!kept.plants.empty() && std::ranges::all_of(kept.plants, [](const GrassInstance& plant) { return plant.colour == std::array<uint8_t, 4>{ 127, 127, 127, 255 }; }),
            "a doodad with its own colour does not take the ground's");

        // A colour that changes across the chunk: red grows with the rows.
        for (uint32_t i = 0; i < GRASS_CHUNK_VERTICES; i++) {
            made.colours[i][0] = static_cast<uint8_t>(i / 17 * 30);
        }

        made.chunk.effects[0] = &plain;
        const Planted graded = Plant(made.chunk);
        bool follows = !graded.plants.empty();

        for (const GrassInstance& plant : graded.plants) {
            follows = follows && Close(static_cast<float>(plant.colour[0]), -plant.place[0] / GRASS_CELL_SIDE * 30.0f, 16.0f);
        }

        Expect(follows, "the colour is that of the triangle under the plant");
    }

    // Slopes: the plant stands on the ground, its normal is the ground's, and one that leans is turned to it.
    {
        const GrassEffect straight = Bed(5);
        const GrassEffect leaning = Bed(6, GRASS_LEANS_WITH_GROUND);
        MadeChunk made;
        made.Slope(0.3f, -0.5f);
        const float length = std::sqrt(0.3f * 0.3f + 0.5f * 0.5f + 1.0f);
        const Three normal = { -0.3f / length, 0.5f / length, 1.0f / length };

        made.chunk.effects[0] = &straight;
        const Planted upright = Plant(made.chunk);
        made.chunk.effects[0] = &leaning;
        const Planted leant = Plant(made.chunk);
        bool onGround = !upright.plants.empty() && upright.plants.size() == leant.plants.size();
        bool normals = true;
        bool stands = true;
        bool leans = true;

        for (size_t i = 0; onGround && i < upright.plants.size(); i++) {
            const GrassInstance& plant = upright.plants[i];
            onGround = Close(plant.place[2], plant.place[0] * 0.3f + plant.place[1] * -0.5f, 0.01f) && plant.place == leant.plants[i].place;
            const Three read = FromBytes(plant.normal);
            normals = normals && Close(read.x, normal.x, 0.01f) && Close(read.y, normal.y, 0.01f) && Close(read.z, normal.z, 0.01f);
            const Three up = Turned(plant, { 0.0f, 0.0f, 1.0f });
            stands = stands && Close(up.z, 1.0f, 0.02f);
            const Three lean = Turned(leant.plants[i], { 0.0f, 0.0f, 1.0f });
            leans = leans && Close(lean.x, normal.x, 0.04f) && Close(lean.y, normal.y, 0.04f) && Close(lean.z, normal.z, 0.04f);
        }

        Expect(onGround, "a plant on a slope stands on the ground");
        Expect(normals, "the normal of a plant is that of the ground under it");
        Expect(stands, "on a slope a plant that does not lean stays upright");
        Expect(leans, "a plant that leans is turned to the normal of the ground");

        // Too steep: bare.
        made.Slope(2.5f, 0.0f);
        const Planted steep = Plant(made.chunk);
        Expect(steep.whole && steep.plants.empty() && steep.counts.turns == 0, "ground that is too steep stays bare");
        made.Slope(2.0f, 0.0f);
        Expect(!Plant(made.chunk).plants.empty(), "ground under the limit is planted");
    }

    // Layers, holes and empty cells.
    {
        const GrassEffect lawn2 = Bed(5);
        const GrassEffect bed = Bed(6);
        MadeChunk made;
        // At the origin of the world, where no place is rounded: a plant on the edge of a cell stays in it.
        made.chunk.corner = {};
        made.chunk.effects[0] = &lawn2;
        made.chunk.effects[9] = &bed;
        // The bed in row 2, columns 5 to 7; layer 3 has no effect, in row 6 column 1; a hole in row 4 column 0; row 7 column 3 left empty.
        made.chunk.layers[2][5] = made.chunk.layers[2][6] = made.chunk.layers[2][7] = 9;
        made.chunk.layers[6][1] = 3;
        made.chunk.holes[4] = 1u << 0;
        made.chunk.empty[7] = 1u << 3;
        const Planted planted = Plant(made.chunk);
        bool right = planted.runs.size() == 2;
        std::set<std::array<uint32_t, 2>> cells;

        for (const GrassRun& run : planted.runs) {
            for (uint32_t i = 0; i < run.count; i++) {
                const std::array<uint32_t, 2> cell = CellOf(planted.plants[run.first + i]);
                cells.insert(cell);
                right = right && (run.model == 6) == (cell[0] == 2 && cell[1] >= 5);
            }
        }

        Expect(right, "each cell grows the effect of its layer");
        Expect(!cells.count({ 6, 1 }), "a layer without an effect grows nothing");
        Expect(!cells.count({ 4, 0 }), "nothing grows in a hole");
        Expect(!cells.count({ 7, 3 }), "nothing grows in a cell left empty");
        Expect(cells.size() >= 55 && cells.size() <= 61, "the other cells of a full chunk are planted");

        // A layer past the last: nothing, and nothing read past the effects.
        made.chunk.layers[0][0] = 200;
        Expect(Plant(made.chunk).whole, "a layer that does not exist");
    }

    // The most runs a chunk can have.
    {
        std::array<GrassEffect, GRASS_LAYERS> effects;
        MadeChunk made;

        for (uint32_t layer = 0; layer < GRASS_LAYERS; layer++) {
            effects[layer].density = 4;

            for (uint32_t i = 0; i < GRASS_DOODADS; i++) {
                effects[layer].doodads[i] = Doodad(1000 - layer * 4 - i);
                effects[layer].weights[i] = 25.0f;
            }

            made.chunk.effects[layer] = &effects[layer];
        }

        for (uint32_t row = 0; row < GRASS_CELLS; row++) {
            for (uint32_t column = 0; column < GRASS_CELLS; column++) {
                made.chunk.layers[row][column] = static_cast<uint8_t>((row * GRASS_CELLS + column) % GRASS_LAYERS);
            }
        }

        const Planted planted = Plant(made.chunk);
        Expect(planted.whole && planted.runs.size() == GRASS_MAX_RUNS && std::ranges::is_sorted(planted.runs, {}, &GrassRun::model) && planted.plants.size() == GRASS_FULL_DENSITY * 4,
            "a chunk with every run it can have");
    }
}

// ---------------------------------------------------------------------------------------------------------------
// The settings and the programs
// ---------------------------------------------------------------------------------------------------------------

void CheckSettings() {
    GrassSettings settings;
    Expect(HasGrass(settings) && GrassFadeStart(settings) == 272.0f && GrassFadeEnd(settings) == 320.0f, "the defaults");

    GrassSettings off = settings;
    off.groundEffectDensity = 0;
    std::array<GrassPictureDescription, GRASS_PICTURES> pictures;
    Expect(!HasGrass(off) && DescribeGrassPictures(off, pictures) == 0 && GrassPictureBytes(off) == 0 && GrassDensityAt(off, 1.0f) == 0, "no grass with a density of 0");

    // Under one step no run draws a plant: that is off as well, with no picture of the lamps.
    off.groundEffectDensity = GRASS_DENSITY_STEP - 1;
    Expect(!HasGrass(off) && DescribeGrassPictures(off, pictures) == 0 && GrassPictureBytes(off) == 0 && GrassDensityAt(off, 1.0f) == 0, "no grass under one step of the density");
    off.groundEffectDensity = GRASS_DENSITY_STEP;
    Expect(HasGrass(off) && DescribeGrassPictures(off, pictures) == 3 && GrassDensityAt(off, 1.0f) == GRASS_DENSITY_STEP, "one step of the density is grass");
    off.groundEffectDensity = 2 * GRASS_DENSITY_STEP + 5;
    Expect(GrassDensityAt(off, 1.0f) == 2 * GRASS_DENSITY_STEP, "a density between two steps is the lower one");
    off = settings;
    off.groundEffectDist = 0.0f;
    Expect(!HasGrass(off) && DescribeGrassPictures(off, pictures) == 0 && GrassDensityAt(off, 0.0f) == 0, "no grass with a distance of 0");
    off.groundEffectDist = std::numeric_limits<float>::quiet_NaN();
    Expect(!HasGrass(off), "no grass with a distance that is no number");

    // The fade.
    GrassSettings raid = settings;
    raid.groundEffectDist = 200.0f;
    Expect(Close(GrassFadeStart(raid), 170.0f, 0.001f), "a fade that does not start before the end starts at 0.85 of it");
    raid.groundEffectFade = 70.0f;
    Expect(GrassFadeStart(raid) == 70.0f, "the fade starts where it is set");
    raid.groundEffectFade = -1.0f;
    Expect(GrassFadeStart(raid) == 0.0f, "a fade under 0 starts at the eye");
    raid.groundEffectFade = std::numeric_limits<float>::quiet_NaN();
    Expect(Close(GrassFadeStart(raid), 170.0f, 0.001f), "a fade that is no number");

    // No jump: the start follows the setting up to 0.85 of the end and stays there.
    GrassSettings late = settings;
    late.groundEffectFade = 271.0f;
    const float before = GrassFadeStart(late);
    late.groundEffectFade = 273.0f;
    Expect(before == 271.0f && GrassFadeStart(late) == 272.0f, "the start of the fade does not jump");

    // The density by distance.
    Expect(GrassDensityAt(settings, 0.0f) == 256 && GrassDensityAt(settings, 319.0f) == 256 && GrassDensityAt(settings, 320.0f) == 0 && GrassDensityAt(settings, 1.0e9f) == 0,
        "without thinning the density is the same up to the end");
    GrassSettings thin = settings;
    thin.farDensity = 64;
    thin.thinFrom = 0.5f;
    Expect(GrassDensityAt(thin, 100.0f) == 256 && GrassDensityAt(thin, 160.0f) == 256 && GrassDensityAt(thin, 240.0f) == 160 && GrassDensityAt(thin, 319.9f) == 64
        && GrassDensityAt(thin, 320.0f) == 0, "the density thins out from its start to the end");
    thin.groundEffectDensity = 128;
    Expect(GrassDensityAt(thin, 0.0f) == 128 && GrassDensityAt(thin, 240.0f) == 96, "a lower setting thins from itself");
    thin.groundEffectDensity = 100000;
    Expect(GrassDensityAt(thin, 0.0f) == 256, "the density is held to the full one");
    GrassSettings between = settings;
    between.farDensity = 70;
    Expect(GrassDensityAt(between, 319.9f) == 64, "a far density between two steps is the lower one");
    between.farDensity = 10;
    Expect(GrassDensityAt(between, 319.9f) == 0 && GrassDensityAt(between, 100.0f) == 256, "a far density under one step");

    bool steps = true;

    for (float distance = 0.0f; distance < 330.0f; distance += 0.37f) {
        steps = steps && GrassDensityAt(thin, distance) % GRASS_DENSITY_STEP == 0;
    }

    Expect(steps, "the density by distance is a number of whole parts");

    // The programs.
    const SceneWays maps = { LightSource::Screen, true };
    const SceneWays none = { LightSource::Screen, false };
    const auto pixel = [](const GrassSettings& s, const GrassWays& w, const SceneWays& scene) { return ChooseGrassPrograms(s, w, scene).pixel.entry; };
    GrassSettings lit = settings;
    lit.sunShadows = false;
    const ProgramPair programs = ChooseGrassPrograms(settings, {}, maps);
    Expect(programs.vertex.container == "detaildoodad" && programs.vertex.entry == 0 && programs.vertex.stage == Stage::Vertex && programs.pixel.container == "detaildoodad"
        && programs.pixel.stage == Stage::Pixel, "the files of the plants");
    Expect(pixel(settings, {}, maps) == 13 && pixel(settings, {}, none) == 12 && pixel(lit, {}, maps) == 12 && pixel(settings, { false, false }, maps) == 1
        && pixel(lit, { false, true }, none) == 0, "the pixel program by shadow and second target");
}

// ---------------------------------------------------------------------------------------------------------------
// The blocks and the records
// ---------------------------------------------------------------------------------------------------------------

GrassLampPlan SomeLamps(const SceneFrame& frame) {
    GrassLampInputs inputs;
    inputs.eye = { 10.0f, 20.0f, 30.0f };
    inputs.lampLists = true;
    return PlanGrassLamps({}, frame, {}, inputs, {});
}

void CheckBlocks() {
    const SceneFrame frame = SomeFrame();
    const GrassLampPlan lamps = SomeLamps(frame);
    const Vector3 corner = { 40.0f, -70.0f, 5.0f };

    // The places: the view of SomeFrame looks along x from (10, 20, 30); right is -y, up is z.
    {
        GrassMoment moment;
        moment.time = 3.25;
        moment.wind = 1.5f;
        GrassValues values;
        values.plantScale = 1.25f;
        const Bytes block = Filled(GRASS_PLACES_BYTES, [&](std::span<std::byte> to) { return FillGrassPlaces(frame, corner, lamps, values, moment, to); }, "the places of a chunk");
        Expect(RowIs(block, 0, 0.0f, 0.0f, 1.0f, 0.0f) && RowIs(block, 1, -1.0f, 0.0f, 0.0f, 0.0f) && RowIs(block, 2, 0.0f, 1.0f, 0.0f, 0.0f), "the axes of a chunk in the view");
        // The corner seen from the eye: 90 to the right, 25 under, 30 ahead.
        Expect(RowIsNear(block, 3, 90.0f, -25.0f, 30.0f, 1.0f), "the corner of a chunk in the view");
        Expect(RowIs(block, 4, 1.25f, 0.0f, 0.0f, 0.0f), "the scale of the plants");
        Expect(RowIsNear(block, 5, 10.0f - 40.0f, 20.0f + 70.0f, 1.0f / 640.0f, 0.0f), "the square of the lamps is counted from the chunk");
        Expect(RowIsNear(block, 6, 3.25f, 1.5f, 0.0f, 0.0f) && RowIs(block, 7, 1.0e5f, 1.0e5f, 0.0f, 0.0f), "the wind, and nobody who pushes");

        // A long time comes back to the same sway: both of its turns are whole.
        for (const double time : { 123456.789, -777.25, 31.5, 1.0e9 }) {
            moment.time = time;
            Bytes later(GRASS_PLACES_BYTES);
            FillGrassPlaces(frame, corner, lamps, values, moment, later);
            const double held = FloatAt(later, 6, 0);
            Expect(std::fabs(held) <= 32.0 && std::fabs(std::cos(held) - std::cos(time)) < 2.0e-3 && std::fabs(std::sin(1.2 * held) - std::sin(1.2 * time)) < 2.0e-3,
                "a long time sways as a short one");
        }

        moment.time = std::numeric_limits<double>::infinity();
        moment.wind = std::numeric_limits<float>::quiet_NaN();
        Bytes odd(GRASS_PLACES_BYTES);
        FillGrassPlaces(frame, corner, lamps, values, moment, odd);
        Expect(RowIs(odd, 6, 0.0f, 1.0f, 0.0f, 0.0f), "a time and a wind that are no numbers");

        // Somebody pushes: from the chunk as well.
        moment = {};
        moment.pusher = { 45.0f, -60.0f, 7.0f };
        moment.pushStrength = 2.0f;
        moment.pushReach = 3.0f;
        Bytes pushed(GRASS_PLACES_BYTES);
        FillGrassPlaces(frame, corner, {}, {}, moment, pushed);
        Expect(RowIs(pushed, 6, 0.0f, 1.0f, 2.0f, 3.0f) && RowIs(pushed, 7, 5.0f, 10.0f, 2.0f, 0.0f), "who pushes is counted from the chunk");
        Expect(RowIs(pushed, 5, 0.0f, 0.0f, 0.0f, 0.0f) && RowIs(pushed, 4, 1.0f, 0.0f, 0.0f, 0.0f), "without lamps no square");
        moment.pushReach = 0.0f;
        FillGrassPlaces(frame, corner, {}, {}, moment, pushed);
        Expect(RowIs(pushed, 6, 0.0f, 1.0f, 0.0f, 0.0f) && RowIs(pushed, 7, 1.0e5f, 1.0e5f, 0.0f, 0.0f), "without a reach nobody pushes");
        moment.pushReach = 3.0f;
        moment.pushStrength = 0.0f;
        FillGrassPlaces(frame, corner, {}, {}, moment, pushed);
        Expect(RowIs(pushed, 6, 0.0f, 1.0f, 0.0f, 0.0f) && RowIs(pushed, 7, 1.0e5f, 1.0e5f, 0.0f, 0.0f), "without a strength nobody pushes");

        // Far from the origin the corner of a chunk still lands where it is.
        SceneFrame far = frame;
        far.frame.groundToView.m[12] = 17000.25f;
        far.frame.groundToView.m[13] = -30.0f;
        far.frame.groundToView.m[14] = 16000.5f;
        Bytes distant(GRASS_PLACES_BYTES);
        FillGrassPlaces(far, { -16000.0f, 17000.0f, 31.0f }, {}, {}, {}, distant);
        Expect(RowIsNear(distant, 3, 0.25f, 1.0f, 0.5f, 1.0f), "a chunk far from the origin");
    }

    // The fade.
    {
        const Bytes fade = Filled(GRASS_FADE_BYTES, [&](std::span<std::byte> to) { return FillGrassFade({}, to); }, "the fade");
        Expect(RowIsNear(fade, 0, -1.0f / 48.0f, 320.0f / 48.0f, 0.0f, 0.0f), "the fade of the defaults");
        // What is drawn: all of a plant at the start, nothing at the end.
        const auto drawn = [&](const Bytes& block, float distance) { return std::clamp(distance * FloatAt(block, 0, 0) + FloatAt(block, 0, 1), 0.0f, 1.0f); };
        GrassSettings raid;
        raid.groundEffectDist = 200.0f;
        raid.groundEffectFade = 70.0f;
        Bytes other(GRASS_FADE_BYTES);
        FillGrassFade(raid, other);
        Expect(Close(drawn(other, 70.0f), 1.0f, 1.0e-4f) && Close(drawn(other, 200.0f), 0.0f, 1.0e-4f) && Close(drawn(other, 135.0f), 0.5f, 1.0e-4f) && drawn(fade, 100.0f) == 1.0f,
            "a plant is whole at the start of the fade and gone at its end");
    }

    // The surface and the choice of fogs.
    {
        const Bytes surface = Filled(GRASS_SURFACE_BYTES, [&](std::span<std::byte> to) { return FillGrassSurface(to); }, "the surface");
        Expect(RowsAreZero(surface, 0, 0), "no baked shadow and no switch");

        std::array<Fog, 3> fogs;
        SceneFrame foggy = frame;
        foggy.frame.fogs = fogs;
        const Bytes choice = Filled(GRASS_FOG_CHOICE_BYTES, [&](std::span<std::byte> to) { return FillGrassFogChoice(foggy, {}, to); }, "the choice of fogs");
        Expect(RowIs(choice, 0, 0.0f, 0.0f, 0.0f, 0.0f) && RowIs(choice, 1, 0.0f, 0.0f, 0.0f, 0.0f) && RowIs(choice, 3, 1.0f, 2.0f, 0.0f, 3.0f), "three fogs are mixed");
        Bytes grid(GRASS_FOG_CHOICE_BYTES);
        FillGrassFogChoice(frame, { true, true }, grid);
        Expect(RowIs(grid, 1, 0.0f, 0.0f, 0.0f, 1.0f) && RowIs(grid, 3, 0.0f, 0.0f, 0.0f, 1.0f), "the grid, and never a count of 0");
    }

    // The records.
    {
        const GrassSlots slots = { 60, 61, 62 };
        const GrassPixelBlocks blocks = { 0x2000, 0x3000, 0x4000, 0x5000, 0x6000, 0x7000, 0x8000, UNREAD };
        const Bytes pixel = Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillGrassPixelRecord(frame, slots, lamps, blocks, 77, to); }, "the pixel record of a plant");
        std::set<uint32_t> blocksNamed;
        std::set<uint32_t> images;

        for (uint32_t i = 0; i < RECORD_BLOCK_ADDRESSES; i++) {
            if (AddressAt(pixel, i * 8) != UNREAD) {
                blocksNamed.insert(i);
            }
        }

        for (uint32_t i = 0; i < RECORD_IMAGES; i++) {
            if (ImageAt(pixel, i) != frame.black) {
                images.insert(i);
            }
        }

        Expect(blocksNamed == std::set<uint32_t>{ 1, 3, 5, 6, 7, 8, 9 } && AddressAt(pixel, 8) == 0x2000 && AddressAt(pixel, 24) == 0x3000 && AddressAt(pixel, 40) == 0x4000
            && AddressAt(pixel, 48) == 0x5000 && AddressAt(pixel, 56) == 0x6000 && AddressAt(pixel, 64) == 0x7000 && AddressAt(pixel, 72) == 0x8000, "the blocks of a plant's pixel stage");
        Expect(images == std::set<uint32_t>{ 0, 1, 5, 16 } && ImageAt(pixel, 0) == 77 && ImageAt(pixel, 1) == 60 && ImageAt(pixel, 5) == frame.shadowMaps
            && ImageAt(pixel, 16) == frame.frame.fogGrid, "the pictures of a plant");
        Expect(SamplerAt(pixel, 0) == frame.frame.layerSampler && SamplerAt(pixel, 1) == frame.frame.clampSampler && SamplerAt(pixel, 4) == frame.shadowSampler
            && SamplerAt(pixel, 13) == frame.frame.clampSampler, "the samplers of a plant");

        Bytes dark(RECORD_BYTES);
        FillGrassPixelRecord(frame, slots, {}, blocks, 77, dark);
        Expect(ImageAt(dark, 1) == frame.black, "without a picture of the lamps the black one is read");

        const Bytes vertex = Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillGrassVertexRecord({ 0x2000, 0x3000, 0x4000, UNREAD }, to); }, "the vertex record of a plant");
        Expect(AddressAt(vertex, 8) == 0x2000 && AddressAt(vertex, 16) == 0x3000 && AddressAt(vertex, 32) == 0x4000 && AddressAt(vertex, 0) == UNREAD && AddressAt(vertex, 24) == UNREAD,
            "the blocks of a plant's vertex stage");
    }
}

// ---------------------------------------------------------------------------------------------------------------
// The picture of the lamps
// ---------------------------------------------------------------------------------------------------------------

void CheckLamps() {
    const SceneFrame frame = SomeFrame();
    GrassLampInputs inputs;
    inputs.eye = { 10.0f, 20.0f, 30.0f };
    inputs.lampLists = true;
    inputs.lampStamp = 5;
    inputs.groundStamp = 9;

    // The pictures.
    {
        std::array<GrassPictureDescription, GRASS_PICTURES> pictures;
        Expect(DescribeGrassPictures({}, pictures) == 3 && pictures[0].picture == GrassPicture::LampDepth && pictures[0].format == PictureFormat::R32Float
            && pictures[1].picture == GrassPicture::LampNormals && pictures[1].format == PictureFormat::RGBA8 && pictures[2].picture == GrassPicture::Lamps
            && pictures[2].format == PictureFormat::RGBA16Float && pictures[2].size == 1024 && pictures[2].bytes == 8u << 20 && pictures[0].kept, "the pictures of the lamps");
        Expect(GrassPictureBytes({}) == 20u << 20, "the bytes of the pictures of the lamps");
        Expect(DescribeGrassPictures({}, std::span(pictures).first(2)) == 0, "too little room for the pictures");
        GrassSettings settings;
        settings.lamps = false;
        Expect(DescribeGrassPictures(settings, pictures) == 0 && GrassPictureBytes(settings) == 0 && !PlanGrassLamps(settings, frame, {}, inputs, {}).drawn, "no picture with the lamps off");
        settings = {};
        settings.lampPictureSize = 3;
        Expect(DescribeGrassPictures(settings, pictures) == 3 && pictures[0].size == SMALLEST_GRASS_LAMP_PICTURE, "the least size of the picture");
        settings.lampPictureSize = 1u << 30;
        Expect(DescribeGrassPictures(settings, pictures) == 3 && pictures[0].size == LARGEST_GRASS_LAMP_PICTURE && PlanGrassLamps(settings, frame, {}, inputs, {}).size == LARGEST_GRASS_LAMP_PICTURE,
            "the greatest size of the picture");
    }

    // The first frame makes both draws, in order.
    const GrassLampPlan first = PlanGrassLamps({}, frame, {}, inputs, {});
    Expect(first.drawn && first.drawCount == 2 && first.draws[0].step == GrassLampStep::Ground && first.draws[1].step == GrassLampStep::Lamps, "the first frame makes both draws");
    Expect(first.draws[0].programs.vertex == ProgramName{ "terrainlightmapprepass", 0, Stage::Vertex } && first.draws[0].programs.pixel == ProgramName{ "terrainlightmapprepass", 0, Stage::Pixel }
        && first.draws[1].programs.vertex == ProgramName{ "TerrainLightMap", 0, Stage::Vertex } && first.draws[1].programs.pixel == ProgramName{ "TerrainLightMap", 0, Stage::Pixel },
        "the programs of the two draws");
    Expect(first.draws[0].targetCount == 2 && first.draws[0].targets[0] == GrassPicture::LampDepth && first.draws[0].targets[1] == GrassPicture::LampNormals && first.draws[0].depth
        && !first.draws[0].readsLampLists && first.draws[1].targetCount == 1 && first.draws[1].targets[0] == GrassPicture::Lamps && !first.draws[1].depth && first.draws[1].readsLampLists
        && first.draws[1].texels == 1024u * 1024u, "what the two draws write and read");
    Expect(first.side == 640.0f && first.size == 1024 && first.deep == 3000.0f && first.centre.x == 10.0f && first.centre.y == 20.0f && first.centre.z == 1530.0f && first.kept.holds,
        "the square is around the eye, twice as wide as the plants reach, seen from above it");

    // Nothing moved: nothing is made again.
    Expect(PlanGrassLamps({}, frame, {}, inputs, first.kept).drawn && PlanGrassLamps({}, frame, {}, inputs, first.kept).drawCount == 0, "a still frame makes nothing again");

    const auto steps = [&](const GrassSettings& settings, const SceneFrame& now, const GrassValues& values, const GrassLampInputs& given, const GrassLampKept& before) {
        const GrassLampPlan plan = PlanGrassLamps(settings, now, values, given, before);
        return plan.drawCount == 2 ? 3 : plan.drawCount == 1 ? (plan.draws[0].step == GrassLampStep::Lamps ? 2 : 1) : 0;
    };

    // The view turned: the lamps are found through the cells of the view, so they are summed again; the ground is not.
    SceneFrame turned = frame;
    turned.frame.groundToView.m[0] = 0.6f;
    Expect(steps({}, turned, {}, inputs, first.kept) == 2, "a view that turned sums the lamps again");
    SceneFrame wider = frame;
    wider.frame.viewToClip.m[0] = 1.25f;
    Expect(steps({}, wider, {}, inputs, first.kept) == 2, "a wider view sums the lamps again");

    GrassLampInputs changed = inputs;
    changed.lampStamp = 6;
    Expect(steps({}, frame, {}, changed, first.kept) == 2, "a lamp that changed sums the lamps again");
    changed = inputs;
    changed.groundStamp = 10;
    Expect(steps({}, frame, {}, changed, first.kept) == 3, "ground that changed makes both again");
    changed = inputs;
    changed.startAgain = true;
    Expect(steps({}, frame, {}, changed, first.kept) == 3, "start again makes both");
    changed = inputs;
    changed.eye.x += 0.5f;
    Expect(steps({}, frame, {}, changed, first.kept) == 3, "an eye that moved makes both again");
    changed = inputs;
    changed.eye.y -= 0.5f;
    Expect(steps({}, frame, {}, changed, first.kept) == 3, "an eye that moved along y makes both again");
    changed = inputs;
    changed.eye.z += 0.5f;
    Expect(steps({}, frame, {}, changed, first.kept) == 3, "an eye that went up makes both again");
    GrassValues deeper;
    deeper.lampDeep = 2000.0f;
    Expect(steps({}, frame, deeper, inputs, first.kept) == 3, "another depth makes both again");
    GrassValues higher;
    higher.lampAbove = 1400.0f;
    Expect(steps({}, frame, higher, inputs, first.kept) == 3, "another height of the plane makes both again");
    SceneFrame lifted = frame;
    lifted.frame.origin.y -= 100.0f;
    Expect(steps({}, lifted, {}, inputs, first.kept) == 3, "another origin along y makes both again");
    lifted = frame;
    lifted.frame.origin.z += 100.0f;
    Expect(steps({}, lifted, {}, inputs, first.kept) == 3, "a higher origin makes both again");
    SceneFrame elsewhere = frame;
    elsewhere.frame.origin.x += 100.0f;
    Expect(steps({}, elsewhere, {}, inputs, first.kept) == 3, "another origin makes both again");

    GrassSettings smaller;
    smaller.lampPictureSize = 512;
    Expect(steps(smaller, frame, {}, inputs, first.kept) == 3, "another size makes both again");
    GrassSettings nearer;
    nearer.groundEffectDist = 200.0f;
    Expect(steps(nearer, frame, {}, inputs, first.kept) == 3 && PlanGrassLamps(nearer, frame, {}, inputs, {}).side == 400.0f, "another reach makes both again");

    // A centre that follows by steps: a small move of the eye leaves the ground as it is.
    GrassValues stepped;
    stepped.lampCentreStep = 32.0f;
    stepped.lampSpan = 700.0f;
    const GrassLampPlan held = PlanGrassLamps({}, frame, stepped, inputs, {});
    Expect(held.centre.x == 0.0f && held.centre.y == 32.0f && held.centre.z == 1532.0f && held.side == 700.0f, "a centre held to steps");
    changed = inputs;
    changed.eye = { 12.0f, 23.0f, 31.0f };
    SceneFrame walked = frame;
    walked.frame.groundToView.m[12] = 23.0f;
    Expect(steps({}, walked, stepped, changed, held.kept) == 2, "with a centre held to steps a small move sums the lamps alone");
    changed.eye.x = 17.0f;
    Expect(steps({}, walked, stepped, changed, held.kept) == 3, "past a step the ground is drawn again");

    // No picture: no lists of lamps, an eye that is no place, no grass.
    changed = inputs;
    changed.lampLists = false;
    Expect(!PlanGrassLamps({}, frame, {}, changed, first.kept).drawn && !PlanGrassLamps({}, frame, {}, changed, first.kept).kept.holds, "without the lists of the lamps no picture");
    changed = inputs;
    changed.eye.y = std::numeric_limits<float>::quiet_NaN();
    Expect(!PlanGrassLamps({}, frame, {}, changed, {}).drawn, "an eye that is no place");
    GrassSettings off;
    off.groundEffectDensity = 0;
    Expect(!PlanGrassLamps(off, frame, {}, inputs, {}).drawn, "no picture without grass");
    off.groundEffectDensity = GRASS_DENSITY_STEP - 1;
    Expect(!PlanGrassLamps(off, frame, {}, inputs, {}).drawn && PlanGrassLamps(off, frame, {}, inputs, {}).drawCount == 0, "no picture under one step of the density");
    GrassValues flat;
    flat.lampDeep = 0.0f;
    Expect(!PlanGrassLamps({}, frame, flat, inputs, {}).drawn, "no picture without depth");

    // The chunks of the first draw.
    Expect(GrassLampSquareTouches(first, { 10.0f, 20.0f, 0.0f }) && GrassLampSquareTouches(first, { -309.0f, 20.0f, 0.0f }) && !GrassLampSquareTouches(first, { -311.0f, 20.0f, 0.0f })
        && GrassLampSquareTouches(first, { 363.0f, 20.0f, 0.0f }) && !GrassLampSquareTouches(first, { 364.0f, 20.0f, 0.0f }) && !GrassLampSquareTouches(first, { 10.0f, 374.0f, 0.0f })
        && !GrassLampSquareTouches({}, { 10.0f, 20.0f, 0.0f }), "the chunks of ground that touch the square");

    // The block of the ground from above: a vertex at the centre and 100 under the plane is in the middle, a third deep.
    {
        const Bytes ground = Filled(GRASS_LAMP_GROUND_BYTES, [&](std::span<std::byte> to) { return FillGrassLampGround(first, {}, to); }, "the ground from above");
        Expect(RowIs(ground, 0, 1.0f, 0.0f, 0.0f, -10.0f) && RowIs(ground, 1, 0.0f, 1.0f, 0.0f, -20.0f) && RowIs(ground, 2, -0.0f, -0.0f, -1.0f, 1530.0f), "from ground space to the view from above");
        Expect(RowIsNear(ground, 4, 1.0f / 320.0f, 0.0f, 0.0f, 0.0f) && RowIsNear(ground, 5, 0.0f, 1.0f / 320.0f, 0.0f, 0.0f) && RowIsNear(ground, 6, 0.0f, 0.0f, 1.0f / 3000.0f, 0.0f)
            && RowIs(ground, 7, 0.0f, 0.0f, 0.0f, 1.0f), "from the view from above to the square");

        // Vertices that are placed: moved by (100, 200, 50).
        Matrix placed;
        placed.m[12] = 100.0f;
        placed.m[13] = 200.0f;
        placed.m[14] = 50.0f;
        Bytes moved(GRASS_LAMP_GROUND_BYTES);
        FillGrassLampGround(first, placed, moved);
        Expect(RowIs(moved, 0, 1.0f, 0.0f, 0.0f, 90.0f) && RowIs(moved, 1, 0.0f, 1.0f, 0.0f, 180.0f) && RowIs(moved, 2, -0.0f, -0.0f, -1.0f, 1480.0f), "vertices that are placed");
    }

    // The block of the second draw: the point under the middle of the square, 1500 under the plane, is the eye.
    {
        const Bytes view = Filled(GRASS_LAMP_VIEW_BYTES, [&](std::span<std::byte> to) { return FillGrassLampView(frame, first, to); }, "the view of the lamps");
        Expect(RowsAreZero(view, 0, 1) && RowIs(view, 2, 0.0f, 0.0f, 1.0f, 0.0f) && RowIs(view, 3, -1.0f, 0.0f, 0.0f, 0.0f) && RowIs(view, 4, -0.0f, -1.0f, -0.0f, 0.0f)
            && RowIsNear(view, 5, 0.0f, 1500.0f, 0.0f, 1.0f), "from the view from above to the view of the frame");
        // 10 across, 20 up the square and 1400 down: the ground place (20, 40, 130), which the view sees 20 to the left, 100 up, 10 ahead.
        const auto through = [&](uint32_t i) { return 10.0f * FloatAt(view, 2, i) + 20.0f * FloatAt(view, 3, i) + 1400.0f * FloatAt(view, 4, i) + FloatAt(view, 5, i); };
        Expect(Close(through(0), -20.0f, 1.0e-3f) && Close(through(1), 100.0f, 1.0e-3f) && Close(through(2), 10.0f, 1.0e-3f), "a texel is carried to the view of the frame");
        Expect(RowIs(view, 6, 1.5f, 0.0f, 0.0f, 0.0f) && RowIs(view, 7, 0.0f, 2.5f, 0.0f, 0.0f) && RowIs(view, 8, 0.0f, 0.0f, 1.25f, 1.0f) && RowIs(view, 9, 0.0f, 0.0f, -0.5f, 0.0f),
            "from the view to the screen");

        // A centre that is not over the eye.
        GrassValues stepped2;
        stepped2.lampCentreStep = 32.0f;
        const GrassLampPlan aside = PlanGrassLamps({}, frame, stepped2, inputs, {});
        Bytes other(GRASS_LAMP_VIEW_BYTES);
        FillGrassLampView(frame, aside, other);
        Expect(RowIsNear(other, 5, -12.0f, 1502.0f, -10.0f, 1.0f), "a centre beside the eye");
    }

    // The rectangle.
    {
        const Bytes rectangle = Filled(GRASS_LAMP_RECTANGLE_BYTES, [&](std::span<std::byte> to) { return FillGrassLampRectangle(first, to); }, "the rectangle of the lamps");
        const auto number = [&](uint32_t vertex, uint32_t i) {
            float value = 0.0f;
            std::memcpy(&value, rectangle.data() + vertex * GRASS_LAMP_RECTANGLE_VERTEX_BYTES + i * 4, 4);
            return value;
        };
        bool right = true;
        float area = 0.0f;

        for (uint32_t vertex = 0; vertex < GRASS_LAMP_RECTANGLE_VERTICES; vertex++) {
            const float x = number(vertex, 0);
            const float y = number(vertex, 1);
            right = right && std::fabs(x) == 1.0f && std::fabs(y) == 1.0f && number(vertex, 2) == 0.0f && number(vertex, 3) == x * 320.0f && number(vertex, 4) == y * 320.0f
                && number(vertex, 5) == x * 0.5f + 0.5f && number(vertex, 6) == y * 0.5f + 0.5f;
        }

        for (uint32_t triangle = 0; triangle < 2; triangle++) {
            const uint32_t a = triangle * 3;
            area += std::fabs((number(a + 1, 0) - number(a, 0)) * (number(a + 2, 1) - number(a, 1)) - (number(a + 2, 0) - number(a, 0)) * (number(a + 1, 1) - number(a, 1))) / 2.0f;
        }

        Expect(right && area == 4.0f, "the rectangle covers the picture, and each corner knows its place in the square");
    }

    // The records of the two draws.
    {
        const GrassSlots slots = { 60, 61, 62 };
        const Bytes groundVertex = Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillGrassLampVertexRecord(first.draws[0], 0x2000, UNREAD, to); }, "the vertex record of the ground from above");
        Expect(AddressAt(groundVertex, 8) == 0x2000 && AddressAt(groundVertex, 0) == UNREAD, "the block of the ground from above");
        Bytes lampVertex(RECORD_BYTES);
        FillGrassLampVertexRecord(first.draws[1], 0x2000, UNREAD, lampVertex);
        Expect(AddressAt(lampVertex, 8) == UNREAD, "the vertex stage of the second draw reads no block");

        const Bytes lampPixel = Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillGrassLampPixelRecord(frame, slots, first.draws[1], 0x3000, 0x4000, UNREAD, to); }, "the pixel record of the lamps");
        Expect(AddressAt(lampPixel, 0) == 0x3000 && AddressAt(lampPixel, 8) == 0x4000 && AddressAt(lampPixel, 16) == UNREAD && ImageAt(lampPixel, 0) == 62 && ImageAt(lampPixel, 1) == 61
            && ImageAt(lampPixel, 2) == frame.black && SamplerAt(lampPixel, 0) == frame.nearestSampler && SamplerAt(lampPixel, 1) == frame.nearestSampler, "what the second draw reads");
        Bytes groundPixel(RECORD_BYTES);
        FillGrassLampPixelRecord(frame, slots, first.draws[0], 0x3000, 0x4000, UNREAD, groundPixel);
        Expect(AddressAt(groundPixel, 0) == UNREAD && ImageAt(groundPixel, 0) == frame.black && ImageAt(groundPixel, 1) == frame.black, "the pixel stage of the first draw reads nothing");
    }
}

// ---------------------------------------------------------------------------------------------------------------
// With a player's files
// ---------------------------------------------------------------------------------------------------------------

struct Wanted {
    ProgramName program;
    /// What it may read, as Reads::places has it; and what it must read.
    std::set<uint32_t> may;
    std::set<uint32_t> must;
    /// It reads the two lists of the lamps.
    bool lamps = false;
    const char* what = "";
};

bool SameName(std::string_view a, const std::string& b) {
    return std::ranges::equal(a, b, [](char x, char y) { return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y)); });
}

/// The registers a record names beside the unread block and the black picture, with every sampler.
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

uint32_t RunGrassChecks() {
    g_failures = 0;
    CheckPlanting();
    CheckSettings();
    CheckBlocks();
    CheckLamps();
    return g_failures;
}

uint32_t RunGrassFolderChecks(const std::filesystem::path& folder, const Validator& validator) {
    namespace fs = std::filesystem;

    g_failures = 0;

    const SceneFrame frame = SomeFrame();
    const GrassLampPlan lamps = SomeLamps(frame);
    const GrassSlots slots = { 60, 61, 62 };
    const GrassPixelBlocks pixelBlocks = { 0x2000, 0x3000, 0x4000, 0x5000, 0x6000, 0x7000, 0x8000, UNREAD };
    std::vector<Wanted> wanted;
    const auto with = [](std::set<uint32_t> a, const std::set<uint32_t>& b) { a.insert(b.begin(), b.end()); return a; };

    Bytes plantPixel(RECORD_BYTES);
    FillGrassPixelRecord(frame, slots, lamps, pixelBlocks, 77, plantPixel);
    Bytes plantVertex(RECORD_BYTES);
    FillGrassVertexRecord({ 0x2000, 0x3000, 0x4000, UNREAD }, plantVertex);

    // What the plants name and nothing here feeds: the shadows of clouds, block 0 with its three pictures, and two more maps
    // of shadows.
    const std::set<uint32_t> spare = { 0, 106, 107, 108, 109, 110 };
    const std::set<uint32_t> locations = { 300, 301, 302, 303, 304, 305, 306, 307, 308, 309 };

    for (const uint32_t entry : { 0u, 1u, 12u, 13u }) {
        std::set<uint32_t> must = { 3, 5, 8, 100, 101, 200, 201 };

        if (entry & 1) {
            must.insert({ 9, 105, 204 });
        }

        std::set<uint32_t> may = with(Named(plantPixel, frame.black), spare);

        if (!(entry & 1)) {
            // Without the shadow of the sun its block and its maps are not read at all.
            may.erase(9);
            may.erase(105);
            may.erase(106);
            may.erase(107);
        }

        wanted.push_back({ { "detaildoodad", entry, Stage::Pixel }, may, must, false, "a pixel program of the plants" });
    }

    wanted.push_back({ ChooseGrassPrograms({}, {}, {}).vertex, with(Named(plantVertex, 0), locations), { 1, 2, 4, 300, 301, 302, 304, 305, 307, 308, 309 }, false,
        "the vertex program of the plants" });

    Bytes groundVertex(RECORD_BYTES);
    FillGrassLampVertexRecord(lamps.draws[0], 0x2000, UNREAD, groundVertex);
    Bytes groundPixel(RECORD_BYTES);
    FillGrassLampPixelRecord(frame, slots, lamps.draws[0], 0x3000, 0x4000, UNREAD, groundPixel);
    Bytes lampVertex(RECORD_BYTES);
    FillGrassLampVertexRecord(lamps.draws[1], 0x2000, UNREAD, lampVertex);
    Bytes lampPixel(RECORD_BYTES);
    FillGrassLampPixelRecord(frame, slots, lamps.draws[1], 0x3000, 0x4000, UNREAD, lampPixel);

    wanted.push_back({ lamps.draws[0].programs.vertex, with(Named(groundVertex, 0), { 300, 301 }), { 1, 300, 301 }, false, "the vertex program of the ground from above" });
    wanted.push_back({ lamps.draws[0].programs.pixel, {}, {}, false, "the pixel program of the ground from above" });
    wanted.push_back({ lamps.draws[1].programs.vertex, { 300, 301, 302 }, { 300, 301, 302 }, false, "the vertex program of the lamps from above" });
    wanted.push_back({ lamps.draws[1].programs.pixel, Named(lampPixel, frame.black), { 0, 1, 100, 101, 200, 201 }, true, "the pixel program of the lamps from above" });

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

            const bool translated = Translate(program, {}, translation, &message) && translation.stage == one.program.stage;
            Expect(translated, "a program of the grass translates, for its stage");

            if (!translated) {
                printf("       %s %u: %s\n", name.c_str(), one.program.entry, message.c_str());
                continue;
            }

            Expect(!validator.Available() || validator.Validate(translation.spirv, message), "a program of the grass is valid once translated");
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

            Expect(one.lamps == (reads.bindings.count(GRASS_LAMPS_BINDING) && reads.bindings.count(GRASS_LAMP_CELLS_BINDING)), "the lists of the lamps are read by the second draw alone");
            capabilities.insert(reads.capabilities.begin(), reads.capabilities.end());
            checked++;
        }
    }

    for (const Wanted& one : wanted) {
        if (!found.count({ one.program.container, static_cast<uint32_t>(one.program.stage) * 100000 + one.program.entry })) {
            g_failures++;
            printf("wrong: grass: the folder has no %s file %.*s\n", StageName(one.program.stage), static_cast<int>(one.program.container.size()), one.program.container.data());
        }
    }

    Expect(checked == wanted.size() && wanted.size() == 9, "every program of the grass is checked");
    printf("grass programs of the folder: %u checked; capabilities:", checked);

    for (const uint32_t capability : capabilities) {
        printf(" %u", capability);
    }

    printf("\n");
    return g_failures;
}

} // namespace ModernProgramsTest
