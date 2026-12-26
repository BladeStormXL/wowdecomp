#include "game/world/lighting/PlayerLamp.h"
#include <algorithm>
#include <cmath>
#include "engine/console/ConsoleVar.h"
#include "engine/math/geometry/CAaSphere.h"
#include "engine/models/M2Model.h"
#include "engine/models/ModelFilePrograms.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "engine/math/C3Vector.h"
#include "game/entities/players/Player.h"
#include "game/world/WorldParam.h"
#include "game/world/map/CMap.h"

namespace {

/// Measured on pictures of the newer client. It keeps its distance to the feet however far the camera is.
constexpr float AHEAD = 1.15f;
constexpr float ABOVE = 3.2f;

bool s_stands = false;
C3Vector s_feet;
float s_facing = 0.0f;
CM2Model* s_body = nullptr;

/// The feet of the character and the way the lamp is held.
bool FindBearer(C3Vector& feet, float& facing) {
    Player const player = ClntObjMgrGetActivePlayerObj();

    if (player) {
        feet = player->GetPosition();
        // Whether the newer client holds it before the character or before the camera is not known. Not the way the body is drawn, which
        // turns when the character steps aside.
        facing = player->GetFacing();
        return true;
    }

    feet = s_feet;
    facing = s_facing;
    return s_stands;
}

bool IsLit() {
    return CMap::DrawsNewer() && CWorldParam::cvar_modernPlayerLamp->m_intValue;
}

CM2Model* FindBody() {
    const CGPlayer_C* const player = IsLit() ? ClntObjMgrGetActivePlayerObj() : nullptr;
    return player ? player->GetObjectModel() : IsLit() ? s_body : nullptr;
}

/// Widens a ball so that it holds what is drawn of a model and of all that hangs from it. The first one with bounds sets its middle.
/// One that is not drawn may stand where it stood long ago.
bool AddModel(CM2Model& model, CAaSphere& ball) {
    bool isDrawn = ModelFilePrograms::IsTaken(model);
    const CAaSphere own = model.GetCurrentBoundingSphere();

    if (isDrawn && own.r > 0.0f) {
        if (ball.r > 0.0f) {
            const C3Vector away = own.c - ball.c;
            ball.r = std::max(ball.r, std::sqrt(away.x * away.x + away.y * away.y + away.z * away.z) + own.r);
        } else {
            ball = own;
        }
    }

    for (CM2Model* attached = model.m_attachList; attached; attached = attached->m_attachNext) {
        isDrawn |= AddModel(*attached, ball);
    }

    return isDrawn;
}

} // namespace

bool PlayerLamp::Find(C3Vector& place) {
    float facing = 0.0f;

    if (!IsLit() || !::FindBearer(place, facing)) {
        return false;
    }

    place.x += AHEAD * std::cos(facing);
    place.y += AHEAD * std::sin(facing);
    place.z += ABOVE;
    return true;
}

const CM2Model* PlayerLamp::FindBearer() {
    return FindBody();
}

bool PlayerLamp::FindBearer(CAaSphere& ball) {
    CM2Model* const body = FindBody();
    ball.r = 0.0f;

    if (!body || !AddModel(*body, ball) || !(ball.r > 0.0f)) {
        return false;
    }

    constexpr float WIDER = 1.25f;
    constexpr float MORE = 0.5f;
    ball.r = ball.r * WIDER + MORE;
    return true;
}

void PlayerLamp::StandAt(const C3Vector& feet, float facing, CM2Model* body) {
    s_stands = true;
    s_feet = feet;
    s_facing = facing;
    s_body = body;
}
