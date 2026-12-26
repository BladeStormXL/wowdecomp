#pragma once

#include "engine/math/C3Vector.h"

/** A fog by the depth alone: nothing of it up to `start`, a straight line from there, and nothing else is seen from `end` on. */
struct M2DepthFog {
    C3Vector color;
    float start;
    float end;
};

/**
 * Gives the fogs of the world to what a scene draws with a program that knows a fog by the depth alone. One such fog cannot look as
 * those of the world do everywhere, but it can around one place: each emitter asks for its own.
 */
class M2PlaceFogs {
    public:
    /**
     * For any thread.
     *
     * @param place   in the world
     * @param eye     in the world
     * @param depth   of the place, along the view
     * @param inRoom  whether it stands in a room that may have fogs of its own
     */
    virtual M2DepthFog At(const C3Vector& place, const C3Vector& eye, float depth, bool inRoom) const = 0;

    protected:
    ~M2PlaceFogs() = default;
};
