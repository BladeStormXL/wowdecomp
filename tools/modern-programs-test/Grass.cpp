// The checks of the standing grass that need no graphics device: how the plants of a made list stand on the ground and are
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
#include <span>
#include <thread>
#include <vector>
#include <spirv/unified1/spirv.hpp11>
#include "engine/graphics/device/modern-programs/Container.h"
#include "engine/graphics/device/modern-programs/Grass.h"
#include "engine/graphics/device/modern-programs/ProgramList.h"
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

/// The doodads of the chunks made here: four models that are not in the order of their numbers, one that leans, one that
/// keeps its own colour.
constexpr std::array<GrassDoodad, 4> DOODADS = { { { 40, 0, 1.0f }, { 10, GRASS_OWN_COLOUR, 4.0f }, { 30, GRASS_LEANS_WITH_GROUND, 0.0f }, { 20, 0, 2.0f } } };
constexpr uint32_t LAWN_IN_A_DENSITY = 4;

/// A lawn: each density adds one plant of each doodad, all over the chunk.
std::vector<GrassPlant> Lawn(uint32_t density = GRASS_FULL_DENSITY) {
    std::vector<GrassPlant> plants;

    for (uint32_t i = 0; i < density * LAWN_IN_A_DENSITY; i++) {
        GrassPlant plant;
        plant.density = static_cast<uint8_t>(i / LAWN_IN_A_DENSITY);
        plant.row = static_cast<uint8_t>(i * 5 % GRASS_CELLS);
        plant.column = static_cast<uint8_t>(i / GRASS_CELLS % GRASS_CELLS);
        plant.doodad = static_cast<uint8_t>(i % DOODADS.size());
        plant.down = static_cast<float>(i * 7 % 32) / 32.0f * GRASS_CELL_SIDE;
        plant.across = static_cast<float>(i * 11 % 64) / 64.0f * GRASS_CELL_SIDE;
        plant.turn = static_cast<float>(i % 100) / 100.0f * 2.0f * PI;
        plant.size = 0.5f + static_cast<float>(i % 4) * 0.25f;
        plants.push_back(plant);
    }

    return plants;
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
        this->chunk.doodads = DOODADS;
    }

    MadeChunk(const MadeChunk&) = delete;
    MadeChunk& operator=(const MadeChunk&) = delete;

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

Planted Plant(const GrassChunk& chunk, std::span<const GrassPlant> list, const GrassPlanting& planting = {}) {
    Planted planted;
    planted.plants.resize(list.size());
    planted.runs.resize(GRASS_MAX_RUNS);
    planted.whole = PlantGrass(chunk, list, planting, planted.plants, planted.runs, planted.counts);
    planted.plants.resize(planted.whole ? planted.counts.plants : 0);
    planted.runs.resize(planted.whole ? planted.counts.runs : 0);
    return planted;
}

bool SameBytes(std::span<const GrassInstance> a, std::span<const GrassInstance> b) {
    return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size_bytes()) == 0);
}

