#include "game/entities/units/UnitMotion.h"
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <windows.h>
#include "engine/base/CDataStore.h"
#include "engine/console/ConsoleVar.h"
#include "engine/math/C33Matrix.h"
#include "engine/math/C3Vector.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/cmath.h"
#include "engine/models/M2Model.h"
#include "engine/models/data/ModelData.h"
#include "engine/platform/TimeManager.h"
#include "engine/storm/storm.h"
#include "game/data/cache/CreatureStats.h"
#include "game/data/cache/CreatureStats_C.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/CreatureMovementInfoRec.h"
#include "game/data/records/CreatureSoundDataRec.h"
#include "game/data/records/EmotesRec.h"
#include "game/data/records/VehicleRec.h"
#include "game/data/records/VehicleSeatRec.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/movement/Movement_C.h"
#include "game/entities/movement/SplineMove.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/players/Players.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAnimation.h"
#include "game/entities/units/UnitAppearance.h"
#include "game/entities/units/UnitBehaviour.h"
#include "game/entities/units/UnitEffects.h"
#include "game/entities/units/UnitFacing.h"
#include "game/entities/units/UnitFight.h"
#include "game/entities/units/UnitInteraction.h"
#include "game/entities/units/UnitLook.h"
#include "game/entities/units/UnitMount.h"
#include "game/entities/units/UnitMoves.h"
#include "game/entities/units/UnitSound.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/UnitTracking.h"
#include "game/entities/units/Units.h"
#include "game/entities/vehicles/UnitVehicles.h"
#include "game/entities/vehicles/VehiclePassenger_C.h"
#include "game/entities/vehicles/Vehicle_C.h"
#include "game/network/Types.h"
#include "game/sound/SoundInterface2.h"
#include "game/ui/abilities/SpellBookFrame.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/ui/input/InputControl.h"
#include "game/ui/support/Tutorial.h"
#include "game/world/World.h"
#include "game/world/camera/Camera.h"
#include "game/world/camera/VehicleCamera_C.h"
#include "game/world/map/CMap.h"
#include "game/world/time/FrameTime.h"

VehicleSeatRec* Units::s_vehiclePassengerCameraSeat;

VehicleRec* Units::s_vehiclePassengerCameraVehicle;

uint32_t Units::s_vehiclePassengerCameraActive;

uint32_t Units::s_flightStatusTime;

void Units::SmoothFacingAngle(Unit unit, float facing) {
    float target = unit.State().m_facing->m_smoothTarget.m_value;

    if (target + PI < unit.State().m_facing->m_renderFacing) {
        target = target + TWO_PI;
    } else if (target - PI > unit.State().m_facing->m_renderFacing) {
        target = target - TWO_PI;
    }

    if (unit.State().m_facing->m_renderFacing + 1.5704823f < target) {
        unit.State().m_facing->m_renderFacing = target - 1.5704823f;
    } else if (unit.State().m_facing->m_renderFacing - 1.5704823f > target) {
        unit.State().m_facing->m_renderFacing = target + 1.5704823f;
    }

    float render = CMath::normalizeAnglePi(unit.State().m_facing->m_renderFacing);
    unit.State().m_facing->m_renderFacing = render;

    if (facing + PI < render) {
        facing = facing + TWO_PI;
    } else if (facing - PI > render) {
        facing = facing - TWO_PI;
    }

    float elapsed = CGWorldFrame::GetActive()->m_elapsedSec;
    float k = elapsed * 20.0f;
    float damping = 1.0f / (k + (k * k * k * 0.235f + k * k * 0.48f) + 1.0f);
    float offset = unit.State().m_facing->m_renderFacing - facing;
    float change = elapsed * (offset * 20.0f + unit.State().m_facing->m_facingVelocity);
    unit.State().m_facing->m_renderFacing = (offset + change) * damping + facing;
    unit.State().m_facing->m_facingVelocity = damping * (unit.State().m_facing->m_facingVelocity - 20.0f * change);
    unit.State().m_facing->m_renderFacing = facing * (1.0f - unit.State().m_facing->m_facingBlend) + unit.State().m_facing->m_renderFacing * unit.State().m_facing->m_facingBlend;
}

float CalculateFacingTo(const C3Vector* from, const C3Vector* to) {
    float dx = to->x - from->x;
    float dy = to->y - from->y;

    if (2.3841858e-7f <= fabsf(dx)) {
        if (fabsf(dy) < 2.3841858e-7f) {
            return from->x <= to->x ? 0.0f : PI;
        }

        return static_cast<float>(atan2(dy, dx));
    }

    return 0.0f <= dy ? HALF_PI : 1.5f * PI;
}

void Units::PropagateSmoothFacing(Unit unit, float facing) {
    STORM_ASSERT(Units::IsVehicle(unit));

    for (CPassenger* passenger = unit.State().m_vehicle->m_passengers.Head(); passenger; passenger = unit.State().m_vehicle->m_passengers.Next(passenger)) {
        Unit passengerUnit = Unit::Find(*passenger->m_ownerGuid);
        STORM_ASSERT(passengerUnit);
        Units::UpdateSmoothFacing(passengerUnit, &facing);
    }
}

void CSmoothAngle::Chase(const float* target, float rate, float elapsed) {
    float k = rate * elapsed;
    float damping = 1.0f / (k + (k * k * k * 0.235f + k * k * 0.48f) + 1.0f);
    float offset = this->m_value - *target;
    float change = elapsed * (offset * rate + this->m_velocity);
    this->m_value = (offset + change) * damping + *target;
    this->m_velocity = (this->m_velocity - rate * change) * damping;
}

