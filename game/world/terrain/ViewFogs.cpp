#include "game/world/terrain/ViewFogs.h"

#include <algorithm>
#include <numeric>
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/Gx.h"
#include "engine/math/C3Vector.h"
#include "engine/math/CImVector.h"
#include "game/world/lighting/DayNight.h"
#include "game/world/lighting/DayNight__DNInfo.h"

namespace {

/// A fog of the client for programs with a fog of their own: a straight line between two distances, raised to a power, of one colour.
ModernPrograms::GroundFog MakeOlderFog(const DNFogInfo& line, const CImVector& color) {
    const C3Vector value(color);
    const ModernPrograms::GroundVector3 colour = { value.x, value.y, value.z };
    ModernPrograms::GroundFog fog;
    fog.older = true;
    fog.olderPower = line.density;
    fog.start = line.start;
    fog.end = line.end;
    fog.nearColour = colour;
    fog.farColour = colour;
    fog.lowNearColour = colour;
    fog.lowFarColour = colour;
    return fog;
}

GroundFogList One(const ModernPrograms::GroundFog& fog) {
    GroundFogList list;
    list.fogs[0] = fog;
    list.count = 1;
    return list;
}

} // namespace

GroundFogList MakeViewFogs() {
    const DayNight::DNInfo& info = *DayNight::GetInfo();

    if (!g_theGxDevicePtr->MasterEnable(GxMasterEnable_Fog)) {
        return One({});
    }

    const float part = DayNight::FogPartOfPlace();

    if (part > 0.0f) {
        // From inside of a room the client sees what is outside through the distances of the fog of the room, in the colour of the place.
        return MixGroundFogs(MakeGroundFogs(DayNight::State(), info.farClip), MakeOlderFog(info.fogGroup, info.fog.color), 1.0f - part);
    }

    return One(MakeOlderFog(info.fog, info.fog.color));
}

GroundFogList MakeRoomFogs() {
    const DayNight::DNInfo& info = *DayNight::GetInfo();

    if (!g_theGxDevicePtr->MasterEnable(GxMasterEnable_Fog)) {
        return {};
    }

    const float part = DayNight::FogPartOfPlace();

    if (part >= 1.0f) {
        return {};
    }

    if (part <= 0.0f) {
        return One(MakeOlderFog(info.fogInterior, info.fogInterior.color));
    }

    GroundFogList list = MixGroundFogs(MakeGroundFogs(DayNight::State(), info.farClip), MakeOlderFog(info.fogGroup, info.fogGroup.color), 1.0f - part);
    const std::span<ModernPrograms::GroundFog> fogs = std::span(list.fogs).first(list.count);
    const float sum = std::accumulate(fogs.begin(), fogs.end(), 0.0f, [](float before, const ModernPrograms::GroundFog& fog) { return before + fog.weight; });
    std::ranges::for_each(fogs, [sum](ModernPrograms::GroundFog& fog) { fog.weight = sum > 0.0f ? fog.weight / sum : 0.0f; });
    return list;
}
