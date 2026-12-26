#include "game/entities/units/UnitTracking.h"
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <windows.h>
#include "engine/console/ConsoleVar.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/math/C3Vector.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/CImVector.h"
#include "engine/math/cmath.h"
#include "engine/math/crandom.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/platform/TimeManager.h"
#include "engine/storm/storm.h"
#include "engine/ui/script/FrameScript.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/FactionTemplateRec.h"
#include "game/entities/game-objects/GameObjects.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/movement/MovementShared.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerCombat.h"
#include "game/entities/players/PlayerLoot.h"
#include "game/entities/players/PlayerSpells.h"
#include "game/entities/players/PlayerStance.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/players/PlayerTalk.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAnimation.h"
#include "game/entities/units/UnitFight.h"
#include "game/entities/units/UnitInteraction.h"
#include "game/entities/units/UnitMotion.h"
#include "game/entities/units/UnitMovePackets.h"
#include "game/entities/units/UnitMoves.h"
#include "game/entities/units/UnitNames.h"
#include "game/entities/units/UnitReactions.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/Units.h"
#include "game/entities/vehicles/UnitVehicles.h"
#include "game/spells/Spell_C.h"
#include "game/ui/abilities/SpellBookFrame.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/Types.h"
#include "game/ui/input/InputControl.h"
#include "game/world/World.h"
#include "game/world/shadows/ProjectTex.h"

static const float TRACKMOVE_THRESHOLD_DISTANCE = 4.5f;

WOWGUID Units::s_pendingInteractTarget;

WOWGUID Units::s_pendingSkinTarget;

WOWGUID Units::s_pendingUseObject;

WOWGUID Units::s_pendingLootTarget;

WOWGUID Units::s_pendingAttackTarget;

uint32_t Units::s_trackingType;

static float s_trackCursorMinSize = 0.5f;

static float s_trackCursorMaxSize = 0.75f;

static uint32_t s_trackCursorPeriod = 500;

float Units::s_trackingFacing;

C3Vector Units::s_trackingPosition;

float Units::s_trackingDirection;

float Units::s_unknown_CA11D0;

uint32_t Units::s_trackingStuckCount;

WOWGUID Units::s_trackingGUID;

uint32_t Units::s_trackingFlags;

static ClickToMoveActionInfo s_clickToMoveActions[TRACKTYPE_NUMTRACKTYPES] = {
    { 0, { 0, 0, 0 }, 0.0f, 0, 0, { 0, 0 } },
    { 0, { 0, 0, 0 }, 0.0f, 0, 0, { 0, 0 } },
    { 0, { 0, 0, 0 }, 0.0f, 0, 0, { 0, 0 } },
    { 1, { 0, 0, 0 }, 900.0f, 0, 0, { 0, 0 } },
    { 1, { 0, 0, 0 }, 0.0f, 1, 0, { 0, 0 } },
    { 1, { 0, 0, 0 }, 6400.0f, 1, 0, { 0, 0 } },
    { 1, { 0, 0, 0 }, 6400.0f, 1, 0, { 0, 0 } },
    { 1, { 0, 0, 0 }, 6400.0f, 1, 0, { 0, 0 } },
    { 1, { 0, 0, 0 }, 0.0f, 1, 1, { 0, 0 } },
    { 1, { 0, 0, 0 }, 6400.0f, 1, 0, { 0, 0 } },
    { 1, { 0, 0, 0 }, 6400.0f, 1, 0, { 0, 0 } },
    { 1, { 0, 0, 0 }, 0.0f, 1, 0, { 0, 0 } },
};

static float s_trackingTurnRate;

static float s_trackingInteractDistanceSq;

static float s_trackingInteractDistance;

static float s_trackingObjectRange;

static uint32_t s_trackingLastTime;

static C3Vector s_trackingStartPosition;

static float s_trackingStuckDistanceSq = 7.71604937e-06f;

static float s_trackingFollowDistance = 2.77777767f;

static float s_trackingFollowDistanceSq = 9.0f;

static float s_trackingTerrainDistanceSq = 0.25f;

static float s_trackingDefaultInteractDistanceSq = s_trackingFollowDistance * s_trackingFollowDistance;

void Units::RenderAutoTrackCursor(Unit unit) {
    if (unit->m_obj->m_guid != Units::s_activeMover || Units::s_trackingType == TRACKTYPE_NONE || (Units::s_trackingType != TRACKTYPE_MOVE && Units::s_trackingType != TRACKTYPE_ATTACK)) {
        return;
    }

    int32_t phase = OsGetAsyncTimeMs() % s_trackCursorPeriod;
    float size = (sinf(phase * TWO_PI / static_cast<int32_t>(s_trackCursorPeriod)) + 1.0f) * 0.5f * (s_trackCursorMaxSize - s_trackCursorMinSize) + s_trackCursorMinSize;
    C3Vector position = unit.State().m_movement->GetPosition(Units::s_trackingPosition);
    CAaBox box(C3Vector(position.x - size, position.y - size, position.z - size), C3Vector(position.x + size, position.y + size, position.z + size));
    C44Matrix matrix;
    unit->BuildSelectionRotMatrix(&matrix, &Units::s_trackingPosition);
    g_theGxDevicePtr->RsPush();

    if (unit->SetCircleRenderStates()) {
        CImVector color;
        color.b = 0x7F;
        color.g = 0xFF;
        color.r = 0xFF;
        color.a = 0xFF;
        ProjectTex::Render2d(box, color, &matrix, 0.5f, WORLD_QUERY_RENDER_MASK, PROJECT_TEX_DOODADS, 0.4f);
    }

    g_theGxDevicePtr->RsPop();
}

