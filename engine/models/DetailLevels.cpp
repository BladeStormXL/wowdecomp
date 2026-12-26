#include "engine/models/DetailLevels.h"
#include <algorithm>
#include <cmath>

// See DetailLevels.h.

namespace DetailLevels {

namespace {

constexpr Choice CHOICES[] = {
    { "graphicsEnvironmentDetail", "How much detail what stands on the newer maps keeps, and how small it may be (0-9). It sets doodadLodScale and the lodObject settings" },
    { "graphicsViewDistance", "How far the newer creatures, buildings and grounds keep their detail (0-9). It sets entityLodDist, entityShadowFadeScale, wmoLodDist, terrainLodDist and TerrainLodDiv" },
};

constexpr Setting SETTINGS[] = {
    { "doodadLodScale", "How far the furniture of the newer maps keeps its detail, in hundredths of entityLodDist", &Values::doodadLodScale, 100.0f, ENVIRONMENT_DETAIL, { 50, 50, 75, 75, 100, 100, 100, 125, 150, 150 } },
    { "entityLodDist", "The yards from one level of detail of a newer model to the next", &Values::entityLodDist, 10.0f, VIEW_DISTANCE, { 5, 5, 5, 7, 8, 8, 10, 10, 10, 10 } },
    { "entityLodOffset", "The yards within which a newer model is always whole", &Values::entityLodOffset, 10.0f },
    { "entityShadowFadeScale", "How far the shadows of creatures go. Nothing reads it yet", &Values::entityShadowFadeScale, 50.0f, VIEW_DISTANCE, { 10, 10, 10, 15, 20, 20, 25, 30, 40, 50 } },
    { "lodObjectCullSize", "The size on the screen under which an object of a newer map is not drawn", &Values::lodObjectCullSize, 15.0f, ENVIRONMENT_DETAIL, { 35, 30, 27, 22, 20, 19, 18, 17, 16, 14 } },
    { "lodObjectCullDist", "The yards within which no object is left out for its size", &Values::lodObjectCullDist, 30.0f },
    { "lodObjectMinSize", "The size an object counts for at least when it is left out for its size", &Values::lodObjectMinSize, 20.0f, ENVIRONMENT_DETAIL, { 0, 0, 0, 0, 0, 0, 0, 0, 30, 20 } },
    { "lodObjectFadeScale", "How slowly an object goes away that is left out for its size", &Values::lodObjectFadeScale, 100.0f, ENVIRONMENT_DETAIL, { 50, 50, 80, 80, 90, 90, 100, 110, 125, 150 } },
    { "lodObjectSizeScale", "Scales the size of all objects when they are left out for their size", &Values::lodObjectSizeScale, 1.0f },
    { "wmoLodDist", "The yards within which a newer building is whole", &Values::wmoLodDist, 300.0f, VIEW_DISTANCE, { 250, 250, 300, 300, 350, 350, 400, 400, 400, 400 } },
    { "wmoLodDistScale", "Scales wmoLodDist", &Values::wmoLodDistScale, 1.0f },
    { "terrainLodDist", "The yards within which the ground of a newer map is whole. Nothing draws the coarse ground yet", &Values::terrainLodDist, 400.0f, VIEW_DISTANCE, { 200, 225, 250, 350, 400, 500, 500, 600, 650, 650 } },
    { "TerrainLodDiv", "How far the coarse ground of a newer map keeps its detail. Nothing draws the coarse ground yet", &Values::terrainLodDiv, 768.0f, VIEW_DISTANCE, { 384, 384, 384, 512, 512, 512, 512, 768, 768, 768 } },
};

/// The density of a model whose factor is 1, and how far a factor goes.
constexpr float COMMON_DENSITY = 740.0f;
constexpr float LEAST_FACTOR = 0.5f;
constexpr float MOST_FACTOR = 5.0f;

/// The emitters of the bones with this flag, moved by what the file says of the level, stop.
constexpr uint32_t MUTED_BONE = 0x10000;

// Guesses. How the newer client counts these is not known: the names of the settings and the levels of the files say no more than that
// the detail goes away with the distance.

/// The place a finer level comes back at, to the one where it was left: else a model that stands there goes back and forth.
constexpr float COMES_BACK_AT = 0.9f;
/// The second level of a building begins this many times as far as the first, the third again as far.
constexpr float BUILDING_STEP = 1.0f;
/// The second level of the coarse ground begins this many times TerrainLodDiv away, and each of the next twice as far as the one before: what a
/// level is off from the full ground doubles too, so it stays the same on the screen.
constexpr float GROUND_FIRST_STEP = 2.0f;
constexpr float GROUND_NEXT_STEP = 2.0f;
/// The part of lodObjectCullSize over which an object goes away, for a lodObjectFadeScale of 1.
constexpr float FADE_PART = 0.001f;

/// @param first  where level 1 begins; each of the next begins `step` farther
uint32_t LevelAt(float distance, float first, float step, uint32_t count) {
    if (!(distance >= first)) {
        return 0;
    }

    const float level = step > 0.0f ? 1.0f + (distance - first) / step : static_cast<float>(count);
    return level < static_cast<float>(count) ? static_cast<uint32_t>(level) : count - 1;
}

/// @param levelAt  the level at a distance, below count
template <class LevelAtDistance>
uint32_t KeptLevel(const View& view, float distance, uint32_t count, uint32_t shown, LevelAtDistance&& levelAt) {
    if (count <= 1) {
        return 0;
    }

    const auto find = [&](float from) {
        const uint32_t level = levelAt(from);
        return level + std::min(view.coarser, count - 1 - level);
    };

    const uint32_t level = find(distance);
    return level < shown ? std::min(shown, find(distance / COMES_BACK_AT)) : level;
}

uint32_t KeptLevel(const View& view, float distance, float first, float step, uint32_t count, uint32_t shown) {
    return KeptLevel(view, distance, count, shown, [&](float from) { return LevelAt(from, first, step, count); });
}

} // namespace

std::span<const Choice> Choices() {
    return CHOICES;
}

std::span<const Setting> Settings() {
    return SETTINGS;
}

float ValueAt(const Setting& setting, uint32_t level) {
    return setting.choice == NO_CHOICE ? setting.standard : setting.levels[std::min(level, HIGHEST_LEVEL)];
}

const Values& Defaults() {
    static const Values s_defaults = [] {
        Values values = {};

        for (const Setting& setting : SETTINGS) {
            values.*setting.place = ValueAt(setting, HIGHEST_LEVEL);
        }

        return values;
    }();

    return s_defaults;
}

float Factor(float density) {
    if (!(density > 0.0f)) {
        return 1.0f;
    }

    return std::clamp(COMMON_DENSITY / density, LEAST_FACTOR, MOST_FACTOR);
}

uint32_t ModelLevel(const Values& values, const View& view, Kind kind, float density, float distance, uint32_t count, uint32_t shown) {
    // A guess too: that a level lasts as long as the one before, and that the furniture counts from the distance of the creatures.
    const float step = values.entityLodDist * Factor(density) * (kind == Kind::Doodad ? values.doodadLodScale * 0.01f : 1.0f);
    return KeptLevel(view, distance, values.entityLodOffset + step, step, count, shown);
}

uint32_t GroupLevel(const Values& values, const View& view, float distance, uint32_t count, uint32_t shown) {
    const float first = values.wmoLodDist * values.wmoLodDistScale;
    return KeptLevel(view, distance, first, first * BUILDING_STEP, count, shown);
}

uint32_t GroundLevel(const Values& values, const View& view, float distance, uint32_t shown) {
    return KeptLevel(view, distance, GROUND_LEVELS, shown, [&](float from) {
        if (!(from >= values.terrainLodDist)) {
            return 0u;
        }

        uint32_t level = 1;

        for (float next = values.terrainLodDiv * GROUND_FIRST_STEP; level + 1 < GROUND_LEVELS && from >= next; next *= GROUND_NEXT_STEP) {
            level++;
        }

        return level;
    });
}

uint32_t MutedBoneFlag(std::span<const uint8_t> particleBoneLevels, uint32_t level) {
    if (!level) {
        return 0;
    }

    // A model may have more levels than its file has places for this: the last one holds for the others.
    const uint32_t place = particleBoneLevels.empty() ? level - 1 : particleBoneLevels[std::min<size_t>(level, particleBoneLevels.size() - 1)];
    return place < 16 ? MUTED_BONE << place : 0;
}

float ShareSeen(const Values& values, float size, float distance, float linesPerYard) {
    if (!(distance > values.lodObjectCullDist)) {
        return 1.0f;
    }

    const float seen = std::max(size, values.lodObjectMinSize) * values.lodObjectSizeScale * linesPerYard / distance;
    const float gone = values.lodObjectCullSize;

    if (seen < gone) {
        return 0.0f;
    }

    // Whole for what is no number.
    const float fade = gone * values.lodObjectFadeScale * FADE_PART;
    const float share = (seen - gone) / fade;
    return fade > 0.0f && share < 1.0f ? share : 1.0f;
}

} // namespace DetailLevels