void Units::UpdateSmoothFacing(Unit unit, float* facingOffset) {
    float facing = unit.State().m_movement->GetRawFacing();

    if (unit->m_obj->m_guid == Units::s_activeMover) {
        unit.State().m_facing->m_smoothTarget.m_value = facing;
        unit.State().m_facing->m_smoothTarget.m_velocity = 0.0f;

        if ((unit.State().m_movement->m_flags & MOVEMENTFLAG_TURN_MASK) || CGInputControl::GetActive()->CameraCanTurnPlayer()) {
            unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_TURNING_OR_CAMERA_CONTROL;
        } else {
            unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_TURNING_OR_CAMERA_CONTROL;
            unit.State().m_facing->m_lastTurnTimeMs = OsGetAsyncTimeMs();
        }

        if ((unit.State().m_movement->m_flags & MOVEMENTFLAG_TURN_MASK) || CGInputControl::GetActive()->IsMouseDragMoving()) {
            unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_TURNING_OR_MOUSE_DRAG;
        } else {
            unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_TURNING_OR_MOUSE_DRAG;
        }

        if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec) {
            if (facingOffset) {
                Units::PropagateSmoothFacing(unit, unit.State().m_facing->m_smoothTarget.m_value + *facingOffset);
            } else {
                Units::PropagateSmoothFacing(unit, Units::GetSmoothFacing(unit));
            }
        }

        return;
    }

    bool emoteFacing = false;
    uint32_t emoteState = unit.Fields().unitNpcEmotestate;

    if (emoteState) {
        EmotesRec* emote = g_emotesDB.GetRecord(emoteState);

        if (emote && !(emote->m_EmoteFlags & EMOTE_FLAGS::EMOTE_FLAG_SUPPRESS_STATE_ON_INTERACTION)) {
            emoteFacing = true;
        }
    }

    if (!(unit.State().m_movement->m_flags & MOVEMENTFLAG_HORIZONTAL_MOVE_MASK)) {
        CGUnitData* data = &unit.Fields();

        if ((Units::GetClientStandState(unit) == UNIT_STANDING) && !emoteFacing && !(data->unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_STUNNED) && !(data->unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_CANNOT_TURN)) {
            if (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_SCRIPTED_FACING) {
                facing = unit.State().m_facing->m_scriptedFacing;
            } else if (!(data->unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_POSSESSED) && !(unit->m_obj->m_type & TYPE_PLAYER) && Units::CanTurnWhileCasting(unit)) {
                bool seatAllows = true;

                if (Units::HasVehicleTransport(unit)) {
                    Unit transport = Unit::Find(WOWGUID{ unit->GetTransportGUID() });

                    if (transport) {
                        VehicleSeatRec* seat = Units::GetVehicleSeatRec(transport, unit.State().m_movement->m_transportSeat);

                        if (seat && !(seat->m_flags & VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_ALLOW_TURNING)) {
                            seatAllows = false;
                        }
                    }
                }

                if (seatAllows) {
                    WOWGUID target;

                    if (Units::GetVehicleRec(unit) && unit.State().m_vehicle->m_forceFacingGuid.m_guid) {
                        target = unit.State().m_vehicle->m_forceFacingGuid;
                    } else {
                        if (unit.Fields().unitChannelSpell && (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_TRACK_CHANNEL_TARGET) && !Units::IsClientControlled(unit)) {
                            target = unit.Fields().unitFieldChannelObject;
                        } else {
                            target = unit.Fields().unitFieldTarget;
                        }

                        if (!target.m_guid) {
                            target = WOWGUID{ Units::GetComboPointTarget(unit) };
                        }
                    }

                    bool haveTarget = true;

                    if (!target.m_guid) {
                        if (CGGameUI::m_interactTarget != unit->m_obj->m_guid) {
                            haveTarget = false;
                        } else {
                            target = ClntObjMgrGetActivePlayer();

                            if (!target.m_guid) {
                                haveTarget = false;
                            }
                        }
                    }

                    Unit targetUnit = haveTarget ? Unit::Find(target) : nullptr;

                    if (targetUnit) {
                        C3Vector targetPosition = targetUnit->GetPosition();
                        C3Vector position = unit->GetPosition();
                        float angle = CalculateFacingTo(&position, &targetPosition);

                        if (facingOffset) {
                            facing = CMath::normalizeangle0to2pi_(angle - *facingOffset);
                        } else if (Units::HasVehicleTransport(unit)) {
                            Unit transport = Unit::Find(WOWGUID{ unit->GetTransportGUID() });

                            if (transport) {
                                facing = CMath::normalizeangle0to2pi_(angle - Units::GetSmoothFacing(transport));
                            } else {
                                facing = CMath::normalizeangle0to2pi_(facing);
                            }
                        } else if (unit->GetTransportGUID()) {
                            facing = CMath::normalizeangle0to2pi_(angle - MovementGetTransportFacing(WOWGUID{ unit->GetTransportGUID() }));
                        } else {
                            facing = CMath::normalizeangle0to2pi_(angle);
                        }
                    }
                }
            }
        }
    }

    CreatureMovementInfoRec* movementInfo = g_creatureMovementInfoDB.GetRecord(unit.State().m_stats ? unit.State().m_stats->m_movementId : 0);

    if (movementInfo && 0.00001f < movementInfo->m_smoothFacingChaseRate) {
        if (facing + PI < unit.State().m_facing->m_smoothTarget.m_value) {
            facing = facing + TWO_PI;
        } else if (facing - PI > unit.State().m_facing->m_smoothTarget.m_value) {
            facing = facing - TWO_PI;
        }

        unit.State().m_facing->m_smoothTarget.Chase(&facing, movementInfo->m_smoothFacingChaseRate, CGWorldFrame::GetActive()->m_elapsedSec);
        unit.State().m_facing->m_smoothTarget.m_value = CMath::normalizeangle0to2pi_(unit.State().m_facing->m_smoothTarget.m_value);
    } else if ((unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) && !(unit->m_obj->m_type & TYPE_PLAYER)) {
        if (facing + PI < unit.State().m_facing->m_smoothTarget.m_value) {
            facing = facing + TWO_PI;
        } else if (facing - PI > unit.State().m_facing->m_smoothTarget.m_value) {
            facing = facing - TWO_PI;
        }

        unit.State().m_facing->m_smoothTarget.Chase(&facing, Units::IsInCombat(unit) ? 30.0f : 20.0f, CGWorldFrame::GetActive()->m_elapsedSec);
        unit.State().m_facing->m_smoothTarget.m_value = CMath::normalizeangle0to2pi_(unit.State().m_facing->m_smoothTarget.m_value);
    } else {
        float diff = facing - unit.State().m_facing->m_smoothTarget.m_value;

        if (PI < diff) {
            diff = diff - TWO_PI;
        } else if (diff < -PI) {
            diff = diff + TWO_PI;
        }

        if (fabsf(diff) <= 0.01f) {
            unit.State().m_facing->m_turnDelta[0] = 0.0f;
            unit.State().m_facing->m_smoothTarget.m_value = facing;

            if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec) {
                if (facingOffset) {
                    Units::PropagateSmoothFacing(unit, facing + *facingOffset);
                } else {
                    Units::PropagateSmoothFacing(unit, Units::GetSmoothFacing(unit));
                }
            }

            return;
        }

        float step = diff;

        if (diff >= 0.0f) {
            if (unit.State().m_facing->m_turnDelta[0] < 0.0f) {
                unit.State().m_facing->m_turnDelta[0] = 0.0f;
            }
        } else if (unit.State().m_facing->m_turnDelta[0] > 0.0f) {
            unit.State().m_facing->m_turnDelta[0] = 0.0f;
        }

        if (unit.State().m_facing->m_turnDelta[0] == 0.0f) {
            for (uint32_t i = 0; i < NUM_SAVED_FACING_DELTAS; i++) {
                unit.State().m_facing->m_turnDelta[i] = diff;
            }
        } else {
            memmove(&unit.State().m_facing->m_turnDelta[1], &unit.State().m_facing->m_turnDelta[0], sizeof(float) * (NUM_SAVED_FACING_DELTAS - 1));
            unit.State().m_facing->m_turnDelta[0] = diff;
            float average = (unit.State().m_facing->m_turnDelta[0] + unit.State().m_facing->m_turnDelta[1] + unit.State().m_facing->m_turnDelta[2] + unit.State().m_facing->m_turnDelta[3]) * 0.25f;

            if (diff <= 0.0f) {
                if (average >= diff) {
                    step = average;
                }
            } else if (average <= diff) {
                step = average;
            }
        }

        unit.State().m_facing->m_smoothTarget.m_value = CMath::normalizeangle0to2pi_(step * 0.5f + unit.State().m_facing->m_smoothTarget.m_value);
    }

    if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec) {
        if (facingOffset) {
            Units::PropagateSmoothFacing(unit, unit.State().m_facing->m_smoothTarget.m_value + *facingOffset);
        } else {
            Units::PropagateSmoothFacing(unit, Units::GetSmoothFacing(unit));
        }
    }
}

