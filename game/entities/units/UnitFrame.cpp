#include "game/entities/units/UnitFrame.h"
#include "game/data/cache/CreatureStats_C.h"
#include "game/data/tables/CreatureRows.h"
#include "game/entities/appearance/CharacterComponent.h"
#include "game/entities/objects/ObjectFade.h"
#include "game/entities/units/UnitDebug.h"
#include <cmath>
#include <cstdint>
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/cmath.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/math/geometry/CAaSphere.h"
#include "engine/models/M2Model.h"
#include "engine/models/data/ModelData.h"
#include "engine/platform/TimeManager.h"
#include "engine/storm/storm.h"
#include "game/data/cache/CreatureStats.h"
#include "game/data/records/VehicleRec.h"
#include "game/data/records/VehicleSeatRec.h"
#include "game/entities/appearance/CharacterChoices.h"
#include "game/entities/effects/Effect_C.h"
#include "game/entities/effects/Missile_C.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/movement/SplineMove.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player_C.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAnimation.h"
#include "game/entities/units/UnitAnimationKinds.h"
#include "game/entities/units/UnitAppearance.h"
#include "game/entities/units/UnitBehaviour.h"
#include "game/entities/units/UnitCast.h"
#include "game/entities/units/UnitEffects.h"
#include "game/entities/units/UnitFacing.h"
#include "game/entities/units/UnitFight.h"
#include "game/entities/units/UnitLook.h"
#include "game/entities/units/UnitMissiles.h"
#include "game/entities/units/UnitMotion.h"
#include "game/entities/units/UnitMount.h"
#include "game/entities/units/UnitMoves.h"
#include "game/entities/units/UnitNamePlate.h"
#include "game/entities/units/UnitReactions.h"
#include "game/entities/units/UnitSound.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/UnitTracking.h"
#include "game/entities/units/Units.h"
#include "game/entities/vehicles/UnitVehicles.h"
#include "game/entities/vehicles/VehiclePassenger_C.h"
#include "game/entities/vehicles/Vehicle_C.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/ui/world-overlay/PlayerName.h"
#include "game/world/World.h"
#include "game/world/camera/VehicleCamera_C.h"
#include "game/world/map/CMap.h"
#include "game/world/time/FrameTime.h"

static const int32_t DEFAULT_MODEL_FADE_TIME = 1000;

static int32_t s_attackFlashToggle;

static uint32_t s_attackFlashTime;

uint8_t Units::s_attackTargetColor[4] = { 0x00, 0x00, 0xFF, 0xFF };

void Units::PostAnimate(Unit unit, CGWorldFrame* worldFrame) {
    C3Vector cameraPos(0.0f, 0.0f, 0.0f);

    if (Units::ShouldShowNamePlate(unit, worldFrame, &cameraPos)) {
        Units::NamePlateAddOrUpdate(unit, cameraPos, worldFrame);
    } else {
        Units::DestroyNamePlate(unit);
    }
}

void Units::UpdateDisplay(Unit unit, uint32_t now) {
    Units::ReleaseSoundIfSilent(unit);
    Units::ReleaseEffectsIfNone(unit);
    Units::UpdateCritterDisplay(unit);

    if ((unit->m_modelFlags & OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_BOUNDS_DIRTY) && unit->GetObjectModel()->IsLoaded(0, 0)) {
        unit->ModelChanged();
    }

    if (Units::Effects(unit).m_missileList) {
        if (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAS_ANIM_EVENT_POSITION) {
            Units::ReleaseMissiles(unit, unit.State().m_animation.m_animEventPosition);
        }

        if (static_cast<int32_t>(now - unit.State().m_spells.m_lastMissileTime - 2000) >= 0) {
            C3Vector position(0.0f, 0.0f, 0.0f);
            position = Units::GetMissileFirePosition(unit);
            Units::ReleaseMissiles(unit, position);
        }

        if (unit.State().m_animation.m_specialIdleAnim == INVALID_ANIMATION || !IsSpecialIdleAnim(unit.State().m_animation.m_specialIdleAnim)) {
            C3Vector position(0.0f, 0.0f, 0.0f);
            position = Units::GetMissileFirePosition(unit);
            Units::ReleaseMissiles(unit, position);
        }
    }

    unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HAS_ANIM_EVENT_POSITION;

    if (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_MISSILE_RELEASE_PENDING) {
        if (Units::Effects(unit).m_missileList && Units::Effects(unit).m_missileList->m_model) {
            if (Units::Effects(unit).m_missileList->m_model->IsLoaded(0, 0)) {
                Units::ReleaseMissiles(unit);
                unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_MISSILE_RELEASE_PENDING;
            }
        } else {
            unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_MISSILE_RELEASE_PENDING;
        }
    }

    if (!unit->m_worldObject || !unit->GetObjectModel() || !unit->GetObjectModel()->IsLoaded(0, 0)) {
        return;
    }

    if (!World::QueryObjectVisible(unit->m_worldObject)) {
        Units::DestroyNamePlate(unit);
    }

    if (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_LOW_HEALTH_BLOOD_POOL) {
        Units::HandleBloodPool(unit, now);
    }

    World::TickObject(unit->m_worldObject);

    if (unit->m_obj->m_guid == Units::s_activeMover && !(unit->m_obj->m_type & TYPE_PLAYER) && Units::IsAutoTracking(unit)) {
        Units::HandleTracking(unit, 0.0f, 0.0f);
    }

    if (unit.State().m_vehiclePassenger && (unit.State().m_vehiclePassenger->m_flags & VEHICLE_PASSENGER_FLAGS::VEHICLE_PASSENGER_FLAG_USE_MODEL_TRANSFORM)) {
        unit->UpdateWorldObject(0);
    }

    for (CEffect* effect = unit->m_effectList; effect; ) {
        CEffect* next = effect->m_next;
        effect->EffectUpdate();
        effect = next;
    }
}

