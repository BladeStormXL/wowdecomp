#include "game/world/terrain/FogHeights.h"

#include <algorithm>
#include <cmath>

namespace {

/// The places of a band that are looked at, its edges among them: between the two states the curves are farthest apart near one of these.
constexpr uint32_t PLACES = 5;

/// From 0 to 1, and 0 for what is not a number.
float Part(float value) {
    return value > 0.0f ? std::min(value, 1.0f) : 0.0f;
}

} // namespace

float FogHeights::Band::Over(float at) const {
    const float c = 1.0f - Part((at - this->height) * this->range);
    return 1.0f - Part(((this->curve[0] * c + this->curve[1]) * c + this->curve[2]) * c + this->curve[3]);
}

float FogHeights::Over(float at) const {
    float over = 0.0f;

    for (uint32_t i = 0; i < this->count; i++) {
        over += this->bands[i].Over(at) * this->bands[i].share;
    }

    return over;
}

float HeightChange(const FogHeights& from, const FogHeights& to, float lowest, float highest) {
    const float contrast = std::max(from.contrast, to.contrast);

    if (from == to || contrast <= 0.0f) {
        return 0.0f;
    }

    float most = 0.0f;

    for (const FogHeights* const state : { &from, &to }) {
        for (uint32_t i = 0; i < state->count; i++) {
            const FogHeights::Band& band = state->bands[i];

            if (!(band.range > 0.0f)) {
                continue;
            }

            for (uint32_t place = 0; place < PLACES; place++) {
                const float at = std::clamp(band.height + static_cast<float>(place) / static_cast<float>(PLACES - 1) / band.range, lowest, highest);
                most = std::max(most, std::fabs(to.Over(at) - from.Over(at)));
            }
        }
    }

    return most * contrast;
}