bool Units::IsVehiclePassengerSeated(Unit unit) {
    return Units::IsSeatedInVehicle(unit);
}

const VehicleSeatRec* Units::GetPassengerSeatRec(Unit unit) {
    if (unit.State().m_vehiclePassenger) {
        return unit.State().m_vehiclePassenger->m_seatRec;
    }

    return nullptr;
}

float Units::GetPitch(Unit unit) {
    return unit.State().m_movement->GetPitch();
}

float Units::GetMaxCameraHeight(Unit unit) {
    float height = unit.State().m_movement->m_collisionHeight;

    if ((unit->m_obj->m_type & TYPE_PLAYER) || height <= 2.0277777f) {
        return height - 0.16666667f;
    }

    return 2.0277777f - 0.16666667f;
}

BOOL Units::IsDeepInLiquid(Unit unit) {
    float depth = 0.0f;
    int32_t liquidType;
    float height;
    int32_t flags;

    if (World::QueryObjectLiquid(unit->m_worldObject, &liquidType, &height, &flags)) {
        depth = height - unit->GetPosition().z;
    }

    return unit.State().m_movement->m_collisionHeight * 0.5f < depth;
}

BOOL Units::IsSplashing(Unit unit, const C3Vector& position) {
    int32_t liquidType;
    float height;
    int32_t flags;

    if (World::QueryObjectLiquid(unit->m_worldObject, &liquidType, &height, &flags)) {
        int32_t flag8;
        int32_t flag9;
        World::QueryObjectLiquidFlags(unit->m_worldObject, &flag8, &flag9);

        if (flag9 && height + 0.01f > position.z && !(unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING)) {
            return TRUE;
        }
    }

    return FALSE;
}