void UnitBase::UpdateWorldObject(CGObject_C& object, int32_t skipEntityUpdate) {
    Unit unit = Unit::Of(object);

    if (unit->m_worldObject) {
        C44Matrix matrix;
        CM2Model* model = unit->GetObjectModel();

        if (unit.State().m_vehiclePassenger
            && unit.State().m_vehiclePassenger->m_state
            && (unit.State().m_vehiclePassenger->m_flags & VEHICLE_PASSENGER_FLAGS::VEHICLE_PASSENGER_FLAG_USE_MODEL_TRANSFORM)
            && model
            && (model->m_runtimeFlags & M2_FLAGS::M2_WORLD_TRANSFORM_VALID)) {
            matrix = model->GetAnimatedWorldTransform();
        } else {
            matrix = unit->GetMatrix();
            matrix.Scale(unit->GetTrueScale());
        }

        CAaBox box(C3Vector(0.0f, 0.0f, 0.0f), C3Vector(0.0f, 0.0f, 0.0f));
        CAaSphere sphere;
        sphere.c = C3Vector(0.0f, 0.0f, 0.0f);
        sphere.r = 0.0f;
        C3Vector vec(0.0f, 0.0f, unit.State().m_movement->m_collisionHeight * 0.5f);

        if (model && model->IsLoaded(0, 0)) {
            if (model->IsLoaded(0, 1)) {
                box = model->GetMaxBoundingBoxPlusAttachments();
                sphere = model->GetMaxBoundingSpherePlusAttachments();
            } else {
                box = model->GetBoundingBox();
                sphere = model->GetBoundingSphere();
            }

            if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec) {
                float radius = unit.State().m_vehicle->m_largestPassengerBoundsRadius + unit.State().m_vehicle->m_largestPassengerBoundsRadius;

                if (box.IsValid()) {
                    box.Expand(radius);
                } else {
                    box.Set(-radius, radius);
                }

                sphere.r = sphere.r + radius;
            }
        }

        CMap::ObjectUpdate(unit->m_worldObject, matrix, box, sphere, vec, skipEntityUpdate, unit.State().m_animation.m_splitBone);
    }

    if (unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec) {
        for (CPassenger* passenger = unit.State().m_vehicle->m_passengers.Head(); passenger; passenger = unit.State().m_vehicle->m_passengers.Next(passenger)) {
            Unit rider = Unit::Find(*passenger->m_ownerGuid);
            STORM_ASSERT(rider);
            rider->UpdateWorldObject(0);
        }
    }
}

BOOL Units::IsDeadOrAttachmentDying(Unit unit) {
    if (unit.Fields().unitFieldHealth > 0 && !(unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_FEIGN_DEATH) && Units::GetClientStandState(unit) != UNIT_DEAD) {
        for (CEffect* effect = unit->m_effectList; effect; effect = effect->m_next) {
            if (effect->m_kitRec && IsDeadOrDyingAnim(effect->m_kitRec->m_animID)) {
                return TRUE;
            }
        }

        return FALSE;
    }

    return TRUE;
}