uint32_t Units::GetTrackingType() {
    return Units::s_trackingType;
}

float Units::GetTrackingTurn() {
    return Units::s_trackingFacing;
}

BOOL Units::IsAutoTracking(Unit unit) {
    return unit->m_obj->m_guid == Units::s_activeMover && Units::s_trackingType != TRACKTYPE_NONE;
}

bool Units::IsActiveMoverTracking(Unit unit, uint32_t typeMask) {
    if (Units::s_trackingType == TRACKTYPE_NONE) {
        return false;
    }

    return unit->m_obj->m_guid == Units::s_activeMover && ((1 << Units::s_trackingType) & typeMask);
}

void Units::TrackingMakeRelativeTo(Unit unit, const C44Matrix* transform, float facing) {
    if (unit->m_obj->m_guid != Units::s_activeMover) {
        return;
    }

    uint32_t type = Units::s_trackingType;

    if (type == TRACKTYPE_NONE) {
        return;
    }

    if (type == TRACKTYPE_MOVE) {
        Units::s_trackingPosition *= *transform;
        type = Units::s_trackingType;
    }

    if (type == TRACKTYPE_FACE || type == TRACKTYPE_MOVE_DIRECTION) {
        Units::s_trackingDirection = CMath::normalizeangle0to2pi_(Units::s_trackingDirection + facing);
    }
}

float Units::ComputeTrackingElevationAngle(const C3Vector& position, const C3Vector& target) {
    float dx = position.x - target.x;
    float dy = position.y - target.y;
    float dz = position.z - target.z;
    float scale = 1.0f / CMath::sqrt_(dz * dz + dy * dy + dx * dx);
    dx *= scale;
    dy *= scale;
    dz *= scale;

    if (fabs(dx) < 0.001f && fabs(dy) < 0.001f) {
        return target.z >= position.z ? -HALF_PI : HALF_PI;
    }

    return asin(dz);
}

bool Units::IsMovingToward(Unit unit, CGObject_C* unitptr) {
    STORM_ASSERT(unitptr);

    C3Vector position = unit->GetPosition();
    C3Vector targetPosition = unitptr->GetPosition();
    C3Vector delta(targetPosition.x - position.x, targetPosition.y - position.y, targetPosition.z - position.z);
    C3Vector direction = unit.State().m_movement->GetDirection();
    return direction.x * delta.x + direction.y * delta.y + direction.z * delta.z >= 0.0f;
}

void Units::ClearTrackingTarget(Unit unit, bool faceTarget, bool stopMovement) {
    if (unit->m_obj->m_guid != Units::s_activeMover || Units::s_trackingType == TRACKTYPE_NONE) {
        return;
    }

    if (Units::s_trackingType == TRACKTYPE_FOLLOW) {
        FrameScript_SignalEvent(SCRIPT_EVENT_AUTOFOLLOW_END, nullptr);
    }

    uint32_t time = OsGetAsyncTimeMs();

    if (faceTarget) {
        CGObject_C* target = ClntObjMgrObjectPtr(Units::s_trackingGUID, TYPE_OBJECT, __FILE__, __LINE__);

        if (target) {
            C3Vector targetPosition = target->GetPosition();
            C3Vector position = unit->GetPosition();
            Units::s_trackingFacing = CalculateFacingTo(&position, &targetPosition);
            CGInputControl::GetActive()->ToggleControlBit(INPUT_TRACKING_TURN, 1, time, 0);
        }
    }

    if (stopMovement) {
        if (s_clickToMoveActions[Units::s_trackingType].m_enabled) {
            Units::TrackingStopMove(unit, time);
        }

        CGInputControl::GetActive()->ToggleControlBit(INPUT_TRACKING_TURN, 0, time, 0);
        CGInputControl::GetActive()->ToggleControlBit(INPUT_TRACKING_PITCH, 0, time, 0);
    }

    Units::s_trackingGUID = WOWGUID();
    Units::s_unknown_CA11D0 = 0.0f;
    Units::s_trackingFlags = Units::TRACKING_FLAG_NONE;
    Units::s_trackingStuckCount = 0;
    Units::s_trackingType = TRACKTYPE_NONE;
}