uint32_t Units::GetCanFly(Unit unit) {
    return unit.State().m_movement->m_flags & MOVEMENTFLAG_CAN_FLY;
}

C44Matrix UnitBase::GetMatrix(const CGObject_C& object) {
    Unit unit = Unit::Of(object);

    if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec) {
        return unit.State().m_vehicle->m_worldMatrix;
    }

    C44Matrix matrix;
    C3Vector position = unit->GetRawPosition();
    matrix.d0 = position.x;
    matrix.d1 = position.y;
    matrix.d2 = position.z;
    matrix.RotateAroundZ(unit->GetRawFacing());

    if (unit->GetTransportGUID()) {
        CGObject_C* transport = ClntObjMgrObjectPtr(WOWGUID{ unit->GetTransportGUID() }, TYPE_OBJECT, __FILE__, __LINE__);
        STORM_ASSERT(transport);
        matrix *= transport->GetMatrix();
    }

    return matrix;
}

bool Units::IsInVehicle(Unit unit) {
    return unit.State().m_vehiclePassenger && unit.State().m_vehiclePassenger->m_state;
}

float CopySign(float value, float sign) {
    uint32_t bits = (*reinterpret_cast<uint32_t*>(&sign) ^ *reinterpret_cast<uint32_t*>(&value)) & 0x7FFFFFFF;
    bits ^= *reinterpret_cast<uint32_t*>(&sign);
    return *reinterpret_cast<float*>(&bits);
}

void Units::BuildSmoothMatrix(Unit unit, C44Matrix& matrix) {
    matrix = C44Matrix::RotationAroundZ(unit.State().m_facing->m_smoothTarget.m_value);

    C3Vector position = unit->GetRawPosition();
    matrix.d0 = position.x;
    matrix.d1 = position.y;
    matrix.d2 = position.z;

    CGObject_C* transport = ClntObjMgrObjectPtr(WOWGUID{ unit->GetTransportGUID() }, TYPE_OBJECT, __FILE__, __LINE__);

    if (transport) {
        C44Matrix transportMatrix;

        if (transport->m_obj->m_type & TYPE_UNIT) {
            Units::BuildSmoothMatrix(Unit::From(transport), transportMatrix);
        } else {
            transportMatrix = transport->GetMatrix();
        }

        matrix *= transportMatrix;
    }
}

void Units::GetSwimMatrix(Unit unit, C44Matrix& matrix) {
    C33Matrix rotation(1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f);
    rotation.FromEulerAnglesZYX(-(TWO_PI - unit->GetRenderFacing()), TWO_PI - unit.State().m_movement->GetPitch(), 0.0f);

    matrix.a0 = rotation.a0;
    matrix.a1 = rotation.a1;
    matrix.a2 = rotation.a2;
    matrix.a3 = 0.0f;
    matrix.b0 = rotation.b0;
    matrix.b1 = rotation.b1;
    matrix.b2 = rotation.b2;
    matrix.b3 = 0.0f;
    matrix.c0 = rotation.c0;
    matrix.c1 = rotation.c1;
    matrix.c2 = rotation.c2;
    matrix.c3 = 0.0f;
    matrix.d0 = 0.0f;
    matrix.d1 = 0.0f;
    matrix.d2 = 0.0f;
    matrix.d3 = 1.0f;
    matrix.Scale(unit->GetTrueScale());

    C3Vector position = unit->GetPosition();
    matrix.d0 = position.x;
    matrix.d1 = position.y;
    matrix.d2 = position.z;
}

uint64_t Units::GetCameraRelativeTo(Unit unit) {
    if (unit.State().m_vehicleCamera && unit.State().m_vehicleCamera->m_state) {
        return unit.State().m_vehicleCamera->GetRelativeTo();
    }

    return unit->GetTransportGUID();
}

BOOL Units::IsRunning(Unit unit) {
    return unit.State().m_movement->m_walkSpeed + unit.State().m_movement->m_walkSpeed >= unit.State().m_movement->GetBaseSpeed(0);
}

C3Vector Units::BuildSmoothPosition(Unit unit) {
    C3Vector position = unit->GetRawPosition();
    CGObject_C* transport = ClntObjMgrObjectPtr(WOWGUID{ unit->GetTransportGUID() }, TYPE_OBJECT, __FILE__, __LINE__);

    if (transport) {
        C44Matrix transportMatrix;

        if (transport->m_obj->m_type & TYPE_UNIT) {
            Units::BuildSmoothMatrix(Unit::From(transport), transportMatrix);
        } else {
            transportMatrix = transport->GetMatrix();
        }

        position *= transportMatrix;
    }

    return position;
}

float UnitBase::GetRenderFacing(const CGObject_C& object) {
    Unit unit = Unit::Of(object);

    return unit.State().m_movement->GetFacing(unit.State().m_facing->m_renderFacing);
}

void Units::ResetSmoothFacing(Unit unit) {
    unit.State().m_facing->m_smoothSwimPitch = 0.0f;
    unit.State().m_clientFlags2 &= ~UNIT_CLIENT_FLAGS2::UNIT_CLIENT_FLAG2_SWIM_SMOOTHING;

    float facing = unit.State().m_movement->GetFacing(unit.State().m_facing->m_renderFacing);
    unit.State().m_facing->m_smoothFacing = facing;
    unit.State().m_facing->m_smoothFacingTarget = facing;
    unit.State().m_facing->m_smoothSwimRoll = 0.0f;
}