int32_t UnitBase::Animate(CGObject_C& object, float elapsed) {
    Unit unit = Unit::Of(object);

    if (unit.State().m_vehiclePassenger) {
        unit.State().m_vehiclePassenger->UpdateModel();
        Units::UpdateMountTransitionModel(unit);
        return 1;
    }

    CMovement_C* movement = unit.State().m_movement;

    if ((movement->m_flags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK) && ((movement->m_flags & MOVEMENTFLAG_MOVE_MASK) || (unit.State().m_clientFlags2 & UNIT_CLIENT_FLAGS2::UNIT_CLIENT_FLAG2_SWIM_SMOOTHING))) {
        C44Matrix matrix;

        if (unit->m_obj->m_guid == Units::s_activeMover) {
            Units::ComputeSmoothedSwimMatrix(unit, &matrix, elapsed, movement->m_flags & MOVEMENTFLAG_FLYING);

            if (unit.State().m_movement->m_flags & MOVEMENTFLAG_MOVE_MASK) {
                unit.State().m_clientFlags2 |= UNIT_CLIENT_FLAGS2::UNIT_CLIENT_FLAG2_SMOOTH_SWIM_PITCH;
            }
        } else {
            Units::GetSwimMatrix(unit, matrix);
        }

        CM2Model* model = unit->GetObjectModel();
        model->SetWorldTransform(matrix);
        Units::UpdateMountTransitionModel(unit);
        return 1;
    }

    Units::ResetSmoothFacing(unit);

    if (Units::Mount(unit).m_transitionObject && Units::Effects(unit).m_mountTransitionEffect) {
        Units::MountTransitionSetCharacterTransform(unit, elapsed);
    } else {
        Units::UpdateWorldTransform(unit, elapsed);
    }

    Units::UpdateMountTransitionModel(unit);
    return 1;
}

void UnitBase::ShouldRender(CGObject_C& object, uint32_t flags, int32_t& culled, int32_t& hidden) {
    Unit unit = Unit::Of(object);

    ObjectBase::ShouldRender(object, flags, culled, hidden);

    if ((unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_COMPONENT_INITIALIZATION_PENDING) && !Units::InitializeComponent(unit)) {
        hidden = 1;
    } else if (culled || hidden) {
        if (unit.State().m_appearance->m_characterComponent) {
            unit.State().m_appearance->m_characterComponent->Prep();
        }
    } else if (unit.State().m_appearance->m_characterComponent && !unit.State().m_appearance->m_characterComponent->RenderPrep(0)) {
        hidden = 1;
    } else {
        CM2Model* model = unit->m_worldModel;
        CM2Model* child = nullptr;

        if (model && (model->m_runtimeFlags & M2_FLAGS::M2_UNKNOWN_4000)) {
            for (child = model->m_attachList; child; child = child->m_attachNext) {
                // Horns and pieces of armour are hidden with the body.
                if (!child->IsExtraModel() && ((child->m_attachParent ? child->m_runtimeFlags >> M2_BITS::M2_BIT_ATTACHED_DRAW_ENABLED : child->m_runtimeFlags >> M2_BITS::M2_BIT_DRAW_ENABLED) & 0x1)) {
                    break;
                }
            }
        }

        if (model && (model->m_runtimeFlags & M2_FLAGS::M2_UNKNOWN_4000) && !child) {
            hidden = 1;
        } else if (unit.State().m_vehiclePassenger
            && unit.State().m_vehiclePassenger->m_state
            && (unit.State().m_vehiclePassenger->m_flags & VEHICLE_PASSENGER_FLAGS::VEHICLE_PASSENGER_FLAG_HIDDEN_BY_SEAT)) {
            hidden = 1;
        }
    }

    if (Units::Mount(unit).m_model) {
        uint32_t visible = (!culled && !hidden) & 0x1;
        CM2Model* model = unit->m_worldModel;

        if (model->m_attachParent) {
            model->m_runtimeFlags = (model->m_runtimeFlags & ~M2_FLAGS::M2_ATTACHED_DRAW_ENABLED) | (visible << M2_BITS::M2_BIT_ATTACHED_DRAW_ENABLED);
            model->m_runtimeFlags = (model->m_runtimeFlags & ~M2_FLAGS::M2_ATTACHED_PARTICLES_ENABLED) | (visible << M2_BITS::M2_BIT_ATTACHED_PARTICLES_ENABLED);
        } else {
            model->m_runtimeFlags = (model->m_runtimeFlags & ~M2_FLAGS::M2_DRAW_ENABLED) | (visible << M2_BITS::M2_BIT_DRAW_ENABLED);
            model->m_runtimeFlags = (model->m_runtimeFlags & ~M2_FLAGS::M2_PARTICLES_ENABLED) | (visible << M2_BITS::M2_BIT_PARTICLES_ENABLED);
        }

        hidden = 0;
    }
}

