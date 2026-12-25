#include "game/world/lighting/PlayerLamp.h"
#include <cmath>
#include "engine/console/ConsoleVar.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/players/Player_C.h"
#include "game/world/WorldParam.h"

namespace {

/// Measured on pictures of the newer client. It keeps its distance to the feet however far the camera is.
constexpr float AHEAD = 1.15f;
constexpr float ABOVE = 3.2f;

bool s_stands = false;
C3Vector s_feet;
float s_facing = 0.0f;

/// The feet of the character and the way the lamp is held.
bool FindBearer(C3Vector& feet, float& facing) {
    const CGPlayer_C* const player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (player) {
        feet = player->GetPosition();
        // Whether the newer client holds it before the character or before the camera is not known.
        facing = player->GetRenderFacing();
        return true;
    }

    feet = s_feet;
    facing = s_facing;
    return s_stands;
}

} // namespace

bool PlayerLamp::Find(C3Vector& place) {
    float facing = 0.0f;

    if (!CWorldParam::cvar_modernPlayerLamp->m_intValue || !FindBearer(place, facing)) {
        return false;
    }

    place.x += AHEAD * std::cos(facing);
    place.y += AHEAD * std::sin(facing);
    place.z += ABOVE;
    return true;
}

void PlayerLamp::StandAt(const C3Vector& feet, float facing) {
    s_stands = true;
    s_feet = feet;
    s_facing = facing;
}