float Units::GetSmoothFacing(Unit unit) {
    float facing = 0.0f;
    Unit other = unit;

    while (other) {
        facing += other.State().m_facing->m_smoothTarget.m_value;

        if (!Units::HasVehicleTransport(other)) {
            break;
        }

        other = Unit::Find(WOWGUID{ other->GetTransportGUID() });
    }

    return other.State().m_movement->GetFacing(facing);
}

C3Spline_CatmullRom* Units::GetSpline(Unit unit) {
    CMoveSpline* spline = unit.State().m_movement->m_spline;
    return spline ? &spline->spline : nullptr;
}

float Units::GetSplineElapsedTime(Unit unit) {
    CMoveSpline* spline = unit.State().m_movement->m_spline;
    return spline ? static_cast<float>(static_cast<int32_t>(spline->start)) : 0.0f;
}

float Units::GetSplineDuration(Unit unit) {
    CMoveSpline* spline = unit.State().m_movement->m_spline;
    return spline ? static_cast<float>(spline->duration) : 0.0f;
}

C3Vector Units::GetGroundNormal(Unit unit) {
    return unit.State().m_movement->GetGroundNormal();
}

BOOL Units::IsInFrontOfTargetWithGuid(Unit unit, const WOWGUID& guid) {
    CGObject_C* target = ClntObjMgrObjectPtr(guid, TYPE_UNIT, __FILE__, __LINE__);
    return target && Units::IsMovingToward(unit, target);
}

void Units::UpdateWorldTransform(Unit unit, float elapsed) {
    C3Vector normal = unit.State().m_movement->GetGroundNormal();

    if (normal.z >= 0.35721236f) {
        C3Vector delta(unit.State().m_steps.m_groundNormal.x - normal.x, unit.State().m_steps.m_groundNormal.y - normal.y, unit.State().m_steps.m_groundNormal.z - normal.z);
        float decay = pow(0.0018f, elapsed);
        unit.State().m_steps.m_groundNormal.x = delta.x * decay + normal.x;
        unit.State().m_steps.m_groundNormal.y = delta.y * decay + normal.y;
        unit.State().m_steps.m_groundNormal.z = delta.z * decay + normal.z;
    }

    CM2Model* model = unit->GetObjectModel();

    if (model) {
        float scale = unit->GetTrueScale();
        float facing = unit->GetRenderFacing();
        model->SetWorldTransform(unit->GetPosition(), facing, scale, unit.State().m_steps.m_groundNormal, CM2Model::USE_MODEL_ALIGNMENT);
    }
}

void Units::OnMoveUpdate(Unit unit, uint32_t time, int32_t spline, BOOL postInit) {
    if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec) {
        unit.State().m_vehicle->UpdateWorldMatrix();
    }

    unit->UpdateWorldObject(0);

    if (!unit->m_worldObject || !World::QueryGroundType(unit->m_worldObject, &unit.State().m_steps.m_terrainTypeId)) {
        unit.State().m_steps.m_terrainTypeId = -1;
    }

    Units::UpdateFlightStatus(unit, time);
    Units::UpdateSwimmingStatus(unit, time, spline);
}

void Units::VehiclePassengerInit(Unit unit) {
    if (unit.State().m_vehiclePassenger) {
        unit.State().m_vehiclePassenger->Free();
        unit.State().m_vehiclePassenger = nullptr;
    }

    CVehiclePassenger_C::Init(unit);

    if (!unit.State().m_vehicleCamera) {
        Units::OnVehicleCameraPossiblyNeeded(unit);
        return;
    }

    unit.State().m_vehicleCamera->BeginTransition(FrameTime::s_curTimeMs);

    if (!unit.State().m_vehicleCamera->m_state) {
        Units::DestroyVehicleCamera(unit);
    }
}

static int32_t UpdateAllSmoothFacingCallback(CGObject_C* object, CGCamera* camera) {
    Unit unit = Unit::From(object);

    if (unit && unit->m_obj->m_guid != camera->m_targetGUID && !Units::HasVehicleTransport(unit)) {
        Units::UpdateSmoothFacing(unit, nullptr);
    }

    return 1;
}

void Units::UpdateAllSmoothFacing() {
    CGCamera* camera = CGWorldFrame::GetActiveCamera();

    if (camera) {
        ClntObjMgrForEachVisible([camera](CGObject_C* object) { UpdateAllSmoothFacingCallback(object, camera); });
    }
}

BOOL Units::IsSeatedInVehicle(Unit unit) {
    return unit.State().m_vehiclePassenger && unit.State().m_vehiclePassenger->m_state == CVehiclePassenger_C::TRANSITION_STATE::STATE_RIDING;
}

Unit Units::GetVehicleUnit(Unit unit) {
    return unit.State().m_vehiclePassenger ? unit.State().m_vehiclePassenger->GetVehicleUnit() : nullptr;
}

float Units::GetHeightAboveGround(Unit unit) {
    C3Vector start = unit->GetPosition();
    C3Vector end = start;
    start.z += 1.0f;
    end.z -= 1.0f;
    C3Vector hit = end;
    float distance = 1.0f;
    World::Intersect(start, end, &hit, &distance, WORLD_QUERY_COLLISION_MASK, nullptr);

    return start.z - hit.z;
}