void UnitBase::PreAnimate(CGObject_C& object, CGWorldFrame* worldFrame) {
    Unit unit = Unit::Of(object);

    uint32_t time = FrameTime::s_curTimeMs;

    if (unit.State().m_vehiclePassenger) {
        unit.State().m_vehiclePassenger->CheckForVehicleTransitionAnimTimeout();
    }

    if (static_cast<int32_t>(time - unit.State().m_water.m_nextBreathCheckTime) >= 0) {
        Units::UpdateBreathState(unit, time);
    }

    if (CGGameUI::m_lockedTarget == unit->m_obj->m_guid) {
        CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

        if (player && ((player->m_combatModeFlags & CGPlayer_C::COMBAT_MODE_FLAGS::COMBAT_MODE_AUTO_COMBAT) || player->State().m_fight.m_combat.m_attacking.m_guid) && Units::CanAttack(player, unit)) {
            uint32_t flashTime = s_attackFlashTime;
            unit.State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_ATTACK_TARGET_HIGHLIGHT;

            if (static_cast<int32_t>(time - flashTime - 500) >= 0) {
                s_attackFlashToggle = s_attackFlashToggle == 0;
                flashTime = time;
                s_attackFlashTime = time;
            }

            float t = static_cast<int32_t>(flashTime - time + 500) * 0.002f;

            if (s_attackFlashToggle) {
                t = 1.0f - t;
            }

            Units::s_attackTargetColor[1] = static_cast<uint8_t>(static_cast<int32_t>(t * 128.0f));
            PlayerNameTriggerColorUpdate(unit->m_nameDesc);
        } else if (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_ATTACK_TARGET_HIGHLIGHT) {
            unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_ATTACK_TARGET_HIGHLIGHT;
            PlayerNameTriggerColorUpdate(unit->m_nameDesc);
        }
    } else if (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_ATTACK_TARGET_HIGHLIGHT) {
        unit.State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_ATTACK_TARGET_HIGHLIGHT;
        PlayerNameTriggerColorUpdate(unit->m_nameDesc);
    }

    PlayerNameUpdateDrawCallback(unit->m_nameDesc);
    Units::UpdateModelTint(unit, time);

    if (unit->m_fade->m_proceduralFadeStart && static_cast<int32_t>(time - unit->m_fade->m_proceduralFadeDuration - unit->m_fade->m_proceduralFadeStart) >= 0) {
        unit->DoFade(unit->GetBaseAlpha(), unit->m_fade->m_proceduralFadeEndAlpha);
        unit->m_fade->m_proceduralFadeStart = 0;
    }

    ObjectBase::PreAnimate(object, worldFrame);

#ifdef WOWDECOMP_DEBUG_FEATURES
    // Debug feature: DebugTargetPath, after the circle of the target.
    Units::DebugPathingPreAnimate(unit);
#endif

    while (Units::Effects(unit).m_pendingMissiles && static_cast<int32_t>(time - Units::Effects(unit).m_pendingMissiles->m_destroyTime) >= 0) {
        Units::Effects(unit).m_pendingMissiles->DeleteSelf();
    }

    for (CMissile* missile = Units::Effects(unit).m_pendingMissiles; missile; missile = missile->m_next) {
        float t = static_cast<float>(missile->m_destroyTime - time) * 0.0005f;
        float alpha;

        if (t < 0.0f) {
            alpha = 0.0f;
        } else if (t <= 1.0f) {
            alpha = t * t * t;
        } else {
            alpha = 1.0f;
        }

        if (missile->m_model) {
            missile->m_model->SetFadeAlpha(alpha);
        }
    }

    Units::ProcessEmoteQueue(unit);
    Units::CreateRipple(unit, RIPPLE_TRIGGER_UPDATE);

    const VehicleRec* vehicleRec = unit.State().m_vehicle ? unit.State().m_vehicle->m_vehicleRec : nullptr;
    uint32_t pitchBone;
    BOOL fixedFacing;

    if (vehicleRec) {
        pitchBone = vehicleRec->m_flags & VehicleRec::FLAGS::USE_PITCH_BONE;
        fixedFacing = (pitchBone || (vehicleRec->m_flags & VehicleRec::FLAGS::FIXED_FACING)) ? TRUE : FALSE;
    } else {
        pitchBone = 0;
        fixedFacing = FALSE;
    }

    uint32_t moveFlags;

    if (unit.Fields().unitFieldHealth <= 0 ||
      (unit.State().m_vehiclePassenger && (unit.State().m_vehiclePassenger->m_state == CVehiclePassenger_C::TRANSITION_STATE::STATE_ENTERING ||
        unit.State().m_vehiclePassenger->m_state == CVehiclePassenger_C::TRANSITION_STATE::STATE_EXITING)) ||
      ((moveFlags = unit.State().m_movement->m_flags) & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK) ||
      fixedFacing ||
      !(unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_TORSO_BONES)) {
        unit.State().m_facing->m_renderFacing = unit.State().m_facing->m_smoothTarget.m_value;
        unit.State().m_facing->m_facingVelocity = 0.0f;
        unit.State().m_facing->m_facingBlend = 0.0f;
    } else if (moveFlags & MOVEMENTFLAG_STRAFE_MASK) {
        float offset = (unit.State().m_movement->m_flags & MOVEMENTFLAG_MOVE_MASK) ? 0.7853982f : HALF_PI;
        uint32_t direction = unit.State().m_movement->m_flags & (MOVEMENTFLAG_BACKWARD | MOVEMENTFLAG_STRAFE_LEFT);

        if (direction == (MOVEMENTFLAG_BACKWARD | MOVEMENTFLAG_STRAFE_LEFT) || !direction) {
            offset = -offset;
        }

        unit.State().m_facing->m_facingBlend = 1.0f;
        Units::SmoothFacingAngle(unit, CMath::normalizeAnglePi(CMath::normalizeAnglePi(offset + (unit.State().m_facing->m_smoothTarget.m_value - unit.State().m_facing->m_renderFacing)) + unit.State().m_facing->m_renderFacing));
    } else if (moveFlags & (MOVEMENTFLAG_MOVE_MASK | MOVEMENTFLAG_FALLING)) {
        if (0.0f < unit.State().m_facing->m_facingBlend) {
            unit.State().m_facing->m_facingBlend = unit.State().m_facing->m_facingBlend - CGWorldFrame::GetActive()->m_elapsedSec * 2.5f;

            if (1.0f < unit.State().m_facing->m_facingBlend) {
                unit.State().m_facing->m_facingBlend = 1.0f;
            }

            Units::SmoothFacingAngle(unit, unit.State().m_facing->m_smoothTarget.m_value);
        } else {
            unit.State().m_facing->m_renderFacing = unit.State().m_facing->m_smoothTarget.m_value;
            unit.State().m_facing->m_facingVelocity = 0.0f;
        }
    } else if (unit.State().m_facing->m_facingBlend < 1.0f) {
        unit.State().m_facing->m_facingBlend = CGWorldFrame::GetActive()->m_elapsedSec * 2.5f + unit.State().m_facing->m_facingBlend;
    }

    float delta = CMath::normalizeAnglePi(unit.State().m_facing->m_smoothTarget.m_value - unit.State().m_facing->m_renderFacing);
    float absDelta = fabsf(delta);
    float turn = 0.0f;
    bool clearTwist = absDelta < 0.001f;

    if (!clearTwist) {
        if (HALF_PI < absDelta) {
            turn = delta < 0.0f ? -(absDelta - HALF_PI) : absDelta - HALF_PI;
        }

        if (!(unit.State().m_movement->m_flags & MOVEMENTFLAG_STRAFE_MASK) && !(unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_TURNING_OR_CAMERA_CONTROL)) {
            float maxTurn = static_cast<float>(OsGetAsyncTimeMs() - unit.State().m_facing->m_lastTurnTimeMs) * 0.001f * unit.State().m_movement->m_turnRate * 8.0f;
            float step = absDelta < maxTurn ? absDelta : maxTurn;
            turn = (delta < 0.0f ? -step : step) + turn;
        }

        unit.State().m_facing->m_renderFacing = CMath::normalizeAnglePi(turn + unit.State().m_facing->m_renderFacing);
        float remaining = fabsf(CMath::normalizeAnglePi(unit.State().m_facing->m_smoothTarget.m_value - unit.State().m_facing->m_renderFacing));

        if (remaining < 0.00001f) {
            clearTwist = true;
        } else {
            if (!Units::Mount(unit).m_model && (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_HAS_SPINE_LOW_BONE)) {
                float twist = remaining;

                if (unit->m_obj->m_guid != Units::s_activeMover || Units::s_trackingType == TRACKTYPE_NONE) {
                    twist = twist * 0.5f;
                }

                if (0.7853982f < twist) {
                    twist = 0.7853982f;
                }

                float angle = delta < 0.0f ? -twist : twist;
                unit->m_worldModel->SetBoneFlags(KEY_BONE_SPINE_LOW, ModelBones::F_PROCEDURAL, ModelBones::F_PROCEDURAL);
                CM2Model* model = unit->m_worldModel;
                C3Vector axis(0.0f, 0.0f, 1.0f);
                model->SetBoneProceduralTransform(KEY_BONE_SPINE_LOW, C44Matrix::Rotation(angle, axis, true));
                remaining = remaining - twist;
            }

            if (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_HAS_HEAD_BONE) {
                float twist = 0.7853982f <= remaining ? 0.7853982f : remaining;
                float angle = delta < 0.0f ? -twist : twist;
                unit->m_worldModel->SetBoneFlags(KEY_BONE_HEAD, ModelBones::F_PROCEDURAL, ModelBones::F_PROCEDURAL);
                CM2Model* model = unit->m_worldModel;
                C3Vector axis(0.0f, 0.0f, 1.0f);
                model->SetBoneProceduralTransform(KEY_BONE_HEAD, C44Matrix::Rotation(angle, axis, true));
            }
        }
    }

    if (clearTwist) {
        unit->m_worldModel->SetBoneFlags(KEY_BONE_SPINE_LOW, 0, ModelBones::F_PROCEDURAL);
        unit->m_worldModel->SetBoneFlags(KEY_BONE_HEAD, 0, ModelBones::F_PROCEDURAL);
    }

    if (pitchBone) {
        unit->m_worldModel->SetBoneFlags(KEY_BONE_SPINE_LOW, ModelBones::F_PROCEDURAL, ModelBones::F_PROCEDURAL);
        C3Vector axis(0.0f, 1.0f, 0.0f);
        CM2Model* model = unit->m_worldModel;
        model->SetBoneProceduralTransform(KEY_BONE_SPINE_LOW, C44Matrix::Rotation(-Units::GetPitch(unit), axis, true));
    }

    Units::RotateWheels(unit);
    unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_TURNING;

    if (!(unit.State().m_movement->m_flags & MOVEMENTFLAG_LOCOMOTION_MASK) && (unit->m_obj->m_guid != ClntObjMgrGetActivePlayer() || !static_cast<CGPlayer_C*>(unit.Object())->m_lootTarget.m_guid) && (Units::GetClientStandState(unit) == UNIT_STANDING)) {
        if (turn > 0.00001f) {
            unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_TURNING_LEFT;
        } else if (turn < -0.00001f) {
            unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_TURNING_RIGHT;
        }

        uint32_t sequence = unit->GetObjectModel()->GetBoneSequenceId(M2_KEY_BONE_NONE);
        uint32_t flags = unit.State().m_movement->m_flags;
        uint32_t wanted = sequence;

        if ((flags & MOVEMENTFLAG_TURN_LEFT) || (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_TURNING_LEFT)) {
            wanted = 11;
        } else if ((flags & MOVEMENTFLAG_TURN_RIGHT) || (unit.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_TURNING_RIGHT)) {
            wanted = 12;
        } else if (sequence == 11 || sequence == 12) {
            wanted = 0;
        }

        // WoWFix335 npc-turn-attack-anim: original calls UpdateBaseAnimation(0, -1) when CanPlayTurnAnim() is nonzero
        if (sequence != wanted) {
            Units::CanPlayTurnAnim(unit);
        }
    }

    CM2Model* worldModel = unit->m_worldModel;

    if (worldModel) {
        if (unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_HIDE_BODY) {
            worldModel->m_runtimeFlags |= M2_FLAGS::M2_UNKNOWN_4000;
        } else {
            worldModel->m_runtimeFlags &= ~M2_FLAGS::M2_UNKNOWN_4000;
        }
    }

    Units::UpdateDelayedSpellVisualKits(unit);
}