void Units::HandlePendingTrackEvents(Unit unit) {
    STORM_ASSERT(Units::IsActiveMover(unit));

    if (Units::s_pendingAttackTarget) {
        if (ClntObjMgrObjectPtr(Units::s_pendingAttackTarget, TYPE_UNIT, __FILE__, __LINE__) && Units::IsActivePlayer(unit)) {
            Players::CombatModeEnter(Player::From(unit), Units::s_pendingAttackTarget, 0, 0);
        }

        Units::s_pendingAttackTarget = WOWGUID();
    } else if (Units::s_pendingLootTarget) {
        Unit other = Unit::Find(Units::s_pendingLootTarget);

        if (other && Units::IsActivePlayer(unit)) {
            Players::LootUnit(Player::From(unit), other, false);
        }

        Units::s_pendingLootTarget = WOWGUID();
    } else if (Units::s_pendingUseObject) {
        if (GameObject gameObject = GameObject::Find(Units::s_pendingUseObject)) {
            GameObjects::Use(gameObject);
        }

        Units::s_pendingUseObject = WOWGUID();
    } else if (Units::s_pendingSkinTarget) {
        // A creature, or the body of a player.
        CGObject_C* body = ClntObjMgrObjectPtr(Units::s_pendingSkinTarget, TYPE_OBJECT, __FILE__, __LINE__);

        if (body && Units::IsActivePlayer(unit)) {
            Players::HandleSkinning(Player::From(unit), body, false, false);
        }

        Units::s_pendingSkinTarget = WOWGUID();
    } else if (Units::s_pendingInteractTarget) {
        Unit other = Unit::Find(Units::s_pendingInteractTarget);

        if (other && Units::IsActivePlayer(unit)) {
            Players::HandleOnRightClick(Player::From(unit), other, false);
        }

        Units::s_pendingInteractTarget = WOWGUID();
    }
}

static void __stdcall EnableTrackingPitch(uint32_t time, float pitch) {
    CGInputControl::GetActive()->ToggleControlBit(INPUT_TRACKING_PITCH, 1, time, 0);
}

static void __stdcall DisableTrackingPitch(uint32_t time) {
    CGInputControl::GetActive()->ToggleControlBit(INPUT_TRACKING_PITCH, 0, time, 0);
}

bool Units::CanMoveTo(Unit unit, int32_t action, const C3Vector& position) {
    if (!s_clickToMoveActions[action].m_enabled || 0.0f == s_clickToMoveActions[action].m_stopDistanceSq) {
        return true;
    }

    C3Vector current = unit->GetPosition();
    float dx = position.x - current.x;
    float dy = position.y - current.y;
    float dz = position.z - current.z;

    if (dx * dx + dz * dz + dy * dy < s_clickToMoveActions[action].m_stopDistanceSq) {
        return true;
    }

    CGGameUI::DisplayError(ERR_AUTOFOLLOW_TOO_FAR);
    return false;
}

void Units::TrackingStopMove(Unit unit, uint32_t time) {
    if ((unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_FORCE_MOVEMENT) || Units::IsVehicleCurrentlyUnstoppable(unit)) {
        return;
    }

    CGInputControl::GetActive()->ToggleControlBit(INPUT_TRACKING_MOVE, 0, time, 0);

    if (CGInputControl::GetActive()->CanControl(unit) && (unit.State().m_movement->m_flags & MOVEMENTFLAG_MOVE_MASK)) {
        Units::s_trackingFlags |= TRACKING_FLAG_SELF_MOVE;
        unit.State().m_movement->OnMoveStopLocal(time);
        CGInputControl::GetActive()->UpdateMoveStopped();
        Units::s_trackingFlags &= ~TRACKING_FLAG_SELF_MOVE;
    }
}

bool Units::GetInteractDistanceOfAction(Unit unit, int32_t action, const WOWGUID& guid, float* distance) {
    if (!s_clickToMoveActions[action].m_enabled || s_clickToMoveActions[action].m_ignoreInteractRange) {
        return true;
    }

    float minRange;
    float maxRange;

    switch (action) {
        case TRACKTYPE_FOLLOW:
            *distance = s_trackingFollowDistanceSq;
            return true;

        case TRACKTYPE_MOVE:
            *distance = s_trackingTerrainDistanceSq;
            return true;

        case TRACKTYPE_INTERACT: {
            Unit other = Unit::Find(guid);

            if (other) {
                float range = other.Fields().unitFieldCombatreach * 0.5f + 2.0f;
                *distance = range * range;
            } else {
                *distance = s_trackingDefaultInteractDistanceSq;
            }

            return true;
        }

        case TRACKTYPE_LOOT:
        case TRACKTYPE_ATTACK: {
            Unit other = Unit::Find(guid);
            float range = other ? Units::GetMeleeRange(unit, other) - MELEE_COMBAT_REACH_OFFSET : MELEE_RANGE_MIN;
            *distance = range * range;
            return true;
        }

        case TRACKTYPE_USE_OBJECT:
            *distance = s_trackingObjectRange * s_trackingObjectRange;
            return true;

        case TRACKTYPE_SKIN: {
            CGObject_C* body = ClntObjMgrObjectPtr(guid, TYPE_OBJECT, __FILE__, __LINE__);

            if (!body) {
                return false;
            }

            int32_t spellId = CGSpellBook::GetSkinningSpell(body);

            if (!spellId) {
                return false;
            }

            Spell_C::GetSpellRange(unit, spellId, &minRange, &maxRange, body);
            break;
        }

        case TRACKTYPE_RANGED_ATTACK: {
            Unit other = Unit::Find(guid);

            if (!other) {
                return false;
            }

            Spell_C::GetSpellRange(unit, CGSpellBook::m_autoRangedSpell, &minRange, &maxRange, other.Object());
            break;
        }

        default:
            return false;
    }

    float range = maxRange * 0.9f;
    *distance = range * range;
    return true;
}