void Units::StartSwimming(Unit unit, uint32_t time, int32_t spline) {
    if (unit->m_obj->m_guid == Units::s_activeMover) {
        unit.State().m_movement->OnSwimStartLocal(time);
        CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_SWIMMING);
    } else if (spline || (unit.State().m_movement->m_spline && !(unit.State().m_movement->m_spline->flags & SPLINEFLAG_NO_SPLINE))) {
        unit.State().m_movement->OnSplineStartSwim();
    } else {
        unit.State().m_movement->OnSwimStart(time);
    }
}

void Units::StopSwimming(Unit unit, uint32_t time, int32_t spline) {
    if (unit->m_obj->m_guid == Units::s_activeMover) {
        unit.State().m_movement->OnSwimStopLocal(time);
    } else if (spline || (unit.State().m_movement->m_spline && !(unit.State().m_movement->m_spline->flags & SPLINEFLAG_NO_SPLINE))) {
        unit.State().m_movement->OnSplineStopSwim();
    } else {
        unit.State().m_movement->OnSwimStop(time);
    }
}

void Units::UpdateSwimmingStatus(Unit unit, uint32_t time, int32_t spline) {
    if (unit.State().m_movement->m_moveFlags2 & MOVEFLAG2_DISABLE_GRAVITY) {
        return;
    }

    int32_t liquidType;
    float height;
    int32_t liquidFlags;
    int32_t inLiquid = World::QueryObjectLiquid(unit->m_worldObject, &liquidType, &height, &liquidFlags);
    float depth = 0.0f;

    if (inLiquid) {
        depth = height - unit->GetPosition().z;
    }

    BOOL canSwim = Units::CanSwim(unit) && !unit->GetTransportGUID();
    float swimDepth = unit.State().m_movement->m_collisionHeight * 0.75f;
    float exitDepth = swimDepth - 0.027777778f;
    uint32_t flags = unit.State().m_movement->m_flags;

    if (flags & MOVEMENTFLAG_SWIMMING) {
        if ((flags & MOVEMENTFLAG_ASCENDING) && depth - swimDepth <= 0.33333334f && Units::IsActiveMover(unit)) {
            Units::TryJumpOrAscend(unit, time);
        }

        if (!(unit.State().m_movement->m_flags & MOVEMENTFLAG_FLYING) && (!inLiquid || exitDepth > depth || !canSwim)) {
            Units::StopSwimming(unit, time, spline);
        }
    } else {
        if (swimDepth < depth && canSwim && !unit.State().m_movement->IsJumpingUp()) {
            Units::StartSwimming(unit, time, spline);
        }

        if ((unit.State().m_movement->m_collisionHeight * 0.4f < depth) != (unit.State().m_movement->m_collisionHeight * 0.4f < unit.State().m_water.m_swimDepth)) {
            C3Vector position = unit->GetPosition();
            Units::PlaySplashSound(unit, &position);
            Units::CreateRipple(unit, RIPPLE_TRIGGER_UNKNOWN_201);
        }

        unit.State().m_water.m_swimDepth = depth;
    }

    uint32_t wasSwimming = unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_SWIMMING;

    if ((unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING) || (swimDepth < depth && canSwim)) {
        unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_SWIMMING;
    } else {
        unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_SWIMMING;
    }

    if (Units::IsActivePlayer(unit) && wasSwimming != (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_SWIMMING)) {
        CGSpellBook::UpdateUsable();
    }
}

void Units::UpdateFlightStatus(Unit unit, uint32_t time) {
    uint32_t flags = unit.State().m_movement->m_flags;

    if (!(flags & MOVEMENTFLAG_CAN_FLY)) {
        return;
    }

    if (!(flags & MOVEMENTFLAG_FLYING)) {
        if (!unit.State().m_movement->IsJumpingUp() && (unit.State().m_movement->m_flags & MOVEMENTFLAG_FALLING) && Units::IsActiveMover(unit) && Units::GetHeightAboveGround(unit) >= 1.5f) {
            unit.State().m_movement->OnFlightLocal(time, 1);
            Units::s_flightStatusTime = time;
        }

        return;
    }

    static uint32_t s_nextFlightSoundTime = time + 2000;

    if (static_cast<int32_t>(time - s_nextFlightSoundTime) >= 0) {
        float bound;

        if (CMap::QueryFlightBounds(unit->GetPosition(), &bound)) {
            float collisionHeight = unit.State().m_movement->m_collisionHeight;

            if (bound - 2.0f < unit->GetPosition().z + collisionHeight) {
                if (!Units::GetVehicleRec(unit) || !unit.State().m_vehicle->HasHighPriorityAnim()) {
                    Units::PlayBaseAnimation(unit, ANIM_SWIM_BACKWARDS, ANIM_PLAY_FLAGS::PLAY_NONE);
                    Units::PlayWoundAnimKit(unit, 0);
                }

                const CreatureSoundDataRec* sound = Units::IsMounted(unit) ? unit.State().m_appearance->m_soundDataOverride : Units::GetSoundData(unit);

                if (sound) {
                    C3Vector position = unit->GetPosition();

                    if (Units::IsActivePlayer(unit)) {
                        static CVar* s_listenerAtCharacter = CVar::Lookup("Sound_ListenerAtCharacter");

                        int32_t atCharacter = s_listenerAtCharacter->m_intValue;
                        SE2SoundKitProperties properties;
                        properties.ResetToDefaults();
                        properties.m_volumeScale = atCharacter ? 0.65f : 1.0f;
                        properties.m_priority = SI2_PRIORITY_OBJECT;
                        SI2::PlaySoundKit(sound->m_soundExertionID, atCharacter ? nullptr : &position, nullptr, &properties, 0, nullptr, 1, 0);
                    } else {
                        SI2::PlaySoundKit(sound->m_soundExertionID, &position, nullptr, nullptr, 0, nullptr, 1, 0);
                    }
                }

                s_nextFlightSoundTime = time + 2000;
            }
        }
    }

    if (time - Units::s_flightStatusTime > 2000 && unit->m_obj->m_guid == Units::s_activeMover && Units::GetHeightAboveGround(unit) < 1.5f && (!(unit->m_obj->m_type & TYPE_PLAYER) || !Players::IsCommentatorUberOrInArena(Player::From(unit)))) {
        unit.State().m_movement->OnFlightLocal(time, 0);
    }
}

