#pragma once

#include <cstdint>
#include <span>
#include "engine/math/C3Vector.h"

/**
 * Levels of detail: which one a model or a group of a building is shown at, by its distance. The settings have the names of the newer
 * client. Only the newer files have such levels: nothing here is asked for a stock one.
 *
 * What is known: what the number of a model says (Factor), how many levels there are, which emitters stop. The steps of the distances are
 * a guess, and so is the whole of the culling by size: all the guesses are in DetailLevels.cpp, marked so.
 *
 * But for Register and Read, the functions only count: any thread may call them.
 */
namespace DetailLevels {

struct Values {
    float doodadLodScale;
    float entityLodDist;
    float entityLodOffset;
    float entityShadowFadeScale;
    float lodObjectCullSize;
    float lodObjectCullDist;
    float lodObjectMinSize;
    float lodObjectFadeScale;
    float lodObjectSizeScale;
    float wmoLodDist;
    float wmoLodDistScale;
    float terrainLodDist;
    float terrainLodDiv;
};

/// A choice of the player among levels of quality, each of which gives values to some settings.
struct Choice {
    const char* name;
    const char* help;
};

enum ChoiceNumber : uint32_t {
    ENVIRONMENT_DETAIL,
    VIEW_DISTANCE,
    /// The setting is in no choice.
    NO_CHOICE,
};

/// The levels of a choice: from 0 to the highest.
constexpr uint32_t CHOICE_LEVELS = 10;
constexpr uint32_t HIGHEST_LEVEL = CHOICE_LEVELS - 1;

struct Setting {
    const char* name;
    const char* help;
    float Values::*place;
    /// What it is without a choice.
    float standard;
    ChoiceNumber choice = NO_CHOICE;
    /// What the newer client gives it at each level of its choice. They do not all go one way.
    float levels[CHOICE_LEVELS] = {};
};

/// By their ChoiceNumber.
std::span<const Choice> Choices();

/// The one table of the settings.
std::span<const Setting> Settings();

/// What a setting is worth at a level of its choice.
float ValueAt(const Setting& setting, uint32_t level);

/// The values of the highest level of both choices: the defaults of this client.
const Values& Defaults();

/// Makes the settings of the client: once.
void Register();

/// The values of the settings now, on the main thread; the defaults before Register.
const Values& Read();

enum class Kind : uint8_t {
    /// Creatures, players, what they carry, effects, the objects of the game.
    Entity,
    /// What the map and the buildings are furnished with.
    Doodad,
};

/// How far the levels of a model are from one another, for one of a common density.
/// @param density  the triangles for a square yard its file gives; 0 when it gives none
float Factor(float density);

/**
 * Who looks. A frame may have several views of the same objects, a mirror or a map of the shadows beside the picture: each asks with its own,
 * and the answer is its own too. What an object keeps (CM2Model::m_shared, CMapObjDefGroup::detailLevel, how much of it fades) is what the
 * main view shows, and no other view may write it.
 */
struct View {
    C3Vector eye;
    /// How many levels coarser this view shows everything than the picture does at that distance: none for the main one.
    uint32_t coarser = 0;
};

/**
 * @param distance  from the eye of the view, in yards
 * @param count     how many levels the model has, the whole one too
 * @param shown     the level the same view shows it at: it comes back to a finer one only when it is well inside of it. 0 for a view that
 *                  keeps nothing from one frame to the next
 * @return          below count; 0 is the whole model
 */
uint32_t ModelLevel(const Values& values, const View& view, Kind kind, float density, float distance, uint32_t count, uint32_t shown);

/// The same for a group of a building.
uint32_t GroupLevel(const Values& values, const View& view, float distance, uint32_t count, uint32_t shown);

/// The levels of the ground of a newer map: 0 is the full tile, the others are those of its coarse file, the finest first.
constexpr uint32_t GROUND_LEVELS = 5;

/// The same for a square of the ground, among GROUND_LEVELS.
/// @param distance  to the nearest place of the square
uint32_t GroundLevel(const Values& values, const View& view, float distance, uint32_t shown);

/**
 * The flag of the bones whose emitters give nothing at a level, or 0.
 *
 * @param particleBoneLevels  of the file, one for each level; empty when it has none
 */
uint32_t MutedBoneFlag(std::span<const uint8_t> particleBoneLevels, uint32_t level);

/**
 * How much is seen of an object of a newer map, from 0, not at all, to 1: it goes away once it is small on the screen.
 *
 * @param size           across, in yards
 * @param linesPerYard   how high a yard is on the screen at one yard, in lines of a picture that has REFERENCE_LINES
 */
float ShareSeen(const Values& values, float size, float distance, float linesPerYard);

/// The sizes on the screen are those of a picture this high, whatever the screen.
constexpr float REFERENCE_LINES = 1080.0f;

} // namespace DetailLevels