bool Units::ClickToMove(Unit unit, int32_t type, const WOWGUID* guid, const C3Vector* position, float facing) {
    if (unit->m_obj->m_guid == Units::s_activeMover && Units::s_trackingType != TRACKTYPE_NONE) {
        if (Units::s_trackingType == TRACKTYPE_FOLLOW) {
            FrameScript_SignalEvent(SCRIPT_EVENT_AUTOFOLLOW_END, nullptr);
        }

        OsGetAsyncTimeMs();
        Units::s_unknown_CA11D0 = 0.0f;
        Units::s_trackingGUID = WOWGUID();
        Units::s_trackingFlags = Units::TRACKING_FLAG_NONE;
        Units::s_trackingStuckCount = 0;
        Units::s_trackingType = TRACKTYPE_NONE;
    }

    if (!Units::CanMoveTo(unit, type, *position)) {
        return false;
    }

    STORM_ASSERT((type >= 0) && (type < TRACKTYPE_NUMTRACKTYPES));

    if (!Units::GetInteractDistanceOfAction(unit, type, *guid, &s_trackingInteractDistanceSq)) {
        return false;
    }

    Units::s_trackingType = type;
    s_trackingLastTime = OsGetAsyncTimeMs();
    s_trackingStartPosition = unit.State().m_movement->GetPosition(unit->GetPosition());
    Units::s_trackingDirection = facing;
    Units::s_trackingGUID = *guid;
    Units::s_trackingPosition = *position;
    s_trackingTurnRate = (unit.State().m_movement->m_moveFlags2 & MOVEFLAG2_FULL_SPEED_TURNING) ? unit.State().m_movement->m_turnRate : PI;
    Units::s_trackingStuckCount = 0;
    s_trackingInteractDistance = CMath::sqrt_(s_trackingInteractDistanceSq);
    Units::s_unknown_CA11D0 = 0.0f;

    if (0.0f == Units::s_forcedRunSpeed) {
        Units::s_forcedRunSpeed = unit.State().m_movement->m_runSpeed;
    }

    if ((Units::GetClientStandState(unit) != UNIT_STANDING) && (unit->m_obj->m_type & TYPE_PLAYER)) {
        Players::ChangeStandState(Player::From(unit), UNIT_STANDING);
    }

    return true;
}

bool Units::IsValidFollowTarget(Unit unit, Unit otherUnit) {
    if (!otherUnit || otherUnit == unit || !(otherUnit->m_obj->m_type & TYPE_PLAYER) || otherUnit.Fields().unitFieldCharmedby) {
        return false;
    }

    FactionTemplateRec* faction = g_factionTemplateDB.GetRecord(unit.Fields().unitFieldFactiontemplate);
    FactionTemplateRec* other = g_factionTemplateDB.GetRecord(otherUnit.Fields().unitFieldFactiontemplate);

    if (faction && other && faction->m_factionGroup != other->m_factionGroup) {
        return false;
    }

    return !Units::CanAttack(unit, otherUnit);
}

void Units::HandleTrackingMoveThreshold(Unit unit) {
    switch (Units::s_trackingType) {
        case TRACKTYPE_MOVE:
            Units::ClearTrackingTarget(unit, true, true);
            break;

        case TRACKTYPE_INTERACT:
            Units::s_pendingInteractTarget = Units::s_trackingGUID;
            Units::ClearTrackingTarget(unit, true, true);
            break;

        case TRACKTYPE_LOOT:
            Units::s_pendingLootTarget = Units::s_trackingGUID;
            Units::ClearTrackingTarget(unit, true, true);
            break;

        case TRACKTYPE_USE_OBJECT:
            Units::s_pendingUseObject = Units::s_trackingGUID;
            Units::ClearTrackingTarget(unit, true, true);
            break;

        case TRACKTYPE_SKIN:
            Units::s_pendingSkinTarget = Units::s_trackingGUID;
            Units::ClearTrackingTarget(unit, true, true);
            break;

        case TRACKTYPE_ATTACK:
        case TRACKTYPE_RANGED_ATTACK:
            Units::s_pendingAttackTarget = Units::s_trackingGUID;
            Units::ClearTrackingTarget(unit, true, true);
            break;

        default:
            Units::TrackingStopMove(unit, OsGetAsyncTimeMs());
            break;
    }
}

