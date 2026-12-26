#pragma once

#include <cstdint>
#include <vector>
#include "engine/math/C3Vector.h"

/**
 * Creatures in the world, with no game object behind them.
 *
 * Each one is a map entity made as the game makes a unit's (CGObject_C::EnableWorldObject): it goes through the same
 * linking to the terrain and the buildings, the same culling, the same light and the same shadow, and has its callback
 * called each frame where the game has the one of its object.
 */
struct Creature {
    /// CreatureDisplayInfo.dbc, one that has no composed skin (no extended display).
    int32_t display;
    /// The height only tells the floor: the creature is put on the ground there.
    C3Vector position;
    /// In radians, from north (+X) towards west (+Y).
    float facing;
    /// Multiplies the scales of the display and of its model.
    float scale;
    /// AnimationData.dbc.
    uint32_t animation;
    /// Where in the animation it is when the scene starts, in milliseconds.
    uint32_t phase;
    /// ItemDisplayInfo.dbc, a weapon in the right hand; 0 for none.
    int32_t weapon;
};

struct EntityCounts {
    uint32_t drawn;
    /// The culling saw them and refused them.
    uint32_t culled;
    /// The culling did not come to them: nothing they are linked to is in the view.
    uint32_t unseen;
};

enum class LampBearer : uint8_t {
    None,
    /// The first creature of a scene stands for the character of the player: the lamp before it does not light it.
    First,
    /// The lamp stands before it, and lights it like all else.
    Beside,
};

/** Before EntitiesPlace. */
void EntitiesBearLamp(LampBearer bearer);

/** Creates the creatures; their models start to load. False for a display that does not exist or cannot be drawn. */
bool EntitiesCreate(const std::vector<Creature>& creatures);

/** Puts them on the ground and starts their animations. Once their models and the world around are loaded. */
void EntitiesPlace();

/** Before the map is closed. */
void EntitiesDestroy();

/** What became of them in the last frame of the world. */
EntityCounts EntitiesCount();
/** At the start of a frame of the world. */
void EntitiesUpdate();
