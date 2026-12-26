#include "engine/graphics/device/modern-programs/Grass.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numbers>
#include "engine/graphics/device/modern-programs/SceneBlocks.h"

// The same chunk must give the same bytes from every build: no product is fused with a sum here. The sines and cosines
// of the turn of a plant come from the C library, which may choose its code by processor: the last bit of the axis and
// of the angle of a plant, a byte each, may differ from a machine to another. Places, normals, sizes, colours and phases
// use sums, products, quotients and square roots alone, and do not.
#pragma STDC FP_CONTRACT OFF

namespace ModernPrograms {

namespace {

// ---------------------------------------------------------------------------------------------------------------
// The files of the programs
// ---------------------------------------------------------------------------------------------------------------

constexpr std::string_view PLANT_CONTAINER = "detaildoodad";
constexpr std::string_view LAMP_GROUND_CONTAINER = "terrainlightmapprepass";
constexpr std::string_view LAMP_CONTAINER = "TerrainLightMap";

/// The bits of the entry of the pixel program of a plant.
constexpr uint32_t PLANT_SUN_SHADOW = 1;
constexpr uint32_t PLANT_DEPTH_TARGET = 12;

// ---------------------------------------------------------------------------------------------------------------
// The blocks and the registers
// ---------------------------------------------------------------------------------------------------------------

/// Vertex stage, register 1.
struct PlacesBlock {
    /// From the chunk to the view: the image of its three axes, then of its corner.
    Row toView[4];
    /// x: multiplies the size of every plant.
    Row scale;
    /// x and y: the middle of the square of the lamps, from the chunk; z: 1 / its side.
    Row lampSquare;
    /// x: the time of the wind; y: its strength; z: how strongly the plants are pushed aside; w: from how far.
    Row windAndPush;
    /// Who pushes, from the chunk.
    Row pusher;
};

static_assert(sizeof(PlacesBlock) == GRASS_PLACES_BYTES);

/// Vertex stage, register 2.
struct FadeBlock {
    /// What is drawn of a plant is its distance times x, plus y, held between 0 and 1.
    Row fade;
};

static_assert(sizeof(FadeBlock) == GRASS_FADE_BYTES);

/// Pixel stage, register 1.
struct SurfaceRows {
    /// z not 0: what the sun gives is held under the alpha of the plant's colour. w not 0: the sun gives all it has, and its
    /// shadow takes up to three tenths off the whole colour instead.
    Row shadow;
};

static_assert(sizeof(SurfaceRows) == GRASS_SURFACE_BYTES);

/// Pixel stage, register 3.
struct FogChoiceRows {
    /// x: the number of the first fog to mix.
    Row first;
    /// w not 0: the fog grid is read.
    Row grid;
    Row unread;
    /// x: the number of the second fog; w: how many are mixed.
    Row othersAndCount;
    Row last;
};

static_assert(sizeof(FogChoiceRows) == GRASS_FOG_CHOICE_BYTES);

/// Vertex stage of the first step of the lamps, register 1.
struct LampGroundBlock {
    /// From a vertex to the view from above: across, up the picture, and down from the plane.
    Row toAbove[3];
    Row unread;
    /// From there to the square.
    Row toSquare[4];
};

static_assert(sizeof(LampGroundBlock) == GRASS_LAMP_GROUND_BYTES);

/// Pixel stage of the second step of the lamps, register 0.
struct LampViewBlock {
    Row unread[2];
    /// From the view from above to the view of the frame: the image of its three axes, then of its origin.
    Row toView[4];
    /// From the view of the frame to the screen.
    Row toClip[4];
};

static_assert(sizeof(LampViewBlock) == GRASS_LAMP_VIEW_BYTES);

struct RectangleVertex {
    float place[3];
    float square[2];
    float texel[2];
};

static_assert(sizeof(RectangleVertex) == GRASS_LAMP_RECTANGLE_VERTEX_BYTES);

constexpr uint32_t VERTEX_PLACES_REGISTER = 1;
constexpr uint32_t VERTEX_FADE_REGISTER = 2;
constexpr uint32_t PIXEL_PLANT_SURFACE_REGISTER = 1;
constexpr uint32_t PIXEL_FOG_CHOICE_REGISTER = 3;
constexpr uint32_t PLANT_IMAGE = 0;
constexpr uint32_t PLANT_LAMPS_IMAGE = 1;
constexpr uint32_t PLANT_SHADOW_MAPS_IMAGE = 5;
constexpr uint32_t PLANT_SAMPLER = 0;
constexpr uint32_t PLANT_LAMPS_SAMPLER = 1;
constexpr uint32_t PLANT_SHADOW_SAMPLER = 4;
constexpr uint32_t PLANT_GRID_SAMPLER = 13;

constexpr uint32_t LAMP_GROUND_REGISTER = 1;
constexpr uint32_t LAMP_VIEW_REGISTER = 0;
constexpr uint32_t LAMP_CELLS_REGISTER = 1;
constexpr uint32_t LAMP_NORMALS_IMAGE = 0;
constexpr uint32_t LAMP_DEPTH_IMAGE = 1;

/// Where nobody pushes from: far from every chunk.
constexpr float NOBODY = 1.0e5f;
/// The two sways of a plant turn once in 2 pi and in 2 pi / 1.2 of the time: both are back after this long.
constexpr double SWAY_TURN = 10.0 * std::numbers::pi;

bool Finite(const Vector3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

// ---------------------------------------------------------------------------------------------------------------
// The ground under a plant
// ---------------------------------------------------------------------------------------------------------------

constexpr uint8_t NO_RUN = 0xFF;
constexpr float PI = 3.14159265f;

uint32_t Corner(uint32_t row, uint32_t column) {
    return row * 17 + column;
}

uint32_t Middle(uint32_t row, uint32_t column) {
    return row * 17 + 9 + column;
}

Vector3 Unit(float x, float y, float z) {
    const float length = std::sqrt(x * x + y * y + z * z);
    return { x / length, y / length, z / length };
}

/// A share as a byte; 0 for one that is no number, which a row of a table may bring.
uint8_t Byte(float share) {
    return std::isfinite(share) ? static_cast<uint8_t>(std::clamp(share, 0.0f, 1.0f) * 255.0f + 0.5f) : 0;
}

/// The triangle of ground under a place of a cell.
struct Under {
    /// Its three vertices and the share of the place each has.
    uint32_t middle = 0;
    uint32_t first = 0;
    uint32_t second = 0;
    float middleShare = 0.0f;
    float firstShare = 0.0f;
    float secondShare = 0.0f;
    Vector3 normal;
};

bool HasGround(const GrassChunk& chunk) {
    return chunk.heights.size() >= GRASS_CHUNK_VERTICES;
}

/// Of a chunk that HasGround and a cell that is there: the triangle is of the middle of the cell and two of its corners.
Under GroundUnder(const GrassChunk& chunk, uint32_t row, uint32_t column, float down, float across) {
    constexpr float CELL = GRASS_CELL_SIDE;
    constexpr float HALF = CELL / 2.0f;
    // The corners of a cell, round it from the one the cell is named by. The triangle of a side has the corner of its number
    // and the next one: side 0 is on the row of the cell, 1 on the next column, 2 on the next row, 3 on its column.
    constexpr float ACROSS[4] = { 0.0f, CELL, CELL, 0.0f };
    constexpr float DOWN[4] = { 0.0f, 0.0f, CELL, CELL };
    const uint32_t corners[4] = { Corner(row, column), Corner(row, column + 1), Corner(row + 1, column + 1), Corner(row + 1, column) };

    // The two diagonals of the cell part the four.
    const bool isNear = across + down <= CELL;
    const uint32_t a = across > down ? (isNear ? 0 : 1) : (isNear ? 3 : 2);
    const uint32_t b = (a + 1) % 4;

    Under under;
    under.middle = Middle(row, column);
    under.first = corners[a];
    under.second = corners[b];

    const float riseA = chunk.heights[under.first] - chunk.heights[under.middle];
    const float riseB = chunk.heights[under.second] - chunk.heights[under.middle];
    const float ax = ACROSS[a] - HALF;
    const float ay = DOWN[a] - HALF;
    const float bx = ACROSS[b] - HALF;
    const float by = DOWN[b] - HALF;
    const float area = ax * by - bx * ay;
    const float x = across - HALF;
    const float y = down - HALF;

    under.firstShare = (x * by - bx * y) / area;
    under.secondShare = (ax * y - x * ay) / area;
    under.middleShare = 1.0f - under.firstShare - under.secondShare;

    // The slope across the columns, where the world's y falls, and down the rows, where its x falls.
    const float slopeAcross = (riseA * by - riseB * ay) / area;
    const float slopeDown = (ax * riseB - bx * riseA) / area;
    under.normal = Unit(slopeDown, slopeAcross, 1.0f);
    return under;
}

/// A plant as the card reads it.
///
/// @param rank  among the plants of the list, from 1
GrassInstance MakeInstance(const GrassChunk& chunk, const GrassPlanting& planting, const GrassPlant& set, const GrassDoodad& doodad, uint32_t rank) {
    const Under under = GroundUnder(chunk, set.row, set.column, set.down, set.across);
    GrassInstance plant;

    // On the numbers a world place can hold, then from the corner: a caller that draws from world places and one that
    // draws from the chunk get the same plant.
    const float x = chunk.corner.x - static_cast<float>(set.row) * GRASS_CELL_SIDE - set.down;
    const float y = chunk.corner.y - static_cast<float>(set.column) * GRASS_CELL_SIDE - set.across;
    const float z = chunk.corner.z + chunk.heights[under.middle] * under.middleShare + chunk.heights[under.first] * under.firstShare
        + chunk.heights[under.second] * under.secondShare;
    plant.place = { x - chunk.corner.x, y - chunk.corner.y, z - chunk.corner.z };

    plant.normal = { Byte(under.normal.x * 0.5f + 0.5f), Byte(under.normal.y * 0.5f + 0.5f), Byte(under.normal.z * 0.5f + 0.5f) };
    plant.push = Byte(doodad.push / 4.0f);

    for (uint32_t i = 0; i < 3; i++) {
        if ((doodad.flags & GRASS_OWN_COLOUR) != 0 || chunk.colours.size() < GRASS_CHUNK_VERTICES) {
            plant.colour[i] = 127;
        } else {
            const float colour = static_cast<float>(chunk.colours[under.middle][i]) * under.middleShare + static_cast<float>(chunk.colours[under.first][i]) * under.firstShare
                + static_cast<float>(chunk.colours[under.second][i]) * under.secondShare + 0.5f;
            plant.colour[i] = static_cast<uint8_t>(std::clamp(colour, 0.0f, 255.0f));
        }
    }

    plant.colour[3] = Byte(set.sun);

    // The turn as a quaternion: about the vertical first.
    float w = std::cos(set.turn / 2.0f);
    float v[3] = { 0.0f, 0.0f, std::sin(set.turn / 2.0f) };

    if ((doodad.flags & GRASS_LEANS_WITH_GROUND) != 0) {
        // Then from the vertical to the normal of the ground, about the level line.
        const Vector3 line = Unit(-under.normal.y, under.normal.x, 1.0e-9f);
        const float half = std::acos(std::clamp(under.normal.z, -1.0f, 1.0f)) / 2.0f;
        const float sine = std::sin(half);
        const float cosine = std::cos(half);
        const float l[3] = { line.x * sine, line.y * sine, 0.0f };
        const float w2 = cosine * w - l[2] * v[2];
        const float x2 = cosine * v[0] + l[0] * w + l[1] * v[2] - l[2] * v[1];
        const float y2 = cosine * v[1] + l[1] * w + l[2] * v[0] - l[0] * v[2];
        const float z2 = cosine * v[2] + l[2] * w + l[0] * v[1] - l[1] * v[0];
        w = w2;
        v[0] = x2;
        v[1] = y2;
        v[2] = z2;
    }

    // The card takes an axis and an angle.
    const float length = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    const bool turned = length > 1.0e-6f;
    const float scale = turned ? 1.0f / length : 1.0f;

    if (!turned) {
        v[2] = 1.0f;
        w = 1.0f;
    }

    plant.axis = { Byte(v[0] * scale * 0.5f + 0.5f), Byte(v[1] * scale * 0.5f + 0.5f), Byte(v[2] * scale * 0.5f + 0.5f) };
    plant.angle = Byte(std::atan2(length, w) / PI);
    plant.size = Byte(set.size / 2.0f);
    plant.phase = static_cast<uint8_t>(((GrassChunkPhase(chunk.column, chunk.row) + planting.phaseStart + rank) * 2654435761u) >> 24);
    return plant;
}

uint32_t PlantedDensity(const GrassPlanting& planting) {
    return std::min(planting.density, GRASS_FULL_DENSITY);
}

uint32_t LampPictureSize(const GrassSettings& settings) {
    return std::clamp(settings.lampPictureSize, SMALLEST_GRASS_LAMP_PICTURE, LARGEST_GRASS_LAMP_PICTURE);
}

bool HasLampPicture(const GrassSettings& settings) {
    return HasGrass(settings) && settings.lamps;
}

} // namespace

// ---------------------------------------------------------------------------------------------------------------
// The settings
// ---------------------------------------------------------------------------------------------------------------

bool HasGrass(const GrassSettings& settings) {
    // Under one step of the density no run draws a plant: that is off, for the pictures of the lamps as well.
    return settings.groundEffectDensity >= GRASS_DENSITY_STEP && settings.groundEffectDist > 0.0f && std::isfinite(settings.groundEffectDist);
}

float GrassFadeEnd(const GrassSettings& settings) {
    return HasGrass(settings) ? settings.groundEffectDist : 0.0f;
}

float GrassFadeStart(const GrassSettings& settings) {
    const float end = GrassFadeEnd(settings);
    return std::isfinite(settings.groundEffectFade) ? std::clamp(settings.groundEffectFade, 0.0f, end) : end;
}

uint32_t GrassDensityAt(const GrassSettings& settings, float distance) {
    if (!HasGrass(settings) || !(distance < settings.groundEffectDist)) {
        return 0;
    }

    // Both ends on whole steps: a run only knows its counts by step.
    const uint32_t near = std::min(settings.groundEffectDensity, GRASS_FULL_DENSITY) / GRASS_DENSITY_STEP * GRASS_DENSITY_STEP;
    const uint32_t far = settings.farDensity / GRASS_DENSITY_STEP * GRASS_DENSITY_STEP;
    const float from = std::clamp(settings.thinFrom, 0.0f, 1.0f) * settings.groundEffectDist;

    if (settings.farDensity >= near || !(distance > from)) {
        return near;
    }

    // A straight line between them, brought to the nearest step: the chunk changes by a whole step at once.
    const float share = (distance - from) / (settings.groundEffectDist - from);
    const float density = static_cast<float>(near) - (static_cast<float>(near) - static_cast<float>(far)) * share;
    const uint32_t steps = static_cast<uint32_t>(std::lround(density / static_cast<float>(GRASS_DENSITY_STEP)));
    return std::clamp(steps * GRASS_DENSITY_STEP, far, near);
}

// ---------------------------------------------------------------------------------------------------------------
// The planting
// ---------------------------------------------------------------------------------------------------------------

uint32_t GrassChunkPhase(uint32_t column, uint32_t row) {
    return column * 0x9E3779B1u ^ row * 0x85EBCA6Bu;
}

uint32_t GrassCount(const GrassRun& run, const GrassPlanting& planting, uint32_t density) {
    const uint32_t planted = PlantedDensity(planting);

    if (planted == 0 || density >= planted) {
        return planted == 0 ? 0 : run.count;
    }

    const uint32_t parts = static_cast<uint32_t>(static_cast<uint64_t>(density) * GRASS_DENSITY_STEPS / planted);
    return parts == 0 ? 0 : run.upTo[parts - 1];
}

Vector3 GrassGroundNormal(const GrassChunk& chunk, uint32_t row, uint32_t column, float down, float across) {
    return HasGround(chunk) && row < GRASS_CELLS && column < GRASS_CELLS ? GroundUnder(chunk, row, column, down, across).normal : Vector3();
}

bool PlantGrass(const GrassChunk& chunk, std::span<const GrassPlant> list, const GrassPlanting& planting, std::span<GrassInstance> plants, std::span<GrassRun> runs,
    GrassPlanted& planted) {
    planted = {};

    const uint32_t density = PlantedDensity(planting);

    if (!HasGround(chunk) || density == 0) {
        return true;
    }

    // The models of the chunk, in the order of their numbers, and the run of each doodad.
    const std::span<const GrassDoodad> doodads = chunk.doodads.first(std::min<size_t>(chunk.doodads.size(), GRASS_MAX_RUNS));
    std::array<uint32_t, GRASS_MAX_RUNS> models;
    uint32_t modelCount = 0;

    for (const GrassDoodad& doodad : doodads) {
        if (doodad.model != GRASS_NO_MODEL && std::find(models.begin(), models.begin() + modelCount, doodad.model) == models.begin() + modelCount) {
            models[modelCount++] = doodad.model;
        }
    }

    std::sort(models.begin(), models.begin() + modelCount);

    std::array<uint8_t, GRASS_MAX_RUNS> runOf;
    runOf.fill(NO_RUN);

    for (size_t i = 0; i < doodads.size(); i++) {
        if (doodads[i].model != GRASS_NO_MODEL) {
            runOf[i] = static_cast<uint8_t>(std::find(models.begin(), models.begin() + modelCount, doodads[i].model) - models.begin());
        }
    }

    const auto runOfPlant = [&](const GrassPlant& plant) {
        const bool inCell = plant.row < GRASS_CELLS && plant.column < GRASS_CELLS && plant.down >= 0.0f && plant.down <= GRASS_CELL_SIDE && plant.across >= 0.0f
            && plant.across <= GRASS_CELL_SIDE;

        if (!inCell || plant.doodad >= doodads.size()) {
            return NO_RUN;
        }

        const Under under = GroundUnder(chunk, plant.row, plant.column, plant.down, plant.across);
        const bool stands = std::isfinite(chunk.heights[under.middle]) && std::isfinite(chunk.heights[under.first]) && std::isfinite(chunk.heights[under.second]);
        return stands ? runOf[plant.doodad] : NO_RUN;
    };

    // First the counts of each run, by part of the density.
    std::array<GrassRun, GRASS_MAX_RUNS> found;
    uint32_t above = 0;

    for (const GrassPlant& plant : list) {
        const uint8_t run = runOfPlant(plant);
        above = std::clamp<uint32_t>(plant.density, above, density - 1);

        if (run != NO_RUN) {
            found[run].count++;
            found[run].upTo[above * GRASS_DENSITY_STEPS / density]++;
        }
    }

    uint32_t first = 0;
    uint32_t runCount = 0;
    std::array<uint8_t, GRASS_MAX_RUNS> written;
    std::array<uint32_t, GRASS_MAX_RUNS> next;

    for (uint32_t i = 0; i < modelCount; i++) {
        written[i] = NO_RUN;

        if (found[i].count == 0) {
            continue;
        }

        found[i].model = models[i];
        found[i].first = first;

        for (uint32_t step = 1; step < GRASS_DENSITY_STEPS; step++) {
            found[i].upTo[step] += found[i].upTo[step - 1];
        }

        next[i] = first;
        first += found[i].count;
        written[i] = static_cast<uint8_t>(runCount++);
    }

    planted.plants = first;
    planted.runs = runCount;

    if (plants.size() < first || runs.size() < runCount) {
        return false;
    }

    for (uint32_t i = 0; i < modelCount; i++) {
        if (written[i] != NO_RUN) {
            runs[written[i]] = found[i];
        }
    }

    // Then the plants, each at its place in its run.
    uint32_t rank = 0;

    for (const GrassPlant& plant : list) {
        const uint8_t run = runOfPlant(plant);
        rank++;

        if (run != NO_RUN) {
            plants[next[run]++] = MakeInstance(chunk, planting, plant, doodads[plant.doodad], rank);
        }
    }

    return true;
}

// ---------------------------------------------------------------------------------------------------------------
// The programs of the plants
// ---------------------------------------------------------------------------------------------------------------

ProgramPair ChooseGrassPrograms(const GrassSettings& settings, const GrassWays& ways, const SceneWays& scene) {
    const uint32_t pixel = (ways.depthTarget ? PLANT_DEPTH_TARGET : 0) + (settings.sunShadows && scene.shadowMaps ? PLANT_SUN_SHADOW : 0);
    return { { PLANT_CONTAINER, 0, Stage::Vertex }, { PLANT_CONTAINER, pixel, Stage::Pixel } };
}

bool FillGrassPlaces(const SceneFrame& frame, const Vector3& corner, const GrassLampPlan& lamps, const GrassValues& values, const GrassMoment& moment,
    std::span<std::byte> to) {
    const Matrix& view = frame.frame.groundToView;
    PlacesBlock block;

    for (uint32_t axis = 0; axis < 3; axis++) {
        block.toView[axis] = { At(view, axis, 0), At(view, axis, 1), At(view, axis, 2), At(view, axis, 3) };
    }

    // In doubles: far from the origin the corner and the move of the view are large and nearly cancel.
    const auto moved = [&](uint32_t i) {
        return static_cast<float>(static_cast<double>(At(view, MATRIX_MOVE_ROW, i)) + static_cast<double>(corner.x) * At(view, 0, i)
            + static_cast<double>(corner.y) * At(view, 1, i) + static_cast<double>(corner.z) * At(view, 2, i));
    };

    block.toView[MATRIX_MOVE_ROW] = { moved(0), moved(1), moved(2), moved(3) };
    block.scale.x = std::isfinite(values.plantScale) && values.plantScale > 0.0f ? values.plantScale : 1.0f;

    if (lamps.drawn && lamps.side > 0.0f) {
        block.lampSquare = { lamps.centre.x - corner.x, lamps.centre.y - corner.y, 1.0f / lamps.side, 0.0f };
    }

    const double time = std::isfinite(moment.time) ? std::fmod(moment.time, SWAY_TURN) : 0.0;
    // Without a strength nobody pushes: the program would still divide by the distance to the pusher.
    const bool pushed = moment.pushReach > 0.0f && std::isfinite(moment.pushReach) && moment.pushStrength > 0.0f && std::isfinite(moment.pushStrength)
        && Finite(moment.pusher);
    block.windAndPush = { static_cast<float>(time), std::isfinite(moment.wind) ? std::max(moment.wind, 0.0f) : 1.0f, pushed ? moment.pushStrength : 0.0f,
        pushed ? moment.pushReach : 0.0f };
    block.pusher = pushed ? Row{ moment.pusher.x - corner.x, moment.pusher.y - corner.y, moment.pusher.z - corner.z, 0.0f } : Row{ NOBODY, NOBODY, 0.0f, 0.0f };
    return Give(block, to);
}

bool FillGrassFade(const GrassSettings& settings, std::span<std::byte> to) {
    const float end = GrassFadeEnd(settings);
    const float length = std::max(0.01f, end - GrassFadeStart(settings));

    FadeBlock block;
    block.fade = { -1.0f / length, end / length, 0.0f, 0.0f };
    return Give(block, to);
}

bool FillGrassSurface(const GrassWays& ways, std::span<std::byte> to) {
    SurfaceRows block;
    block.shadow.z = ways.bakedShadow ? SWITCH_ON : 0.0f;
    return Give(block, to);
}

bool FillGrassFogChoice(const SceneFrame& frame, const GrassWays& ways, std::span<std::byte> to) {
    FogChoiceRows block;

    // Never a count of 0, as for the ground: an empty list mixes the one fog that draws nothing.
    const uint32_t mixed = std::max(MixedFogs(frame.frame), 1u);

    block.first.x = 0.0f;
    block.grid.w = ways.fogGrid ? SWITCH_ON : 0.0f;
    block.othersAndCount = { mixed > 1 ? 1.0f : 0.0f, mixed > 2 ? 2.0f : 0.0f, mixed > 3 ? 3.0f : 0.0f, static_cast<float>(mixed) };
    return Give(block, to);
}

bool FillGrassPixelRecord(const SceneFrame& frame, const GrassSlots& slots, const GrassLampPlan& lamps, const GrassPixelBlocks& blocks, uint32_t picture,
    std::span<std::byte> to) {
    Record record = MakeUnreadRecord(blocks.unread, frame.black, frame.frame.clampSampler);

    record.blocks[PIXEL_PLANT_SURFACE_REGISTER] = blocks.surface;
    record.blocks[PIXEL_FOG_CHOICE_REGISTER] = blocks.fogChoice;
    record.blocks[PIXEL_SCENE_REGISTER] = blocks.scene;
    record.blocks[PIXEL_SCREEN_REGISTER] = blocks.screen;
    record.blocks[PIXEL_EXTRA_LIGHT_REGISTER] = blocks.extraLight;
    record.blocks[PIXEL_LIGHT_REGISTER] = blocks.light;
    record.blocks[PIXEL_SHADOWS_REGISTER] = blocks.sunShadows;

    record.images[PLANT_IMAGE] = picture;
    record.images[PLANT_LAMPS_IMAGE] = lamps.drawn ? slots.lamps : frame.black;
    record.images[PLANT_SHADOW_MAPS_IMAGE] = frame.shadowMaps;
    record.images[FOG_GRID_IMAGE] = frame.frame.fogGrid;

    record.samplers[PLANT_SAMPLER] = frame.frame.layerSampler;
    record.samplers[PLANT_LAMPS_SAMPLER] = frame.frame.clampSampler;
    record.samplers[PLANT_SHADOW_SAMPLER] = frame.shadowSampler;
    record.samplers[PLANT_GRID_SAMPLER] = frame.frame.clampSampler;
    return Give(record, to);
}

bool FillGrassVertexRecord(const GrassVertexBlocks& blocks, std::span<std::byte> to) {
    Record record = MakeUnreadRecord(blocks.unread, 0, 0);

    record.blocks[VERTEX_PLACES_REGISTER] = blocks.places;
    record.blocks[VERTEX_FADE_REGISTER] = blocks.fade;
    record.blocks[VERTEX_PROJECTION_REGISTER] = blocks.projection;
    return Give(record, to);
}

// ---------------------------------------------------------------------------------------------------------------
// The picture of the lamps
// ---------------------------------------------------------------------------------------------------------------

uint32_t DescribeGrassPictures(const GrassSettings& settings, std::span<GrassPictureDescription> to) {
    if (!HasLampPicture(settings) || to.size() < GRASS_PICTURES) {
        return 0;
    }

    const uint32_t size = LampPictureSize(settings);
    const uint64_t texels = static_cast<uint64_t>(size) * size;

    to[0] = { GrassPicture::LampDepth, "grass lamp depth", PictureFormat::R32Float, size, true, texels * PictureFormatBytes(PictureFormat::R32Float) };
    to[1] = { GrassPicture::LampNormals, "grass lamp normals", PictureFormat::RGBA8, size, true, texels * PictureFormatBytes(PictureFormat::RGBA8) };
    to[2] = { GrassPicture::Lamps, "grass lamps", PictureFormat::RGBA16Float, size, true, texels * PictureFormatBytes(PictureFormat::RGBA16Float) };
    return GRASS_PICTURES;
}

uint64_t GrassPictureBytes(const GrassSettings& settings) {
    std::array<GrassPictureDescription, GRASS_PICTURES> pictures;
    const uint32_t count = DescribeGrassPictures(settings, pictures);
    uint64_t bytes = 0;

    for (uint32_t i = 0; i < count; i++) {
        bytes += pictures[i].bytes;
    }

    // The depth buffer of the first step.
    return count == 0 ? 0 : bytes + static_cast<uint64_t>(pictures[0].size) * pictures[0].size * 4;
}

bool GrassLampKept::operator==(const GrassLampKept& other) const {
    return this->holds == other.holds && this->size == other.size && this->side == other.side && this->centre.x == other.centre.x && this->centre.y == other.centre.y
        && this->centre.z == other.centre.z && this->deep == other.deep && this->groundToView.m == other.groundToView.m && this->viewToClip.m == other.viewToClip.m
        && this->origin.x == other.origin.x && this->origin.y == other.origin.y && this->origin.z == other.origin.z && this->lampStamp == other.lampStamp
        && this->groundStamp == other.groundStamp;
}

GrassLampPlan PlanGrassLamps(const GrassSettings& settings, const SceneFrame& frame, const GrassValues& values, const GrassLampInputs& inputs,
    const GrassLampKept& before) {
    GrassLampPlan plan;

    const float side = values.lampSpan > 0.0f ? values.lampSpan : 2.0f * GrassFadeEnd(settings);
    const bool numbers = Finite(inputs.eye) && std::isfinite(side) && side > 0.0f && std::isfinite(values.lampAbove) && std::isfinite(values.lampDeep)
        && values.lampDeep > 0.0f;

    if (!HasLampPicture(settings) || !inputs.lampLists || !numbers) {
        return plan;
    }

    plan.drawn = true;
    plan.side = side;
    plan.deep = values.lampDeep;
    plan.size = LampPictureSize(settings);
    plan.eye = inputs.eye;

    const float step = values.lampCentreStep;
    const auto held = [&](float at) { return step > 0.0f && std::isfinite(step) ? std::round(at / step) * step : at; };
    plan.centre = { held(inputs.eye.x), held(inputs.eye.y), held(inputs.eye.z) + values.lampAbove };
    plan.kept = { true, plan.size, plan.side, plan.centre, plan.deep, frame.frame.groundToView, frame.frame.viewToClip, frame.frame.origin, inputs.lampStamp,
        inputs.groundStamp };

    const bool ground = inputs.startAgain || !before.holds || before.size != plan.size || before.side != plan.side || before.deep != plan.deep
        || before.centre.x != plan.centre.x || before.centre.y != plan.centre.y || before.centre.z != plan.centre.z || before.groundStamp != inputs.groundStamp
        || before.origin.x != frame.frame.origin.x || before.origin.y != frame.frame.origin.y || before.origin.z != frame.frame.origin.z;
    const bool lamps = ground || !(before == plan.kept);
    const uint64_t texels = static_cast<uint64_t>(plan.size) * plan.size;

    if (ground) {
        GrassLampDraw& draw = plan.draws[plan.drawCount++];
        draw.step = GrassLampStep::Ground;
        draw.programs = { { LAMP_GROUND_CONTAINER, 0, Stage::Vertex }, { LAMP_GROUND_CONTAINER, 0, Stage::Pixel } };
        draw.targets = { GrassPicture::LampDepth, GrassPicture::LampNormals };
        draw.targetCount = 2;
        draw.depth = true;
        draw.texels = texels;
    }

    if (lamps) {
        GrassLampDraw& draw = plan.draws[plan.drawCount++];
        draw.step = GrassLampStep::Lamps;
        draw.programs = { { LAMP_CONTAINER, 0, Stage::Vertex }, { LAMP_CONTAINER, 0, Stage::Pixel } };
        draw.targets = { GrassPicture::Lamps, GrassPicture::Lamps };
        draw.targetCount = 1;
        draw.readsLampLists = true;
        draw.texels = texels;
    }

    return plan;
}

bool GrassLampSquareTouches(const GrassLampPlan& plan, const Vector3& corner) {
    const float half = plan.side / 2.0f;
    return plan.drawn && corner.x >= plan.centre.x - half && corner.x - GRASS_CHUNK_SIDE <= plan.centre.x + half && corner.y >= plan.centre.y - half
        && corner.y - GRASS_CHUNK_SIDE <= plan.centre.y + half;
}

bool FillGrassLampGround(const GrassLampPlan& plan, const Matrix& toGround, std::span<std::byte> to) {
    const float half = plan.side / 2.0f;
    LampGroundBlock block;

    block.toAbove[0] = { At(toGround, 0, 0), At(toGround, 1, 0), At(toGround, 2, 0), At(toGround, MATRIX_MOVE_ROW, 0) - plan.centre.x };
    block.toAbove[1] = { At(toGround, 0, 1), At(toGround, 1, 1), At(toGround, 2, 1), At(toGround, MATRIX_MOVE_ROW, 1) - plan.centre.y };
    block.toAbove[2] = { -At(toGround, 0, 2), -At(toGround, 1, 2), -At(toGround, 2, 2), plan.centre.z - At(toGround, MATRIX_MOVE_ROW, 2) };
    block.toSquare[0] = { 1.0f / half, 0.0f, 0.0f, 0.0f };
    block.toSquare[1] = { 0.0f, 1.0f / half, 0.0f, 0.0f };
    block.toSquare[2] = { 0.0f, 0.0f, 1.0f / plan.deep, 0.0f };
    block.toSquare[3] = { 0.0f, 0.0f, 0.0f, 1.0f };
    return Give(block, to);
}

bool FillGrassLampView(const SceneFrame& frame, const GrassLampPlan& plan, std::span<std::byte> to) {
    const Matrix& view = frame.frame.groundToView;
    LampViewBlock block;

    // The view from above has the world's x and y, and counts its depth down from the plane.
    block.toView[0] = { At(view, 0, 0), At(view, 0, 1), At(view, 0, 2), 0.0f };
    block.toView[1] = { At(view, 1, 0), At(view, 1, 1), At(view, 1, 2), 0.0f };
    block.toView[2] = { -At(view, 2, 0), -At(view, 2, 1), -At(view, 2, 2), 0.0f };

    // Its origin is over the eye when the centre is the eye, so it goes through the turn of the view alone: the move of
    // the view would bring back the rounding of the place of the eye.
    const Vector3 fromEye = { plan.centre.x - plan.eye.x, plan.centre.y - plan.eye.y, plan.centre.z - plan.eye.z };
    const auto turned = [&](uint32_t i) { return fromEye.x * At(view, 0, i) + fromEye.y * At(view, 1, i) + fromEye.z * At(view, 2, i); };
    block.toView[3] = { turned(0), turned(1), turned(2), 1.0f };

    for (uint32_t row = 0; row < MATRIX_SIDE; row++) {
        block.toClip[row] = { At(frame.frame.viewToClip, row, 0), At(frame.frame.viewToClip, row, 1), At(frame.frame.viewToClip, row, 2),
            At(frame.frame.viewToClip, row, 3) };
    }

    return Give(block, to);
}

bool FillGrassLampRectangle(const GrassLampPlan& plan, std::span<std::byte> to) {
    const float half = plan.side / 2.0f;
    const auto corner = [&](float x, float y) { return RectangleVertex{ { x, y, 0.0f }, { x * half, y * half }, { x * 0.5f + 0.5f, y * 0.5f + 0.5f } }; };
    const std::array<RectangleVertex, GRASS_LAMP_RECTANGLE_VERTICES> vertices = { corner(-1.0f, -1.0f), corner(1.0f, -1.0f), corner(1.0f, 1.0f),
        corner(-1.0f, -1.0f), corner(1.0f, 1.0f), corner(-1.0f, 1.0f) };
    return Give(vertices, to);
}

bool FillGrassLampVertexRecord(const GrassLampDraw& draw, uint64_t block, uint64_t unread, std::span<std::byte> to) {
    Record record = MakeUnreadRecord(unread, 0, 0);

    if (draw.step == GrassLampStep::Ground) {
        record.blocks[LAMP_GROUND_REGISTER] = block;
    }

    return Give(record, to);
}

bool FillGrassLampPixelRecord(const SceneFrame& frame, const GrassSlots& slots, const GrassLampDraw& draw, uint64_t block, uint64_t cells, uint64_t unread,
    std::span<std::byte> to) {
    Record record = MakeUnreadRecord(unread, frame.black, frame.nearestSampler);

    if (draw.step == GrassLampStep::Lamps) {
        record.blocks[LAMP_VIEW_REGISTER] = block;
        record.blocks[LAMP_CELLS_REGISTER] = cells;
        record.images[LAMP_NORMALS_IMAGE] = slots.lampNormals;
        record.images[LAMP_DEPTH_IMAGE] = slots.lampDepth;
    }

    return Give(record, to);
}

} // namespace ModernPrograms
