#pragma once

#include "engine/math/C3Vector.h"

/**
 * The white lamp the newer client carries before the character of the player, by day, by night and in rooms alike. Nobody else has one,
 * and it casts no shadow.
 */
class PlayerLamp {
    public:
    /// Where the light starts to weaken and where it ends, in yards.
    static constexpr float START = 3.0f;
    static constexpr float END = 9.0f;

    /**
     * Where it is now.
     *
     * @param[out] place  in the world
     * @return false when there is none: no character in the world, a map of the older files, or the setting turned it off
     */
    static bool Find(C3Vector& place);

    /**
     * Has a character stand somewhere, for a program that draws the world without a player.
     *
     * @param feet    in the world
     * @param facing  in radians
     */
    static void StandAt(const C3Vector& feet, float facing);
};