/// The plants of a model, none for a model without a run.
std::span<const GrassInstance> PlantsOf(const Planted& planted, uint32_t model) {
    const auto found = std::ranges::find_if(planted.runs, [&](const GrassRun& run) { return run.model == model; });
    return found == planted.runs.end() ? std::span<const GrassInstance>() : std::span(planted.plants).subspan(found->first, found->count);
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
    const std::vector<GrassPlant> lawn = Lawn();
    MadeChunk made;
    GrassPlanting counted;
    counted.phaseStart = 77;
    const Planted planted = Plant(made.chunk, lawn, counted);

    // The runs: by model, joined, and each in the order of the list.
    {
        Expect(planted.whole && planted.plants.size() == lawn.size() && planted.runs.size() == DOODADS.size(), "every plant of the list is planted");
        uint32_t next = 0;
        bool joined = planted.runs.size() == DOODADS.size();

        for (uint32_t i = 0; joined && i < DOODADS.size(); i++) {
            joined = planted.runs[i].model == (i + 1) * 10 && planted.runs[i].first == next && planted.runs[i].count == lawn.size() / DOODADS.size();
            next += planted.runs[i].count;
        }

        Expect(joined, "the runs are in the order of their models and follow each other");

        bool placed = true;
        bool sized = true;
        bool upright = true;

        for (uint32_t i = 0; i < lawn.size(); i++) {
            const GrassDoodad& doodad = DOODADS[lawn[i].doodad];
            const GrassInstance& plant = PlantsOf(planted, doodad.model)[i / DOODADS.size()];
            placed = placed && Close(plant.place[0], -static_cast<float>(lawn[i].row) * GRASS_CELL_SIDE - lawn[i].down, 5.0e-4f)
                && Close(plant.place[1], -static_cast<float>(lawn[i].column) * GRASS_CELL_SIDE - lawn[i].across, 5.0e-4f) && plant.place[2] == 0.0f;
            sized = sized && Close(static_cast<float>(plant.size) / 255.0f * 2.0f, lawn[i].size, 0.005f) && plant.push == static_cast<uint8_t>(doodad.push / 4.0f * 255.0f + 0.5f)
                && plant.colour == std::array<uint8_t, 4>{ 127, 127, 127, 255 } && plant.phase == static_cast<uint8_t>(((GrassChunkPhase(517, 498) + 77 + i + 1) * 2654435761u) >> 24);
            // On flat ground every plant turns about the vertical, as far as it was told: what points along x does no more.
            const Three up = Turned(plant, { 0.0f, 0.0f, 1.0f });
            const Three along = Turned(plant, { 1.0f, 0.0f, 0.0f });
            upright = upright && up.z > 0.99f && Close(along.x, std::cos(lawn[i].turn), 0.04f) && Close(along.y, std::sin(lawn[i].turn), 0.04f);
        }

        Expect(placed, "a plant stands in its cell, where the list has it");
        Expect(sized, "the size, the push, the colour and the phase of a plant are its own");
        Expect(upright, "a plant is turned by its turn");
        Expect(GrassChunkPhase(7, 3) != GrassChunkPhase(8, 3) && GrassChunkPhase(7, 3) != GrassChunkPhase(3, 7), "each chunk has its own start of the phases");
    }

    // What a lower density draws: the start of each run.
    {
        const auto drawn = [](const Planted& of, const GrassPlanting& planting, uint32_t density) {
            uint32_t sum = 0;

            for (const GrassRun& run : of.runs) {
                sum += GrassCount(run, planting, density);
            }

            return sum;
        };
        Expect(drawn(planted, {}, 128) == 128 * LAWN_IN_A_DENSITY && drawn(planted, {}, 47) == 32 * LAWN_IN_A_DENSITY && drawn(planted, {}, 15) == 0 && drawn(planted, {}, 4000) == lawn.size(),
            "what a lower density draws");

        GrassPlanting low;
        low.density = 64;
        const Planted thin = Plant(made.chunk, Lawn(64), low);
        Expect(thin.plants.size() == 64 * LAWN_IN_A_DENSITY && drawn(thin, low, 16) == 16 * LAWN_IN_A_DENSITY, "a chunk planted with a lower density");

        // A density past the planted one, then one that falls: both are the last.
        std::vector<GrassPlant> odd = Lawn(1);
        odd[1].density = 200;
        const Planted held = Plant(made.chunk, odd, low);
        Expect(drawn(held, low, 60) == 1 && drawn(held, low, 64) == odd.size(), "densities out of their order are held");

        // The sun of a plant is its alpha, and nothing else of it.
        std::vector<GrassPlant> shaded = Lawn(1);
        shaded[0].sun = 0.0f;
        shaded[1].sun = 0.5f;
        shaded[2].sun = std::numeric_limits<float>::quiet_NaN();
        shaded[3].sun = 7.0f;
        Planted shade = Plant(made.chunk, shaded);
        Expect(PlantsOf(shade, 40)[0].colour[3] == 0 && PlantsOf(shade, 10)[0].colour[3] == 128 && PlantsOf(shade, 30)[0].colour[3] == 0 && PlantsOf(shade, 20)[0].colour[3] == 255,
            "the sun of a plant is the alpha of its colour");

        for (GrassInstance& plant : shade.plants) {
            plant.colour[3] = 255;
        }

        Expect(SameBytes(shade.plants, Plant(made.chunk, Lawn(1)).plants), "the sun of a plant changes nothing else of it");

        low.density = 0;
        Expect(Plant(made.chunk, lawn, low).whole && Plant(made.chunk, lawn, low).plants.empty(), "a density of 0 plants nothing");
    }

    // The same bytes from several threads at once.
    {
        std::array<Planted, 4> others;
        std::vector<std::thread> threads;

        for (Planted& other : others) {
            threads.emplace_back([&] { other = Plant(made.chunk, lawn, counted); });
        }

        for (std::thread& thread : threads) {
            thread.join();
        }

        Expect(std::ranges::all_of(others, [&](const Planted& other) { return SameBytes(planted.plants, other.plants); }), "several threads plant the same chunk alike");
    }

    // A model that is not there leaves the other plants as they are, and so does what is not in the chunk.
    {
        std::array<GrassDoodad, 4> doodads = DOODADS;
        doodads[2].model = GRASS_NO_MODEL;
        MadeChunk without;
        without.chunk.doodads = doodads;
        const Planted fewer = Plant(without.chunk, lawn, counted);
        Expect(fewer.runs.size() == 3 && SameBytes(PlantsOf(fewer, 10), PlantsOf(planted, 10)) && SameBytes(PlantsOf(fewer, 40), PlantsOf(planted, 40)), "a model that is missing");

        std::vector<GrassPlant> astray = lawn;
        astray[0].row = GRASS_CELLS;
        astray[4].column = GRASS_CELLS;
        astray[8].doodad = 200;
        astray[12].down = std::numeric_limits<float>::quiet_NaN();
        astray[16].across = -1.0f;
        const Planted rest = Plant(made.chunk, astray, counted);
        Expect(rest.plants.size() == lawn.size() - 5 && SameBytes(PlantsOf(rest, 10), PlantsOf(planted, 10)), "a plant that is in no cell or of no doodad is left out");

        // The middle of a cell is under all its plants, and under no other.
        for (const float height : { std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity() }) {
            MadeChunk broken;
            broken.heights[2 * 17 + 9 + 3] = height;
            const Planted around = Plant(broken.chunk, lawn, counted);
            const size_t gone = static_cast<size_t>(std::ranges::count_if(lawn, [](const GrassPlant& plant) { return plant.row == 2 && plant.column == 3; }));
            Expect(gone != 0 && around.plants.size() == lawn.size() - gone && std::ranges::all_of(around.plants, [](const GrassInstance& plant) { return plant.place[2] == 0.0f; }),
                "no plant on ground without a height");

            // A corner of four cells is under two triangles of each.
            MadeChunk torn;
            torn.heights[2 * 17 + 3] = height;
            const Planted beside = Plant(torn.chunk, lawn, counted);
            const size_t lost = static_cast<size_t>(std::ranges::count_if(lawn, [](const GrassPlant& plant) {
                const bool isNear = plant.across + plant.down <= GRASS_CELL_SIDE;
                const bool isAcross = plant.across > plant.down;
                return (plant.row == 2 && plant.column == 3 && isNear) || (plant.row == 2 && plant.column == 2 && isAcross) || (plant.row == 1 && plant.column == 3 && !isAcross)
                    || (plant.row == 1 && plant.column == 2 && !isNear);
            }));
            Expect(lost != 0 && beside.plants.size() == lawn.size() - lost && std::ranges::all_of(beside.plants, [](const GrassInstance& plant) { return plant.place[2] == 0.0f; }),
                "no plant on a triangle with a corner without a height");
        }

        astray = Lawn(1);
        astray[0].size = std::numeric_limits<float>::quiet_NaN();
        const Planted unsized = Plant(made.chunk, astray);
        Expect(unsized.plants.size() == astray.size() && PlantsOf(unsized, 40)[0].size == 0, "a size that is no number is 0");
        Expect(Plant(made.chunk, {}).whole && Plant(made.chunk, {}).runs.empty(), "an empty list");

        without.chunk.heights = std::span<const float>(without.heights).first(GRASS_CHUNK_VERTICES - 1);
        Expect(Plant(without.chunk, lawn).whole && Plant(without.chunk, lawn).plants.empty() && GrassGroundNormal(without.chunk, 0, 0, 1.0f, 1.0f).z == 0.0f, "a chunk without all its heights has no plant");
    }

    // Not enough room: nothing written, and what is needed is told.
    {
        std::vector<GrassInstance> few(lawn.size() - 1);
        std::vector<GrassRun> runs(GRASS_MAX_RUNS);
        GrassPlanted needed;
        few[0].phase = 0xA5;
        Expect(!PlantGrass(made.chunk, lawn, {}, few, runs, needed) && needed.plants == lawn.size() && needed.runs == 4 && few[0].phase == 0xA5 && few[0].size == 0 && runs[0].count == 0,
            "too little room for the plants");
        std::vector<GrassInstance> room(lawn.size());
        Expect(!PlantGrass(made.chunk, lawn, {}, room, std::span(runs).first(3), needed) && needed.runs == 4 && runs[0].count == 0, "too little room for the runs");
    }

    // The colour of the ground under a plant: red grows with the rows.
    {
        MadeChunk coloured;

        for (uint32_t i = 0; i < GRASS_CHUNK_VERTICES; i++) {
            const uint32_t half = i % 17 >= 9 ? 15 : 0;
            coloured.colours.push_back({ static_cast<uint8_t>(i / 17 * 30 + half), 20, 30 });
        }

        coloured.chunk.colours = coloured.colours;
        const Planted graded = Plant(coloured.chunk, lawn);
        const bool follows = std::ranges::all_of(PlantsOf(graded, 40), [](const GrassInstance& plant) {
            return Close(static_cast<float>(plant.colour[0]), -plant.place[0] / GRASS_CELL_SIDE * 30.0f, 0.6f) && plant.colour[1] == 20 && plant.colour[2] == 30;
        });
        Expect(follows, "the colour is that of the triangle under the plant");
        Expect(PlantsOf(graded, 10)[7].colour == std::array<uint8_t, 4>{ 127, 127, 127, 255 }, "a doodad with its own colour does not take the ground's");
    }

    // Slopes: the plant stands on the ground, its normal is the ground's, and one that leans is turned to it.
    {
        MadeChunk hill;
        hill.Slope(0.3f, -0.5f);
        const float length = std::sqrt(0.3f * 0.3f + 0.5f * 0.5f + 1.0f);
        const Three normal = { -0.3f / length, 0.5f / length, 1.0f / length };
        const Planted onHill = Plant(hill.chunk, lawn);
        bool onGround = onHill.plants.size() == lawn.size();
        bool normals = true;

        for (const GrassInstance& plant : onHill.plants) {
            onGround = onGround && Close(plant.place[2], plant.place[0] * 0.3f + plant.place[1] * -0.5f, 0.001f);
            const Three read = FromBytes(plant.normal);
            normals = normals && Close(read.x, normal.x, 0.01f) && Close(read.y, normal.y, 0.01f) && Close(read.z, normal.z, 0.01f);
        }

        const bool stands = std::ranges::all_of(PlantsOf(onHill, 40), [](const GrassInstance& plant) { return Turned(plant, { 0.0f, 0.0f, 1.0f }).z > 0.99f; });
        const bool leans = std::ranges::all_of(PlantsOf(onHill, 30), [&](const GrassInstance& plant) {
            const Three lean = Turned(plant, { 0.0f, 0.0f, 1.0f });
            return Close(lean.x, normal.x, 0.04f) && Close(lean.y, normal.y, 0.04f) && Close(lean.z, normal.z, 0.04f);
        });
        const Vector3 told = GrassGroundNormal(hill.chunk, 3, 5, 1.0f, 2.0f);
        Expect(onGround, "a plant on a slope stands on the ground");
        Expect(normals && Close(told.x, normal.x, 0.001f) && Close(told.y, normal.y, 0.001f), "the normal of a plant is that of the ground under it");
        Expect(stands, "on a slope a plant that does not lean stays upright");
        Expect(leans, "a plant that leans is turned to the normal of the ground");
        Expect(GrassGroundNormal(hill.chunk, GRASS_CELLS, 0, 1.0f, 1.0f).z == 0.0f, "a cell that is not there has no normal");
    }
}

