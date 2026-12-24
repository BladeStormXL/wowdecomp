#pragma once

#include <cstdint>

class C3Vector;

class CWorldView {
    public:
    static float s_fadeDistSqr[5];
    static float s_fadeSize[5];

    /// A wall that hides what is behind it: `a` and `b` are the ends of its upper edge, `bottom` is how low it goes.
    static void AddOccluder(const C3Vector& a, const C3Vector& b, float bottom);
    static int16_t GetFadeLevelForDistance(float distance);
};
