#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include "game/world/buildings/BuildingLights.h"

namespace {

/// Past any light a picture shows, and far from where a square is no longer finite.
constexpr float MOST_LIGHT = 1.0e6f;
/// A cone that fades over less than this, in cosines, does not fade: as much as a few steps of the numbers themselves.
constexpr float LEAST_FADE = 1.0e-6f;

float Dot(const C3Vector& a, const C3Vector& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

bool AreFinite(std::initializer_list<float> values) {
    return std::ranges::all_of(values, [](float value) { return std::isfinite(value); });
}

/** @return false for a lamp that lights nothing */
bool SetPoint(BuildingLamp& lamp, const CImVector& color, const C3Vector& position, float start, float end, float strength) {
    if (!AreFinite({ position.x, position.y, position.z, start, end, strength }) || strength <= 0.0f || end <= 0.0f) {
        return false;
    }

    lamp.position = position;
    lamp.color = C3Vector(color) * std::min(strength, MOST_LIGHT);
    lamp.start = start;
    lamp.end = end;
    lamp.reach = end;
    return lamp.color.x > 0.0f || lamp.color.y > 0.0f || lamp.color.z > 0.0f;
}

/** @return false for one that lights nothing */
bool SetSpot(BuildingLamp& lamp, const BuildingNewLight& light) {
    const C3Vector& turn = light.rotation;

    if (!AreFinite({ turn.x, turn.y, turn.z, light.innerAngle, light.outerAngle, light.falloff })) {
        return false;
    }

    lamp.spot = true;
    // The way up, turned around x, then y, then z.
    lamp.axis = C3Vector(std::cos(turn.z) * std::cos(turn.x) * std::sin(turn.y) + std::sin(turn.z) * std::sin(turn.x),
        std::sin(turn.z) * std::cos(turn.x) * std::sin(turn.y) - std::cos(turn.z) * std::sin(turn.x), std::cos(turn.x) * std::cos(turn.y));
    // The file has the angle from side to side.
    lamp.cosInner = std::cos(light.innerAngle * 0.5f);
    // One that ends before it starts to fade is whole up to where it would start.
    lamp.cosOuter = std::min(std::cos(light.outerAngle * 0.5f), lamp.cosInner);
    lamp.falloff = std::max(light.falloff, 0.0f);
    // Nothing behind it is lit, so a cone as wide as that has an edge no distance bounds.
    lamp.reach = lamp.cosOuter > 0.0f ? std::min(lamp.end / lamp.cosOuter, FLT_MAX) : FLT_MAX;
    return true;
}

/// How much of the cone's light is left in one direction.
float ConeLeaves(const BuildingLamp& lamp, float cosine) {
    if (!(cosine > lamp.cosOuter)) {
        return 0.0f;
    }

    const float fade = lamp.cosInner - lamp.cosOuter;
    return fade > LEAST_FADE && cosine < lamp.cosInner ? std::pow((cosine - lamp.cosOuter) / fade, lamp.falloff) : 1.0f;
}

C3Vector LampSquare(const BuildingLamp& lamp, const C3Vector& point, const C3Vector& normal) {
    const C3Vector none(0.0f, 0.0f, 0.0f);
    const C3Vector toLamp = lamp.position - point;
    const float facing = Dot(toLamp, normal);
    const float squared = Dot(toLamp, toLamp);

    // Asked so that what is not a number is not lit.
    if (!(facing > 0.0f) || !(squared < lamp.reach * lamp.reach)) {
        return none;
    }

    const float distance = std::sqrt(squared);
    float along = distance;
    float leaves = 1.0f;

    if (lamp.spot) {
        along = -Dot(toLamp, lamp.axis);
        leaves = along > 0.0f ? ConeLeaves(lamp, along / distance) : 0.0f;
    }

    if (!(along < lamp.end) || !(leaves > 0.0f)) {
        return none;
    }

    if (along > lamp.start) {
        leaves *= (lamp.end - along) / (lamp.end - lamp.start);
    }

    const C3Vector light = lamp.color * leaves;
    const float falls = std::min(facing / distance, 1.0f);
    return C3Vector(light.x * light.x, light.y * light.y, light.z * light.z) * falls;
}

/** The lamps of a list that may reach a box. */
void KeepReaching(std::vector<BuildingLamp>& kept, std::span<const BuildingLamp> lamps, const C3Vector& least, const C3Vector& most) {
    kept.clear();

    for (const BuildingLamp& lamp : lamps) {
        const C3Vector away = lamp.position - C3Vector::Min(C3Vector::Max(lamp.position, least), most);

        if (Dot(away, away) < lamp.reach * lamp.reach) {
            kept.push_back(lamp);
        }
    }
}

} // namespace

std::vector<BuildingLamp> BuildingLamps(std::span<const BuildingNewLight> rootLights, const BuildingGroup& group) {
    std::vector<BuildingLamp> lamps;
    lamps.reserve(group.newLights.size() + group.pointLights.size());

    for (const uint16_t number : group.newLights) {
        const BuildingNewLight& light = rootLights[number];
        const bool spot = light.type == BuildingNewLight::Kind::Spot;
        BuildingLamp lamp;

        if ((spot || light.type == BuildingNewLight::Kind::Point) && light.doodadSet == 0
            && SetPoint(lamp, light.innerColor, light.position, light.attenStart, light.attenEnd, light.intensity * light.intensityMultiplier) && (!spot || SetSpot(lamp, light))) {
            lamps.push_back(lamp);
        }
    }

    // Without sets all of them shine.
    std::span<const BuildingPointLight> points = group.pointLights;

    if (!group.pointLightSets.empty()) {
        points = points.subspan(group.pointLightSets.front().first, group.pointLightSets.front().count);
    }

    for (const BuildingPointLight& light : points) {
        BuildingLamp lamp;

        if (SetPoint(lamp, light.color, light.position, light.attenStart, light.attenEnd, light.intensity)) {
            lamps.push_back(lamp);
        }
    }

    return lamps;
}

C3Vector LampSquares(std::span<const BuildingLamp> lamps, const C3Vector& point, const C3Vector& normal) {
    C3Vector sum(0.0f, 0.0f, 0.0f);

    for (const BuildingLamp& lamp : lamps) {
        sum += LampSquare(lamp, point, normal);
    }

    return sum;
}

std::vector<CImVector> BuildingLampColors(std::span<const BuildingNewLight> rootLights, const BuildingGroup& group) {
    // The vertices of a file that follow one another are near one another: most of the lamps are far from all of a run of them.
    static constexpr size_t RUN = 128;
    const std::vector<BuildingLamp> lamps = BuildingLamps(rootLights, group);
    std::vector<CImVector> colors;
    std::vector<BuildingLamp> reaching;

    for (size_t first = 0; first < group.positions.size() && !lamps.empty(); first += RUN) {
        const size_t count = std::min(RUN, group.positions.size() - first);
        C3Vector least = group.positions[first];
        C3Vector most = least;

        for (const C3Vector& position : group.positions.subspan(first, count)) {
            least = C3Vector::Min(least, position);
            most = C3Vector::Max(most, position);
        }

        KeepReaching(reaching, lamps, least, most);

        for (size_t i = first; i < first + count && !reaching.empty(); i++) {
            const C3Vector squares = LampSquares(reaching, group.positions[i], group.normals[i]);

            if (squares.x <= 0.0f && squares.y <= 0.0f && squares.z <= 0.0f) {
                continue;
            }

            if (colors.empty()) {
                colors.resize(group.positions.size());
            }

            const C3Vector light = WithLamps(C3Vector(0.0f, 0.0f, 0.0f), squares);
            const auto half = [](float value) { return static_cast<uint8_t>(std::min(value * 127.5f + 0.5f, 255.0f)); };
            colors[i] = CImVector(half(light.z), half(light.y), half(light.x), 0);
        }
    }

    return colors;
}

bool HasLampsOfOtherSets(const BuildingRoot& root) {
    return std::ranges::any_of(root.newLights, [](const BuildingNewLight& light) { return light.doodadSet != 0; });
}

bool HasLampsOfOtherSets(const BuildingGroup& group) {
    return group.pointLightSets.size() > 1 && std::ranges::any_of(group.pointLightSets.subspan(1), [](const BuildingPointLightSet& set) { return set.count != 0; });
}
