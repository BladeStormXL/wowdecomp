#include "game/world/terrain/SeenFogs.h"

#include <algorithm>
#include <cmath>

namespace {

using ModernPrograms::GroundFog;
using ModernPrograms::Vector3;

static_assert(FogHeights::MOST == ModernPrograms::GROUND_MIXED_FOGS);

/// The part of the way to its end from which a fog is held under a line.
constexpr float LINE_FROM = 0.3f;
/// A cone that starts at a cosine of 1 has no width.
constexpr float MOST_CONE = 0.9999f;
/// Less than this hides nothing on 8 bits.
constexpr float LEAST_HIDDEN = 1.0e-4f;

/// What is left falls by this for a yard at least: a line needs an end.
constexpr float LEAST_FALL = 1.0e-6f;
/// The depth of the eye itself: a fog that starts there has no slope before.
constexpr float LEAST_DEPTH = 0.01f;

/// From 0 to 1, and 0 for what is not a number.
float Part(float value) {
    return value > 0.0f ? std::min(value, 1.0f) : 0.0f;
}

Vector3 Between(const Vector3& from, const Vector3& to, float t) {
    return { std::lerp(from.x, to.x, t), std::lerp(from.y, to.y, t), std::lerp(from.z, to.z, t) };
}

float Dot(const Vector3& a, const Vector3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

void Add(Vector3& sum, const Vector3& value, float share) {
    sum.x += value.x * share;
    sum.y += value.y * share;
    sum.z += value.z * share;
}

/// Whether the fog of an older map draws anything: the programs are given none for a line that goes nowhere.
bool OlderDraws(const GroundFog& fog) {
    return fog.end > 0.0f && fog.end > fog.start && std::isfinite(fog.end) && fog.olderPower > 0.0f && std::isfinite(fog.olderPower);
}

bool Draws(const GroundFog& fog) {
    return fog.older ? OlderDraws(fog) : fog.density > 0.0f || fog.heightDensity > 0.0f || fog.end < GroundFog().end;
}

/// The most a part of two colours differs.
float Apart(const Vector3& a, const Vector3& b) {
    return std::max({ std::fabs(a.x - b.x), std::fabs(a.y - b.y), std::fabs(a.z - b.z) });
}

/// What one fog leaves, and how that changes for a yard.
struct Left {
    float value = 1.0f;
    float change = 0.0f;
};

Left OlderLeft(const GroundFog& fog, float distance) {
    if (!OlderDraws(fog)) {
        return {};
    }

    const float slope = 1.0f / (fog.end - fog.start);
    const float line = (fog.end - distance) * slope;

    if (line >= 1.0f) {
        return {};
    }

    return line > 0.0f ? Left{ std::pow(line, fog.olderPower), -fog.olderPower * std::pow(line, fog.olderPower - 1.0f) * slope } : Left{ 0.0f, 0.0f };
}

/// @param over  how much of what is over the plane of the fog holds, from 0 to 1
Left NewerLeft(const GroundFog& fog, float distance, float over) {
    const float way = distance - fog.start - fog.offset;
    Left left;

    if (way > 0.0f) {
        const float under = std::exp(-fog.density * way);
        const float above = std::exp(-fog.heightDensity * way);
        left.value = std::lerp(under, above, over);
        left.change = -std::lerp(fog.density * under, fog.heightDensity * above, over);
    }

    const float end = fog.end > 0.0f ? fog.end : GroundFog().end;
    const float line = (1.0f - distance / end) / (1.0f - LINE_FROM);

    if (line < left.value) {
        left = line > 0.0f ? Left{ line, -1.0f / (end * (1.0f - LINE_FROM)) } : Left{ 0.0f, 0.0f };
    }

    return left;
}

float Cube(float value) {
    return value * value * value;
}

} // namespace

SeenFogs::SeenFogs(const GroundFogList& list, const Vector3& sunDirection)
    : m_count(list.count), m_toSun{ -sunDirection.x, -sunDirection.y, -sunDirection.z } {
    std::ranges::copy(list.View(), this->m_fogs.begin());
    float sum = 0.0f;

    for (uint32_t i = 0; i < this->m_count; i++) {
        GroundFog& fog = this->m_fogs[i];
        fog.weight = std::max(fog.weight, 0.0f);
        sum += fog.weight;
        this->m_hides |= fog.weight > 0.0f && Draws(fog);
    }

    // Shares that are all 0 become equal ones, as in the block of the programs.
    for (uint32_t i = 0; i < this->m_count; i++) {
        GroundFog& fog = this->m_fogs[i];
        this->m_hides |= sum <= 0.0f && Draws(fog);
        fog.weight = sum > 0.0f ? fog.weight / sum : 1.0f / static_cast<float>(this->m_count);
        // One of an older map is the same at all heights.
        this->m_heights.bands[i] = { fog.height, fog.older ? 0.0f : fog.heightRange, fog.older ? std::array{ 0.0f, 0.0f, 0.0f, 1.0f } : fog.heightCurve, fog.weight };
    }

    // All have the colours of the first.
    const GroundFog& first = this->m_fogs[0];
    this->m_heights.count = this->m_count;
    this->m_heights.contrast = std::max({ Apart(first.nearColour, first.lowNearColour), Apart(first.farColour, first.lowFarColour), Apart(first.nearColour, first.lowFarColour), Apart(first.farColour, first.lowNearColour) });
}

SeenFog SeenFogs::At(const Vector3& fromEye, float height) const {
    if (!this->m_hides) {
        return {};
    }

    const GroundFog& first = this->m_fogs[0];
    const float distance = std::sqrt(Dot(fromEye, fromEye));
    const float towardSun = distance > 0.0f ? Part(Dot(fromEye, this->m_toSun) / distance) : 0.0f;
    SeenFog seen;
    seen.left = 0.0f;
    Vector3 laid;
    Vector3 plain;

    for (uint32_t i = 0; i < this->m_count; i++) {
        const GroundFog& fog = this->m_fogs[i];
        const float over = this->m_heights.bands[i].Over(height);
        const Left left = fog.older ? OlderLeft(fog, distance) : NewerLeft(fog, distance, over);

        const float way = Part((distance - fog.colourStart) / (fog.colourDistance != 0.0f ? fog.colourDistance : GroundFog().colourDistance));
        const float cone = std::min(fog.sunCone, MOST_CONE);
        Vector3 tone = Between(Between(first.nearColour, first.farColour, Cube(way)), Between(first.lowNearColour, first.lowFarColour, way), over);
        tone = Between(tone, first.sunColour, fog.sunStrength * Cube(Part((towardSun - cone) / (1.0f - cone))));

        seen.left += left.value * fog.weight;
        seen.change += left.change * fog.weight;
        Add(laid, tone, (1.0f - left.value) * fog.weight);
        Add(plain, tone, fog.weight);
    }

    // Where next to nothing is hidden the colour of what is laid is lost in the rounding, and does not show either.
    const float hidden = 1.0f - seen.left;

    if (hidden > LEAST_HIDDEN) {
        Add(seen.colour, laid, 1.0f / hidden);
    } else {
        seen.colour = plain;
    }

    return seen;
}

FogLine SeenFogs::LineAt(const Vector3& fromEye, float eyeHeight, float depth, float corner) const {
    const float inFront = std::max(depth, LEAST_DEPTH);
    const float distance = std::sqrt(Dot(fromEye, fromEye));
    const float seenDistance = std::min(distance, corner * inFront);
    const float share = distance > 0.0f ? seenDistance / distance : 0.0f;
    const Vector3 place = { fromEye.x * share, fromEye.y * share, fromEye.z * share };
    const SeenFog seen = this->At(place, eyeHeight + place.z);
    // A yard of depth is this many yards of the way there.
    const float yards = std::max(seenDistance / inFront, 1.0f);
    const float fall = std::max(-seen.change * yards, LEAST_FALL);
    FogLine line;
    line.colour = seen.colour;
    line.end = inFront + seen.left / fall;
    line.start = line.end - 1.0f / fall;
    return line;
}