void Units::RotateWheels(Unit unit) {
    if (!unit.State().m_wheels.m_wheelMask) {
        return;
    }

    CM2Model* model = unit->GetObjectModel();
    STORM_ASSERT(model->IsLoaded());
    int32_t elapsedMs = FrameTime::s_curTimeMs - unit.State().m_wheels.m_lastWheelUpdateTime;

    if (elapsedMs <= 1) {
        elapsedMs = 1;
    } else if (elapsedMs >= 500) {
        elapsedMs = 500;
    }

    CMovement_C* movement = unit.State().m_movement;
    unit.State().m_wheels.m_lastWheelUpdateTime = FrameTime::s_curTimeMs;
    uint32_t flags = movement->m_flags;
    float elapsed = elapsedMs * 0.001f;
    float distance;

    if (flags & (MOVEMENTFLAG_STRAFE_MASK | MOVEMENTFLAG_FORWARD)) {
        distance = movement->m_currentSpeed * elapsed;
    } else if (flags & MOVEMENTFLAG_BACKWARD) {
        distance = -(movement->m_currentSpeed * elapsed);
    } else {
        distance = 0.0f;
    }

    float turn;

    if (flags & MOVEMENTFLAG_TURN_LEFT) {
        turn = (-movement->m_turnRate - unit.State().m_facing->m_smoothTarget.m_velocity) * elapsed;
    } else if (flags & MOVEMENTFLAG_TURN_RIGHT) {
        turn = (movement->m_turnRate - unit.State().m_facing->m_smoothTarget.m_velocity) * elapsed;
    } else {
        turn = -(elapsed * unit.State().m_facing->m_smoothTarget.m_velocity);
    }

    CMoveSpline* spline = movement->m_spline;

    if ((spline && !(spline->flags & SPLINEFLAG_NO_SPLINE) && (spline->flags & SPLINEFLAG_FLYING)) || (flags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK)) {
        for (int32_t i = 0; i < NUM_WHEEL_KEY_BONES; i++) {
            if ((1 << i) & unit.State().m_wheels.m_wheelMask) {
                model->SetBoneFlags(KEY_BONE_WHEEL1 + i, ModelBones::F_PROCEDURAL, ModelBones::F_PROCEDURAL);
                C3Vector axis(0.0f, 1.0f, 0.0f);
                model->SetBoneProceduralTransform(KEY_BONE_WHEEL1 + i, C44Matrix::Rotation(unit.State().m_wheels.m_wheelAngles[i], axis, true));
            }
        }
    } else {
        for (int32_t i = 0; i < NUM_WHEEL_KEY_BONES; i++) {
            if ((1 << i) & unit.State().m_wheels.m_wheelMask) {
                C3Vector pivot = model->GetBonePivot(KEY_BONE_WHEEL1 + i);

                if (fabsf(pivot.z) > 0.001f) {
                    C44Matrix transform = model->m_worldTransform;
                    float scale = CMath::sqrt_(transform.a1 * transform.a1 + transform.a0 * transform.a0 + transform.a2 * transform.a2);
                    pivot.x = pivot.x * scale;
                    pivot.y = pivot.y * scale;
                    pivot.z = pivot.z * scale;
                    unit.State().m_wheels.m_wheelAngles[i] = (pivot.y * turn + distance) / pivot.z + unit.State().m_wheels.m_wheelAngles[i];

                    while (unit.State().m_wheels.m_wheelAngles[i] < -PI) {
                        unit.State().m_wheels.m_wheelAngles[i] = unit.State().m_wheels.m_wheelAngles[i] + TWO_PI;
                    }

                    while (unit.State().m_wheels.m_wheelAngles[i] > PI) {
                        unit.State().m_wheels.m_wheelAngles[i] = unit.State().m_wheels.m_wheelAngles[i] - TWO_PI;
                    }
                }

                model->SetBoneFlags(KEY_BONE_WHEEL1 + i, ModelBones::F_PROCEDURAL, ModelBones::F_PROCEDURAL);
                C3Vector axis(0.0f, 1.0f, 0.0f);
                model->SetBoneProceduralTransform(KEY_BONE_WHEEL1 + i, C44Matrix::Rotation(unit.State().m_wheels.m_wheelAngles[i], axis, true));
            }
        }
    }
}

