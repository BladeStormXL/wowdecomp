#include "game/world/visibility/PlaceFogDraw.h"

#include <algorithm>
#include <cmath>
#include "engine/console/ConsoleVar.h"
#include "engine/console/Types.h"
#include "engine/models/M2Light.h"
#include "engine/models/M2PlaceFogs.h"
#include "engine/models/M2Scene.h"
#include "game/world/World.h"
#include "game/world/lighting/MapLight.h"
#include "game/world/map/CMap.h"
#include "game/world/terrain/SeenFogs.h"
#include "game/world/terrain/ViewFogs.h"

namespace {

CVar* s_placeFogs;

ModernPrograms::Vector3 Values(const C3Vector& value) {
    return { value.x, value.y, value.z };
}

/// The fogs of the view that is drawn now, and those of its rooms.
class ViewPlaceFogs final : public M2PlaceFogs {
    public:
    M2DepthFog At(const C3Vector& place, const C3Vector& eye, float depth, bool inRoom) const override;

    SeenFogs view;
    SeenFogs rooms;
    bool hasRooms = false;
    bool isOpen = false;
};

ViewPlaceFogs s_fogs;

/// Under this depth, in yards, the way to a place may be all across the view: it says nothing of how its depth and its distance go together.
constexpr float LEAST_DEPTH = 1.0f;
/// What is left falls by this for a yard at least: a line needs an end.
constexpr float LEAST_FALL = 1.0e-6f;

M2DepthFog ViewPlaceFogs::At(const C3Vector& place, const C3Vector& eye, float depth, bool inRoom) const {
    const C3Vector fromEye = place - eye;
    const SeenFog seen = (inRoom && this->hasRooms ? this->rooms : this->view).At(Values(fromEye), place.z);
    const float distance = std::sqrt(fromEye.x * fromEye.x + fromEye.y * fromEye.y + fromEye.z * fromEye.z);
    // A yard of depth is this many yards of the way there.
    const float yards = depth > LEAST_DEPTH ? distance / depth : 1.0f;
    const float fall = std::max(-seen.change * yards, LEAST_FALL);
    M2DepthFog fog;
    fog.color = C3Vector(seen.colour.x, seen.colour.y, seen.colour.z);
    fog.end = depth + seen.left / fall;
    fog.start = fog.end - 1.0f / fall;
    return fog;
}

uint8_t Byte(float value) {
    return static_cast<uint8_t>(std::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
}

} // namespace

void PlaceFogDraw::Register() {
    s_placeFogs = CVar::Register("modernPlaceFogs", "Particles, ribbons and the ground past the far clip have the fogs of the newer client, as what is near them (0-1)", CVAR_FLAGS::CVAR_ARCHIVE, "1", nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
}

void PlaceFogDraw::Open() {
    CM2Scene* const scene = World::s_m2Scene;
    s_fogs.isOpen = false;

    if (CMap::DrawsNewer() && s_placeFogs && s_placeFogs->m_intValue) {
        // The sun the ground is given.
        CM2Lighting lighting(C3Vector(0.0f, 0.0f, 0.0f));
        lighting.AddLight(&CMap::s_mapLight->light);
        C3Vector direction, ambient, diffuse, specular;
        lighting.GetSunLight(direction, ambient, diffuse, specular);
        const GroundFogList rooms = MakeRoomFogs();
        s_fogs.view = SeenFogs(MakeViewFogs(), Values(direction));
        s_fogs.hasRooms = rooms.count > 0;
        s_fogs.rooms = SeenFogs(rooms, Values(direction));
        s_fogs.isOpen = s_fogs.view.Hides() || s_fogs.rooms.Hides();
    }

    if (scene) {
        scene->m_placeFogs = s_fogs.isOpen ? &s_fogs : nullptr;
    }
}

bool PlaceFogDraw::IsOpen() {
    return s_fogs.isOpen && s_fogs.view.Hides();
}

CImVector PlaceFogDraw::FarColour(const C3Vector& place) {
    const SeenFog seen = s_fogs.view.At(Values(place - CWorldScene::s_activeWorldView), place.z);
    CImVector colour;
    colour.r = Byte(seen.colour.x);
    colour.g = Byte(seen.colour.y);
    colour.b = Byte(seen.colour.z);
    colour.a = 0xFF;
    return colour;
}
