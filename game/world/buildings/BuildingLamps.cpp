#include "game/world/buildings/BuildingLamps.h"

#include <algorithm>
#include <array>
#include <cmath>
#include "engine/math/C44Matrix.h"
#include "engine/models/M2Light.h"
#include "game/world/buildings/BuildingLights.h"

namespace {

/// What linear light is to a colour, as the ground has it.
constexpr float GAMMA = 2.2f;
/// The farthest a lamp may reach, in yards.
constexpr float MOST_REACH = 100.0f;

/**
 * One of those that stand for a lamp.
 *
 * With the numbers every lamp of the client has, 0.7 and 0.03, the three end at 2.5, 5 and 13.3 yards. Over a wall of 8 to 40 % of
 * the brightest colour what they give together is then 2 of 255 from the client's on average, and 7 at most.
 */
struct Share {
    /// It ends where this is left of the lamp, by the client's rule.
    float end;
    /// At this part of the way to its end, it and those that reach farther give what the client's rule does.
    float same;
};

constexpr std::array<Share, BUILDING_LAMPS_OF_A_LIGHT> SHARES = { { { 0.0685f, 0.72f }, { 0.2364f, 0.72f }, { 0.5185f, 0.8f } } };

float LeftOf(const CM2Light& light, float distance) {
    return 1.0f / std::max(light.m_constantAttenuation + (light.m_linearAttenuation + light.m_quadraticAttenuation * distance) * distance, 1.0e-6f);
}

/// The distance at which this much is left of the light: 0 when there is less everywhere, not finite when there is more.
float FindDistance(const CM2Light& light, float left) {
    const float linear = light.m_linearAttenuation;
    const float quadratic = light.m_quadraticAttenuation;
    const float rest = 1.0f / left - light.m_constantAttenuation;

    if (rest <= 0.0f) {
        return 0.0f;
    }

    // The root that stays good when one of the two is 0.
    return 2.0f * rest / (linear + std::sqrt(linear * linear + 4.0f * quadratic * rest));
}

/// What is left of a lamp of the programs at a part of the way to its end.
float Fall(float part) {
    const float rest = std::max(1.0f - part, 0.0f);
    return rest * rest;
}

} // namespace

void AddBuildingLamps(const CM2Light& light, const C3Vector& place, std::vector<ModernPrograms::BuildingLamp>& lamps) {
    const auto linear = [](float value) { return std::pow(std::max(value, 0.0f), GAMMA); };
    const ModernPrograms::Vector3 colour = { linear(light.m_dirColor.x), linear(light.m_dirColor.y), linear(light.m_dirColor.z) };

    if (!(colour.x + colour.y + colour.z > 0.0f)) {
        return;
    }

    std::array<float, SHARES.size()> ends = {};
    std::array<float, SHARES.size()> strengths = {};

    // From the one that reaches farthest on: where a nearer one is asked, it is known what those give.
    for (size_t i = 0; i < SHARES.size(); i++) {
        const float end = FindDistance(light, SHARES[i].end);

        if (!(end > 0.0f)) {
            continue;
        }

        ends[i] = std::min(end, MOST_REACH);
        const float same = ends[i] * SHARES[i].same;
        float wanted = linear(LeftOf(light, same));

        for (size_t farther = 0; farther < i; farther++) {
            wanted -= ends[farther] > 0.0f ? strengths[farther] * Fall(same / ends[farther]) : 0.0f;
        }

        strengths[i] = std::max(wanted, 0.0f) / Fall(SHARES[i].same);

        if (!(strengths[i] > 0.0f) || !std::isfinite(strengths[i])) {
            strengths[i] = ends[i] = 0.0f;
            continue;
        }

        ModernPrograms::BuildingLamp& lamp = lamps.emplace_back();
        lamp.place = { place.x, place.y, place.z };
        lamp.colour = { colour.x * strengths[i], colour.y * strengths[i], colour.z * strengths[i] };
        lamp.start = 0.0f;
        lamp.end = ends[i];
    }
}

void AddBuildingLamp(const BuildingLamp& lamp, const C44Matrix& toWorld, std::vector<ModernPrograms::BuildingLamp>& lamps) {
    const C3Vector place = lamp.position * toWorld;
    // A building has one scale along all of its axes.
    const float scale = C3Vector(toWorld.a0, toWorld.a1, toWorld.a2).Mag();
    ModernPrograms::BuildingLamp& to = lamps.emplace_back();
    to.place = { place.x, place.y, place.z };
    to.colour = { lamp.color.x, lamp.color.y, lamp.color.z };
    to.end = lamp.end * scale;
    to.start = std::min(lamp.start * scale, to.end);

    if (lamp.spot) {
        C3Vector direction(lamp.axis.x * toWorld.a0 + lamp.axis.y * toWorld.b0 + lamp.axis.z * toWorld.c0, lamp.axis.x * toWorld.a1 + lamp.axis.y * toWorld.b1 + lamp.axis.z * toWorld.c1,
            lamp.axis.x * toWorld.a2 + lamp.axis.y * toWorld.b2 + lamp.axis.z * toWorld.c2);
        direction.NormalizeSafe();
        to.cone = true;
        to.direction = { direction.x, direction.y, direction.z };
        // Nothing behind a lamp is lit.
        to.innerAngle = std::acos(std::clamp(lamp.cosInner, 0.0f, 1.0f));
        to.outerAngle = std::acos(std::clamp(lamp.cosOuter, 0.0f, 1.0f));
        to.edgePower = lamp.falloff;
    }
}