void UnitBase::Render(CGObject_C& object) {
    Unit unit = Unit::Of(object);

    Units::RenderAutoTrackCursor(unit);
}

BOOL UnitBase::ShouldFadeout(CGObject_C& object) {
    Unit unit = Unit::Of(object);

    int32_t render = 0;
    int32_t fade = 0;
    unit->ShouldRender(1, render, fade);
    return fade == 0;
}

float UnitBase::GetBaseAlpha(const CGObject_C& object) {
    Unit unit = Unit::Of(object);

    if (unit.State().m_appearance->m_displayInfo) {
        return unit.State().m_appearance->m_displayInfo->modelAlpha * (1.0f / 255.0f);
    }

    return 1.0f;
}

bool Units::HasNoShadowBlob(Unit unit) {
    if (unit.State().m_stats) {
        return (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_HAS_NO_SHADOW_BLOB) != 0;
    }

    return false;
}

void Units::InitWheels(Unit unit) {
    unit.State().m_wheels.m_wheelMask = 0;
    CM2Model* model = unit->GetObjectModel();
    STORM_ASSERT(model->IsLoaded());

    for (uint32_t bone = KEY_BONE_WHEEL1; bone <= KEY_BONE_WHEEL8; bone++) {
        if (model->HasBone(bone)) {
            unit.State().m_wheels.m_wheelMask |= 1 << (bone - KEY_BONE_WHEEL1);
            unit.State().m_wheels.m_wheelAngles[bone - KEY_BONE_WHEEL1] = 0.0f;
        }
    }
}