bool Units::SetTrackingTarget(Unit unit, const WOWGUID& target, int32_t type) {
    if (target == unit->m_obj->m_guid || unit->m_obj->m_guid != Units::s_activeMover) {
        return false;
    }

    CGObject_C* object = ClntObjMgrObjectPtr(target, TYPE_OBJECT, __FILE__, __LINE__);

    if (!object) {
        return false;
    }

    Unit other = Unit::From(object);

    switch (type) {
        case TRACKTYPE_SPELLPRECAST:
        case TRACKTYPE_SPELLCHANNEL:
        case TRACKTYPE_INTERACT:
            if (!(object->m_obj->m_type & TYPE_UNIT)) {
                return false;
            }

            break;

        case TRACKTYPE_FOLLOW:
            if (!Units::IsValidFollowTarget(unit, other)) {
                CGGameUI::DisplayError(ERR_INVALID_FOLLOW_TARGET);
                return false;
            }

            if (unit.Fields().unitFieldHealth <= 0) {
                CGGameUI::DisplayError(ERR_PLAYER_DEAD);
                return false;
            }

            if (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_STUNNED) {
                CGGameUI::DisplayError(ERR_GENERIC_STUNNED);
                return false;
            }

            if (unit.Fields().unitChannelSpell) {
                CGGameUI::DisplayError(ERR_TOOBUSYTOFOLLOW);
                return false;
            }

            break;

        case TRACKTYPE_LOOT:
        case TRACKTYPE_SKIN:
            if (!(object->m_obj->m_type & TYPE_CORPSE) && (!(object->m_obj->m_type & TYPE_UNIT) || other.Fields().unitFieldHealth > 0)) {
                return false;
            }

            break;

        default:
            return false;
    }

    if (unit.Fields().unitFieldHealth <= 0) {
        return false;
    }

    C3Vector position = object->GetPosition();

    if (!Units::ClickToMove(unit, type, &target, &position, 0.0f)) {
        return false;
    }

    if (type == TRACKTYPE_FOLLOW) {
        FrameScript_SignalEvent(SCRIPT_EVENT_AUTOFOLLOW_BEGIN, "%s", Units::GetUnitName(other, nullptr, 1));
    }

    return true;
}

bool Units::CTMFace(Unit unit, float facing) {
    if (!Units::CanAutoInteract(unit)) {
        return false;
    }

    C3Vector position = C3Vector();
    WOWGUID guid = WOWGUID();
    return Units::ClickToMove(unit, TRACKTYPE_FACE, &guid, &position, facing);
}

bool Units::CTMClickTerrain(Unit unit, const C3Vector& position) {
    if (!Units::CanAutoInteract(unit)) {
        return false;
    }

    WOWGUID guid = WOWGUID();
    return Units::ClickToMove(unit, TRACKTYPE_MOVE, &guid, &position, 0.0f);
}

bool Units::CTMInteractGO(Unit unit, const WOWGUID& guid, float range) {
    if (!Units::CanAutoInteract(unit)) {
        return false;
    }

    CGObject_C* object = ClntObjMgrObjectPtr(guid, TYPE_GAMEOBJECT, __FILE__, __LINE__);

    if (!object) {
        return false;
    }

    C3Vector position = object->GetPosition();

    if (!Units::ClickToMove(unit, TRACKTYPE_USE_OBJECT, &guid, &position, 0.0f)) {
        return false;
    }

    s_trackingObjectRange = range * 0.9f;
    return true;
}

void Units::TrackingStartMove(Unit unit, uint32_t time) {
    CGInputControl::GetActive()->ToggleControlBit(INPUT_TRACKING_MOVE, 1, time, 0);

    if (CGInputControl::GetActive()->CanControl(unit)) {
        Units::s_trackingFlags |= TRACKING_FLAG_SELF_MOVE;
        Units::OnMoveStartLocal(unit, time, 1);
        Units::s_trackingFlags &= ~TRACKING_FLAG_SELF_MOVE;
    }
}

void Units::TrackingSetPitch(Unit unit, uint32_t time, float pitch) {
    if (CGInputControl::GetActive()->CanControl(unit)) {
        Units::s_trackingFlags |= TRACKING_FLAG_SELF_MOVE;
        Units::OnSetPitchLocal(unit, time, pitch);
        Units::s_trackingFlags &= ~TRACKING_FLAG_SELF_MOVE;
    }
}