void Units::ComputeSmoothedSwimMatrix(Unit unit, C44Matrix* matrix, float elapsed, int32_t flying) {
    if (elapsed < 0.011111111f) {
        elapsed = 0.011111111f;
    } else if (elapsed >= 0.05f) {
        elapsed = 0.05f;
    }

    uint32_t moveFlags = unit.State().m_movement->m_flags;
    float pitch;

    if (moveFlags & MOVEMENTFLAG_MOVE_MASK) {
        uint32_t flags = unit.State().m_movement->m_flags;

        if (flags & MOVEMENTFLAG_ASCENDING) {
            pitch = 0.78539819f;
        } else if (flags & MOVEMENTFLAG_DESCENDING) {
            pitch = -0.78539819f;
        } else {
            pitch = unit.State().m_movement->GetPitch();
        }
    } else {
        pitch = 0.0f;
    }

    float basePitch = 0.0f;
    float targetPitch = pitch;

    if (unit.State().m_movement->m_flags & MOVEMENTFLAG_STRAFE_MASK) {
        targetPitch = 0.0f;
    } else {
        basePitch = pitch;
    }

    if ((moveFlags & MOVEMENTFLAG_BACKWARD) && (unit.State().m_movement->m_flags & MOVEMENTFLAG_ASCEND_DESCEND_MASK)) {
        targetPitch = basePitch * -1.0f;
    }

    float facing = unit->GetRenderFacing();
    float facingDelta = facing - unit.State().m_facing->m_smoothFacing;
    unit.State().m_facing->m_smoothFacing = facing;

    if (facingDelta > PI) {
        facingDelta = facingDelta - TWO_PI;
    } else if (facingDelta < -PI) {
        facingDelta = facingDelta + TWO_PI;
    }

    float pitchDelta = targetPitch - unit.State().m_facing->m_smoothSwimPitch;

    if (fabs(pitchDelta) >= 0.01f) {
        if (pitchDelta > PI) {
            pitchDelta = pitchDelta - TWO_PI;
        } else if (pitchDelta < -PI) {
            pitchDelta = pitchDelta + TWO_PI;
        }

        float rate = elapsed * 12.566371f;

        if (rate < 0.0f) {
            rate = 0.0f;
        } else if (rate >= 1.0f) {
            rate = 1.0f;
        }

        float smoothed = pitchDelta * rate + unit.State().m_facing->m_smoothSwimPitch;
        unit.State().m_facing->m_smoothSwimPitch = smoothed;

        if (smoothed > PI) {
            unit.State().m_facing->m_smoothSwimPitch = smoothed - TWO_PI;
        } else if (smoothed < -PI) {
            unit.State().m_facing->m_smoothSwimPitch = smoothed + TWO_PI;
        }
    } else {
        unit.State().m_facing->m_smoothSwimPitch = targetPitch;
    }

    float targetRoll;

    if (flying) {
        targetRoll = facingDelta / elapsed * -0.15f;
        float rollDelta = targetRoll - unit.State().m_facing->m_smoothSwimRoll;
        float rate = elapsed * HALF_PI;

        if (!(unit.State().m_movement->m_flags & MOVEMENTFLAG_MOVE_MASK)) {
            rate = rate * 4.0f;
        }

        if (rate < 0.0f) {
            rate = 0.0f;
        } else if (rate >= 1.0f) {
            rate = 1.0f;
        }

        float roll = rollDelta * rate + unit.State().m_facing->m_smoothSwimRoll;

        if (roll < -0.78539819f) {
            unit.State().m_facing->m_smoothSwimRoll = -0.78539819f;
        } else if (roll >= 0.78539819f) {
            unit.State().m_facing->m_smoothSwimRoll = 0.78539819f;
        } else {
            unit.State().m_facing->m_smoothSwimRoll = roll;
        }
    } else {
        targetRoll = 0.0f;
    }

    if (fabs(facingDelta) > HALF_PI) {
        unit.State().m_clientFlags2 |= UNIT_CLIENT_FLAGS2::UNIT_CLIENT_FLAG2_SMOOTH_SWIM_FACING;
    }

    if (unit.State().m_clientFlags2 & UNIT_CLIENT_FLAGS2::UNIT_CLIENT_FLAG2_SMOOTH_SWIM_FACING) {
        float yawDelta = facing - unit.State().m_facing->m_smoothFacingTarget;

        if (yawDelta > PI) {
            yawDelta = yawDelta - TWO_PI;
        } else if (yawDelta < -PI) {
            yawDelta = yawDelta + TWO_PI;
        }

        float rate = elapsed * 12.566371f;
        float clamped = 0.0f;

        if (rate >= 0.0f) {
            clamped = rate;

            if (rate >= 1.0f) {
                clamped = 1.0f;
            }
        }

        unit.State().m_facing->m_smoothFacingTarget = CMath::normalizeangle0to2pi_(clamped * yawDelta + unit.State().m_facing->m_smoothFacingTarget);
    } else {
        unit.State().m_facing->m_smoothFacingTarget = facing;
    }

    C33Matrix rotation;
    rotation.FromEulerAnglesZYX(-(TWO_PI - unit.State().m_facing->m_smoothFacingTarget), TWO_PI - unit.State().m_facing->m_smoothSwimPitch, unit.State().m_facing->m_smoothSwimRoll);
    matrix->a0 = rotation.a0;
    matrix->a1 = rotation.a1;
    matrix->a2 = rotation.a2;
    matrix->a3 = 0.0f;
    matrix->b0 = rotation.b0;
    matrix->b1 = rotation.b1;
    matrix->b2 = rotation.b2;
    matrix->b3 = 0.0f;
    matrix->c0 = rotation.c0;
    matrix->c1 = rotation.c1;
    matrix->c2 = rotation.c2;
    matrix->c3 = 0.0f;
    matrix->d0 = 0.0f;
    matrix->d1 = 0.0f;
    matrix->d2 = 0.0f;
    matrix->d3 = 1.0f;
    matrix->Scale(unit->GetTrueScale());
    C3Vector position = unit->GetPosition();
    matrix->d0 = position.x;
    matrix->d1 = position.y;
    matrix->d2 = position.z;
    uint32_t flags = unit.State().m_clientFlags2 & ~UNIT_CLIENT_FLAGS2::UNIT_CLIENT_FLAG2_SWIM_SMOOTHING;
    flags |= fabs(unit.State().m_facing->m_smoothSwimPitch - targetPitch) > 0.01f ? UNIT_CLIENT_FLAGS2::UNIT_CLIENT_FLAG2_SMOOTH_SWIM_PITCH : 0;
    unit.State().m_clientFlags2 = flags;
    flags |= fabs(unit.State().m_facing->m_smoothSwimRoll - targetRoll) <= 0.01f ? 0 : UNIT_CLIENT_FLAGS2::UNIT_CLIENT_FLAG2_SMOOTH_SWIM_ROLL;
    unit.State().m_clientFlags2 = flags;

    if (fabs(unit.State().m_facing->m_smoothFacingTarget - facing) <= 0.01f) {
        unit.State().m_clientFlags2 = flags;
    } else {
        unit.State().m_clientFlags2 = flags | UNIT_CLIENT_FLAGS2::UNIT_CLIENT_FLAG2_SMOOTH_SWIM_FACING;
    }
}