void UnitBase::ApplyAlpha(CGObject_C& object, uint32_t time) {
    Unit unit = Unit::Of(object);

    CM2Model* model = unit->GetObjectModel();

    if (unit->m_fade->m_skipMountAlpha) {
        model = unit->m_worldModel;
    }

    if (!model) {
        return;
    }

    if (unit->m_fade->m_fadeDuration) {
        if (static_cast<int32_t>(time - unit->m_fade->m_fadeStartTime - unit->m_fade->m_fadeDuration) < 0) {
            unit->m_fade->m_alpha = unit->m_fade->m_fadeStartAlpha + static_cast<int32_t>((time - unit->m_fade->m_fadeStartTime) * (unit->m_fade->m_fadeEndAlpha - unit->m_fade->m_fadeStartAlpha)) / static_cast<int32_t>(unit->m_fade->m_fadeDuration);
        } else {
            unit->m_fade->m_alpha = unit->m_fade->m_fadeEndAlpha;
            unit->m_fade->m_fadeDuration = 0;
        }
    }

    model->SetFadeAlpha(static_cast<float>(unit->m_fade->m_alphaScale) * unit->m_fade->m_alpha * (1.0f / 65025.0f));
}

void Units::SetMaxAlpha(Unit unit, float alpha) {
    Unit transport;

    if (Units::IsSeatedInVehicle(unit) && (transport = Unit::Find(WOWGUID{ unit->GetTransportGUID() }))) {
        CM2Model* model = unit->GetObjectModel();

        if (model && model->m_attachParent == transport->GetObjectModel()) {
            unit->m_fade->m_alphaScale = static_cast<uint8_t>(CMath::fint_(255.0f));
        } else {
            unit->m_fade->m_alphaScale = static_cast<uint8_t>(CMath::ftol_round_0_255_(alpha * 255.0f));
        }
    } else {
        unit->m_fade->m_alphaScale = static_cast<uint8_t>(CMath::ftol_round_0_255_(alpha * 255.0f));
    }

    CVehicle_C* vehicle = unit.State().m_vehicle;

    if (vehicle && vehicle->m_vehicleRec) {
        for (CPassenger* passenger = vehicle->m_passengers.Head(); passenger; passenger = vehicle->m_passengers.Next(passenger)) {
            Unit other = Unit::Find(*passenger->m_ownerGuid);

            if (other) {
                Units::SetMaxAlpha(other, alpha);
            }
        }
    }
}