bool Units::CTMAttackUnit(Unit unit, Unit other) {
    int32_t modalSpell = 0;
    float range = other.Fields().unitFieldCombatreach + unit.Fields().unitFieldCombatreach + MELEE_COMBAT_REACH_OFFSET;

    if (range < MELEE_RANGE_MIN) {
        range = MELEE_RANGE_MIN;
    }

    C3Vector target = other->GetPosition();
    C3Vector position = unit->GetPosition();
    float dz = position.z - target.z;
    float dy = position.y - target.y;
    float dx = position.x - target.x;

    if (range * range > dx * dx + (dy * dy + dz * dz)) {
        C3Vector current = unit->GetPosition();
        return Units::CTMFace(unit, CalculateFacingTo(&current, &target));
    }

    if (unit.Fields().unitFieldHealth <= 0 || unit->m_obj->m_guid != Units::s_activeMover || !g_cvAutoInteract->m_intValue) {
        return false;
    }

    CAaBox box;
    box.b = target;
    box.t = target;

    static World::FacetData s_facets;

    s_facets.facets.SetCount(0);
    s_facets.facetIds.m_count = 0;

    if (World::GetFacets(&box, &s_facets, WORLD_QUERY_COLLISION_MASK, nullptr) && s_facets.facets.m_count) {
        const C4Plane& plane = s_facets.facets.m_data[0].plane;
        target.z = -((plane.n.y * target.y + plane.n.x * target.x + plane.d) / plane.n.z);
    }

    if (Units::IsActivePlayer(unit)) {
        modalSpell = GetModalNextSpell();
    }

    WOWGUID guid = other->m_obj->m_guid;
    return Units::ClickToMove(unit, modalSpell != 0 ? TRACKTYPE_RANGED_ATTACK : TRACKTYPE_ATTACK, &guid, &target, 0.0f);
}

void Units::SetTrackingDirection(Unit unit, const C3Vector& direction) {
    if (!Units::CanAutoInteract(unit)) {
        return;
    }

    C3Vector none = C3Vector();

    if (!Units::CanMoveTo(unit, TRACKTYPE_MOVE_DIRECTION, none)) {
        return;
    }

    C3Vector dir = direction;
    float scale = 1.0f / CMath::sqrt_(dir.y * dir.y + dir.x * dir.x + dir.z * dir.z);
    dir.x *= scale;
    dir.y *= scale;
    dir.z *= scale;

    bool flying = (unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK) != 0;
    float up = fabs((dir.x + dir.y) * 0.0f + dir.z);

    if (flying) {
        float pitch = 0.0f;

        if (up > 0.86602f) {
            pitch = CopySign(HALF_PI, dir.z);
        } else if (up > 0.17364f) {
            pitch = asin(dir.z);
        }

        Units::OnSetPitchLocal(unit, OsGetAsyncTimeMs(), pitch);
    }

    C3Vector current = unit->GetPosition();
    C3Vector target;
    target.x = current.x + dir.x;
    target.y = current.y + dir.y;
    target.z = current.z + dir.z;

    C3Vector position = unit->GetPosition();
    float facing = CalculateFacingTo(&position, &target);
    C3Vector zero = C3Vector();
    WOWGUID guid = WOWGUID();
    Units::ClickToMove(unit, TRACKTYPE_MOVE_DIRECTION, &guid, &zero, facing);
}

bool Units::HandleTrackingPitch(Unit unit, float targetZ, float z, float pitch, float maxStep, uint32_t time, bool* overshoot) {
    int32_t liquidType;
    int32_t liquidFlags;

    if (z < targetZ && World::QueryObjectLiquid(unit->m_worldObject, &liquidType, &targetZ, &liquidFlags) && targetZ > z && fabs(targetZ - z - unit.State().m_movement->m_collisionHeight * 0.75f) < 0.001f) {
        if (0.0f != Units::GetPitch(unit)) {
            EnableTrackingPitch(time, 0.0f);
            Units::TrackingSetPitch(unit, time, 0.0f);
        }

        return false;
    }

    CGInputControl::GetActive()->ToggleControlBit(INPUT_TRACKING_PITCH, 1, time, 0);

    float current = unit.State().m_movement->GetPitch();

    if (fabs(pitch - current) < 0.001f) {
        return false;
    }

    float newPitch = pitch;

    if (pitch <= current) {
        float step = current - maxStep;

        if (step > newPitch) {
            newPitch = step;
        }
    } else {
        float step = current + maxStep;

        if (step < newPitch) {
            newPitch = step;
        }
    }

    Units::TrackingSetPitch(unit, time, newPitch);
    *overshoot = fabs(newPitch - pitch) > 0.39269909f;
    return true;
}

void Units::TrackingSetTurn(Unit unit, uint32_t time, float facing) {
    STORM_ASSERT(Units::IsActiveMover(unit));

    if (CGInputControl::GetActive()->CanControl(unit)) {
        Units::s_trackingFlags |= TRACKING_FLAG_SELF_MOVE;
        Units::OnSetRawFacingLocal(unit, time, unit.State().m_movement->GetRawFacing(facing));
        Units::s_trackingFlags &= ~TRACKING_FLAG_SELF_MOVE;
    }
}

