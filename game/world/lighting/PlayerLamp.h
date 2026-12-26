#pragma once

#include "engine/math/C3Vector.h"

class CAaSphere;
class CM2Model;

/**
 * The white lamp the newer client carries before the character of the player, by day, by night and in rooms alike. Nobody else has one,
 * and it casts no shadow. It lights all but the character itself, with what it wears, holds and rides.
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

    /// The model all of the character hangs from: its mount when it rides. Null when there is no lamp.
    static const CM2Model* FindBearer();
    /**
     * The ball around all of the character that is drawn, in the world, with some room for what moves out of the bounds of a model.
     *
     * @return false when there is no lamp, or when the programs that read the lamps draw nothing of the character in this frame
     */
    static bool FindBearer(CAaSphere& ball);

    /**
     * Has a character stand somewhere, for a program that draws the world without a player.
     *
     * @param feet    in the world
     * @param facing  in radians
     * @param body    its model, which has to outlive the lamp there; null for a lamp nobody carries
     */
    static void StandAt(const C3Vector& feet, float facing, CM2Model* body = nullptr);
};