BOOL UnitBase::ShouldFadeIn(const CGObject_C& object) {
    Unit unit = Unit::Of(object);
    const CGUnitData* fields = &unit.Fields();

    if ((fields->unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_DO_NOT_FADE_IN) || (fields->unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_SPAWNING) || (fields->visFlags & UNIT_VIS_FLAG_CREEP)) {
        return FALSE;
    }

    if (!Units::HasVehicleTransport(unit)) {
        return TRUE;
    }

    Unit transport = Unit::Find(WOWGUID{ unit->GetTransportGUID() });

    if (!transport) {
        return FALSE;
    }

    VehicleSeatRec* seat = Units::GetVehicleSeatRec(transport, static_cast<uint8_t>(unit.State().m_movement->m_transportSeat));
    return (seat && seat->m_attachmentID < 0) || transport->m_fade->m_fadeDuration == 0;
}

void Units::StartProceduralFade(Unit unit, uint8_t alpha, uint32_t type, uint32_t time, uint32_t hold, uint32_t endAlpha) {
    if (type < 12) {
        unit->m_fade->m_proceduralFadeAlpha = alpha;
        unit->m_fade->m_proceduralFadeType = type;
        unit->m_fade->m_proceduralFadeStart = FrameTime::s_curTimeMs;
        unit->m_fade->m_proceduralFadeDuration = time + hold;
        unit->m_fade->m_proceduralFadeEndAlpha = endAlpha;
        unit->DoFade(alpha, time);
    }
}

void Units::ApplyModelFade(Unit unit) {
    float alpha = unit->GetBaseAlpha();
    CEffect* effect = Units::Effects(unit).m_auraEffects;
    uint32_t time = DEFAULT_MODEL_FADE_TIME;

    if (effect) {
        alpha *= effect->m_alpha;

        if (effect->m_fadeTime) {
            time = effect->m_fadeTime;
        }
    }

    unit->DoFade(alpha, time);
}