bool Units::HandleTrackingFacing(Unit unit, float facing, float maxTurn, uint32_t time) {
    Units::s_trackingFacing = facing;
    CGInputControl::GetActive()->ToggleControlBit(INPUT_TRACKING_TURN, 1, time, 0);

    float delta = CMath::normalizeangle0to2pi_(facing - unit->GetFacing());

    if (fabs(delta) < 0.001f || fabs(delta - TWO_PI) < 0.001f) {
        return false;
    }

    CMovementShared* movement = unit.State().m_movement;

    if (movement->m_moveFlags2 & MOVEFLAG2_FULL_SPEED_TURNING) {
        s_trackingTurnRate = movement->m_turnRate;
    } else if (PI == s_trackingTurnRate) {
        s_trackingTurnRate = (delta <= 2.0943952f || delta >= 4.1887903f ? 800.0f : 1200.0f) * DEG_TO_RAD;
    }

    float turn = delta <= PI ? delta : TWO_PI - delta;

    if (maxTurn <= turn) {
        turn = maxTurn;
    }

    float newFacing = delta <= PI ? unit->GetFacing() + turn : unit->GetFacing() - turn;
    Units::TrackingSetTurn(unit, time, CMath::normalizeangle0to2pi_(newFacing));
    return true;
}

void Units::HandleTracking(Unit unit, float drunkness, float turnOffset) {
    C3Vector target = C3Vector();
    bool useTarget = true;
    bool stuck = false;

    switch (Units::s_trackingType) {
        case TRACKTYPE_FACE:
        case TRACKTYPE_MOVE_DIRECTION:
            useTarget = false;
            break;

        case TRACKTYPE_MOVE:
        case TRACKTYPE_ATTACK:
            target = unit.State().m_movement->GetPosition(Units::s_trackingPosition);
            break;

        default: {
            CGObject_C* object = ClntObjMgrObjectPtr(Units::s_trackingGUID, TYPE_OBJECT, __FILE__, __LINE__);

            if (!object) {
                Units::ClearTrackingTarget(unit, false, true);
                return;
            }

            if (object->m_obj->m_type & TYPE_UNIT) {
                Unit other = Unit::From(object);

                if ((other.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_ON_TAXI) || (other.Fields().unitFieldHealth <= 0 && Units::s_trackingType != TRACKTYPE_SKIN && Units::s_trackingType != TRACKTYPE_LOOT)) {
                    Units::ClearTrackingTarget(unit, false, true);
                    return;
                }
            }

            target = object->GetPosition();
            break;
        }
    }

    C3Vector position = unit->GetPosition();
    C3Vector start = unit.State().m_movement->GetPosition(s_trackingStartPosition);
    s_trackingStartPosition = unit->GetRawPosition();

    float dx = position.x - target.x;
    float dy = position.y - target.y;
    float dz = position.z - target.z;
    float distSq2 = dx * dx + dy * dy;
    float distSq3 = dz * dz + distSq2;
    float distSq = ((unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK) || (Units::GetCanFly(unit))) ? distSq3 : distSq2;

    if (s_clickToMoveActions[Units::s_trackingType].m_enabled && 0.0f != s_clickToMoveActions[Units::s_trackingType].m_stopDistanceSq && !(distSq < s_clickToMoveActions[Units::s_trackingType].m_stopDistanceSq)) {
        Units::ClearTrackingTarget(unit, false, true);
        return;
    }

    float speedScale = unit.State().m_movement->GetBaseSpeed(0) * 0.14285715f < 1.0f ? 1.0f : unit.State().m_movement->GetBaseSpeed(0) * 0.14285715f;

    if (s_clickToMoveActions[Units::s_trackingType].m_enabled && (Units::s_trackingFlags & TRACKING_FLAG_FACING_REACHED)) {
        switch (Units::s_trackingType) {
            case TRACKTYPE_FACE:
            case TRACKTYPE_FOLLOW:
            case TRACKTYPE_INTERACT:
            case TRACKTYPE_MOVE_DIRECTION:
                break;

            default: {
                float sx = start.x - target.x;
                float sy = start.y - target.y;
                float sz = start.z - target.z;

                if (sx * sx + sy * sy + sz * sz < distSq3) {
                    stuck = true;

                    if (++Units::s_trackingStuckCount >= 5) {
                        Units::ClearTrackingTarget(unit, false, true);
                        return;
                    }
                }

                break;
            }
        }
    }

    uint32_t time = OsGetAsyncTimeMs();
    float elapsed = fabs(static_cast<float>(time - s_trackingLastTime)) * 0.001f;
    s_trackingLastTime = time;

    float facingTo = CMath::normalizeangle0to2pi_(useTarget ? CalculateFacingTo(&position, &target) : Units::s_trackingDirection);
    float desired = facingTo;
    bool moving = false;

    if (drunkness > 0.0f) {
        moving = true;

        if ((unit.State().m_movement->m_flags & MOVEMENTFLAG_HORIZONTAL_MOVE_MASK) && (Units::s_trackingFlags & TRACKING_FLAG_FACING_REACHED)) {
            desired = unit->GetFacing() + turnOffset;
        }
    }

    bool turning = Units::HandleTrackingFacing(unit, desired, static_cast<float>(fmod(static_cast<double>(s_trackingTurnRate * elapsed), 6.283185307179586)), time);

    if (!turning) {
        CGInputControl::GetActive()->ToggleControlBit(INPUT_TRACKING_TURN, 0, time, 0);

        if (Units::s_trackingType == TRACKTYPE_FACE) {
            Units::ClearTrackingTarget(unit, false, true);
            return;
        }

        Units::s_trackingFlags |= TRACKING_FLAG_FACING_REACHED;
    } else if (moving && Units::s_trackingType == TRACKTYPE_FOLLOW && CRandom::ufloat_(g_rndSeed) * drunkness < 0.07f) {
        Units::s_trackingFlags &= ~TRACKING_FLAG_FACING_REACHED;
    }

    bool overshoot = false;
    float pitchStep = static_cast<float>(fmod(static_cast<double>(elapsed * PI), 6.283185307179586));
    bool pitching = false;
    uint32_t moveFlags = unit.State().m_movement->m_flags;

    if ((moveFlags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK) && useTarget && s_trackingStuckDistanceSq < distSq3) {
        float pitch;

        if (moving && (moveFlags & MOVEMENTFLAG_MOVE_MASK) && (Units::s_trackingFlags & TRACKING_FLAG_PITCH_REACHED)) {
            pitch = Units::GetPitch(unit) + turnOffset;
        } else {
            pitch = Units::ComputeTrackingElevationAngle(target, position);
        }

        pitching = Units::HandleTrackingPitch(unit, target.z, position.z, pitch, pitchStep, time, &overshoot);

        if (!pitching) {
            DisableTrackingPitch(time);
            Units::s_trackingFlags |= TRACKING_FLAG_PITCH_REACHED;
        }
    }

    if (!s_clickToMoveActions[Units::s_trackingType].m_enabled) {
        return;
    }

    if (moving && (Units::s_trackingFlags & TRACKING_FLAG_FACING_REACHED)) {
        float diff = CMath::normalizeangle0to2pi_(facingTo - unit->GetFacing());

        if (diff > 2.7925267f && diff < 3.8397243f) {
            Units::ClearTrackingTarget(unit, false, true);
            return;
        }
    }

    if ((unit.State().m_movement->m_flags & MOVEMENTFLAG_MOVE_MASK) && !turning && !pitching && s_clickToMoveActions[Units::s_trackingType].m_detectStuck) {
        float mx = position.x - start.x;
        float my = position.y - start.y;
        float mz = position.z - start.z;

        if (mx * mx + my * my + mz * mz < s_trackingStuckDistanceSq) {
            stuck = true;

            if (++Units::s_trackingStuckCount >= 5) {
                Units::ClearTrackingTarget(unit, false, true);
                return;
            }
        }
    }

    if (!s_clickToMoveActions[Units::s_trackingType].m_ignoreInteractRange) {
        float range = s_trackingInteractDistance;

        if (Units::s_trackingType == TRACKTYPE_MOVE) {
            range = (unit.State().m_movement->GetBaseSpeed(0) * 0.14285715f < 1.0f ? 1.0f : unit.State().m_movement->GetBaseSpeed(0) * 0.14285715f) * range;
        }

        if (!(range * range < distSq)) {
            Units::HandleTrackingMoveThreshold(unit);
            return;
        }
    }

    if (!stuck) {
        Units::s_trackingStuckCount = 0;
    }

    static float s_flightAngleCos = cos(0.7853981852531433);

    if (!pitching && useTarget && !(unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK) && (Units::GetCanFly(unit))) {
        C3Vector dir;
        dir.x = target.x - position.x;
        dir.y = target.y - position.y;
        dir.z = target.z - position.z;

        if (dir.SquaredMag() > 2.0f) {
            dir.Normalize();

            if (fabs((dir.y + dir.x) * 0.0f + dir.z) > s_flightAngleCos) {
                unit.State().m_movement->OnFlightLocal(time, 1);
                Units::s_flightStatusTime = time;
                return;
            }
        }
    }

    float speed;

    if (unit.State().m_movement->m_flags & MOVEMENTFLAG_WALKING) {
        speed = unit.State().m_movement->m_walkSpeed;
    } else {
        speed = unit.State().m_movement->m_runSpeed;
    }

    BOOL canMove = (!pitching || !overshoot) && Units::CanMove(unit) && Units::IsActiveMover(unit) && unit.Fields().unitFieldHealth > 0 && !Units::IsOnSpline(unit) && !Units::AnimSuppressesMovement(unit);

    if (canMove == static_cast<int32_t>(unit.State().m_movement->m_flags & MOVEMENTFLAG_MOVE_MASK)) {
        return;
    }

    if (!canMove) {
        Units::TrackingStopMove(unit, time);
        return;
    }

    float scale = speed * 0.14285715f;

    if (scale < 1.0f) {
        scale = 1.0f;
    }

    scale *= TRACKMOVE_THRESHOLD_DISTANCE;

    if (Units::s_trackingType != TRACKTYPE_FOLLOW || scale * scale <= distSq3) {
        Units::TrackingStartMove(unit, time);
    }
}

CVar* Units::s_cvPathingDistTolerance;