// ---------------------------------------------------------------------------------------------------------------
// The settings and the programs
// ---------------------------------------------------------------------------------------------------------------

void CheckSettings() {
    GrassSettings settings;
    Expect(HasGrass(settings) && GrassFadeStart(settings) == 280.0f && GrassFadeEnd(settings) == 320.0f, "the defaults");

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
    Expect(GrassFadeStart(raid) == 200.0f, "a fade that does not start before the end starts at the end");
    raid.groundEffectFade = 70.0f;
    Expect(GrassFadeStart(raid) == 70.0f, "the fade starts where it is set");
    raid.groundEffectFade = -1.0f;
    Expect(GrassFadeStart(raid) == 0.0f, "a fade under 0 starts at the eye");
    raid.groundEffectFade = std::numeric_limits<float>::quiet_NaN();
    Expect(GrassFadeStart(raid) == 200.0f, "a fade that is no number");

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
        Expect(RowIsNear(fade, 0, -1.0f / 40.0f, 8.0f, 0.0f, 0.0f), "the fade of the defaults");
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
        const Bytes surface = Filled(GRASS_SURFACE_BYTES, [&](std::span<std::byte> to) { return FillGrassSurface({}, to); }, "the surface");
        Expect(RowsAreZero(surface, 0, 0), "no baked shadow and no switch");
        Bytes held(GRASS_SURFACE_BYTES);
        FillGrassSurface({ false, false, true }, held);
        Expect(RowIs(held, 0, 0.0f, 0.0f, 1.0f, 0.0f), "the plants held under the sun they are given");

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

/// The lists of the lamps at the places the colours read them: the program is the same but for the two numbers, and is
/// refused where its cells would come to the records of the vertex stage.
void CheckLampsElsewhere(const Wanted& one, std::span<const std::byte> program, const Translation& usual, const Validator& validator) {
    TranslateOptions options;
    Translation moved;
    std::string message;
    OptionsOf({ RecordForm::NumberedByDraw, false, 22 }, one.program, options);
    Expect(Translate(program, options, moved, &message) && (!validator.Available() || validator.Validate(moved.spirv, message)), "a program of the grass translates with the lamps elsewhere, and is valid");

    bool same = moved.spirv.size() == usual.spirv.size();
    std::set<uint32_t> places;

    for (size_t i = 0; same && i < usual.spirv.size(); i++) {
        if (moved.spirv[i] != usual.spirv[i]) {
            same = i >= 3 && usual.spirv[i - 1] == static_cast<uint32_t>(spv::Decoration::Binding) && moved.spirv[i] == usual.spirv[i] + (22 - GRASS_LAMPS_BINDING);
            places.insert(moved.spirv[i]);
        }
    }

    Expect(same && places == (one.lamps ? std::set<uint32_t>{ 22, 23 } : std::set<uint32_t>()), "with the lamps elsewhere only the places of the two lists change");

    if (one.lamps) {
        OptionsOf({ RecordForm::NumberedByDraw, false, VERTEX_RECORDS_BINDING - 1 }, one.program, options);
        Expect(!Translate(program, options, moved, &message) && moved.spirv.empty(), "no list of the lamps at the records of the vertex stage");
        options.buffersFirstBinding = BUFFERS_FIRST_BINDING - 1;
        Expect(!Translate(program, options, moved, &message) && moved.spirv.empty(), "no buffer at the records of the pixel stage");
    }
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
            CheckLampsElsewhere(one, program, translation, validator);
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
