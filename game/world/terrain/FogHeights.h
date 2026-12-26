#pragma once

#include <array>
#include <cstdint>

/**
 * Where the fogs of a view turn from what they are at their plane into what they are over it: a band of heights for each. It may be narrow
 * and lie on a slope between places where nothing of it is seen.
 */
struct FogHeights {
    static constexpr uint32_t MOST = 4;

    struct Band {
        float height = 0.0f;
        /// 1 / its thickness. 0 for a fog that is the same at all heights.
        float range = 0.0f;
        std::array<float, 4> curve = {};
        /// The share of its fog.
        float share = 0.0f;

        /// How much of what is over the plane a height has, from 0 to 1.
        float Over(float at) const;
        bool operator==(const Band&) const = default;
    };

    std::array<Band, MOST> bands;
    uint32_t count = 0;
    /// The most a part of a colour differs between the plane and what is over it.
    float contrast = 0.0f;

    /// The same of all fogs together.
    float Over(float at) const;
    bool operator==(const FogHeights&) const = default;
};

/**
 * The most a part of the colour of the fogs changes anywhere between two heights when one state becomes another. It is no less than what
 * is seen from afar, but for the change of the colours themselves and of the distance, which show at every height.
 */
float HeightChange(const FogHeights& from, const FogHeights& to, float lowest, float highest);