BOOL Packet_SMSG_PLAYER_VEHICLE_DATA(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    SmartGUID guid;
    *msg >> guid;
    uint32_t vehicleId;
    msg->Get(vehicleId);

    Unit unit = Unit::Find(guid);

    if (unit) {
        if (vehicleId) {
            Units::CreateVehicleData(unit, nullptr, vehicleId);
        } else {
            Units::DestroyVehicleData(unit, 1);
        }
    }

    return TRUE;
}

bool Units::CanSwim(Unit unit) {
    uint32_t flags = unit.Fields().unitFieldFlags;

    if (flags & UNIT_FLAGS::UNIT_FLAG_CANNOT_SWIM) {
        return false;
    }

    if ((flags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) || (flags & UNIT_FLAGS::UNIT_FLAG_PET_IN_COMBAT) || (flags & UNIT_FLAGS::UNIT_FLAG_EVADING_HOME)) {
        return true;
    }

    return flags & UNIT_FLAGS::UNIT_FLAG_CAN_SWIM;
}

BOOL Units::IsOnFlyingSpline(Unit unit) {
    CMoveSpline* spline = unit.State().m_movement->m_spline;

    if (spline && !(spline->flags & SPLINEFLAG_NO_SPLINE) && (spline->flags & SPLINEFLAG_FLYING)) {
        return 1;
    }

    return 0;
}

BOOL Units::IsOnSpline(Unit unit) {
    CMoveSpline* spline = unit.State().m_movement->m_spline;
    return spline && !(spline->flags & SPLINEFLAG_NO_SPLINE);
}

BOOL Units::IsJumping(Unit unit) {
    return (unit.State().m_movement->m_flags & MOVEMENTFLAG_FALLING) && 0.0f != unit.State().m_movement->m_fallVelocity;
}

BOOL Units::CanMove(Unit unit) {
    return unit.Fields().unitFieldHealth > 0 && !(unit.State().m_movement->m_flags & (MOVEMENTFLAG_ONTRANSPORT | MOVEMENTFLAG_ROOT | MOVEMENTFLAG_PENDING_ROOT)) && unit.Fields().standState != UNIT_DEAD;
}

bool Units::IsSitting(Unit unit) {
    uint8_t standState = unit.Fields().standState;
    return standState == UNIT_SITTING || (standState >= UNIT_FIRSTCHAIRSIT && standState <= UNIT_FIRSTCHAIRSIT + UNIT_NUMCHAIRSTATES - 1);
}

C3Vector Units::GetVelocity(Unit unit) {
    float speed = unit.State().m_movement->m_currentSpeed;
    return C3Vector(unit.State().m_movement->m_moveDir.x * speed, unit.State().m_movement->m_moveDir.y * speed, speed * unit.State().m_movement->m_moveDir.z);
}

BOOL Units::IsSplineMover(Unit unit) {
    return Units::IsOnSpline(unit);
}

bool Units::IsStunned(Unit unit) {
    return (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_STUNNED) != 0;
}
