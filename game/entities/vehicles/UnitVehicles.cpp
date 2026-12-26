#include "engine/storm/storm.h"
#include "game/entities/objects/Types.h"
#include "engine/base/CDataStore.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/math/cmath.h"
#include "game/data/records/VehicleRec.h"
#include "game/data/records/VehicleSeatRec.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerState.h"
#include <cstdint>
#include <windows.h>
#include "game/entities/movement/Movement.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAnimation.h"
#include "game/entities/units/UnitBehaviour.h"
#include "game/entities/units/UnitFrame.h"
#include "game/entities/units/UnitMotion.h"
#include "game/entities/units/UnitMoves.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/Units.h"
#include "game/entities/vehicles/UnitVehicles.h"
#include "game/world/camera/VehicleCamera_C.h"
#include "game/entities/vehicles/VehiclePassenger_C.h"
#include "game/entities/vehicles/Vehicle_C.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/world/camera/Camera.h"
#include "game/ui/input/InputControl.h"
#include "game/ui/action-bars/PetInfo.h"
#include "game/ui/framework/ScriptEvents.h"
#include "game/ui/framework/Types.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/world/time/FrameTime.h"
#include "game/network/client-services/ClientServices.h"
#include "game/spells/Types.h"
#include "game/entities/appearance/Types.h"
#include "game/data/Types.h"
#include <cfloat>
#include <cmath>
#include <new>
#include <typeinfo>
#include <cstring>
#include "engine/console/ConsoleVar.h"
#include "engine/models/M2Model.h"
#include "engine/models/M2Scene.h"
#include "engine/models/M2Shared.h"
#include "engine/platform/TimeManager.h"
#include "engine/services/SysMessage.h"
#include "engine/math/C33Matrix.h"
#include "engine/math/crandom.h"
#include "game/entities/appearance/CharacterComponent.h"
#include "game/data/cache/CreatureStats_C.h"
#include "game/data/cache/DBCacheInstances.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/AnimationDataRec.h"
#include "game/data/records/AreaGroupRec.h"
#include "game/data/records/AreaTableRec.h"
#include "game/data/records/ChrClassesRec.h"
#include "game/data/records/ChrRacesRec.h"
#include "game/data/records/CreatureDisplayInfoRec.h"
#include "game/data/records/CreatureModelDataRec.h"
#include "game/data/records/CreatureMovementInfoRec.h"
#include "game/data/records/CreatureSoundDataRec.h"
#include "game/data/records/EmotesRec.h"
#include "game/data/records/FactionRec.h"
#include "game/data/records/FactionTemplateRec.h"
#include "game/data/records/ItemDisplayInfoRec.h"
#include "game/data/records/ItemRec.h"
#include "game/data/records/SpellRec.h"
#include "game/data/records/SpellVisualKitRec.h"
#include "game/data/records/SpellVisualRec.h"
#include "game/data/records/UnitBloodLevelsRec.h"
#include "game/entities/effects/CDrawBowString.h"
#include "game/ui/world-overlay/PlayerName.h"
#include "game/ui/world-overlay/WorldText.h"
#include "game/spells/Spell_C.h"
#include "game/spells/SpellEnums.h"
#include "game/spells/SpellVisuals.h"
#include "game/network/connection/NetClient.h"
#include "game/network/Types.h"
#include "game/entities/movement/SplineMove.h"
#include "game/data/cache/CreatureStats.h"
#include "game/entities/objects/Object.h"
#include "game/entities/corpses/Corpses.h"
#include "game/entities/effects/Effect_C.h"
#include "game/entities/game-objects/GameObjects.h"
#include "game/entities/items/Items.h"
#include "game/entities/effects/Missile_C.h"
#include "game/entities/movement/Movement_C.h"
#include "game/entities/effects/ObjectEffect.h"
#include "game/entities/units/UnitMissileTrajectory_C.h"
#include "game/entities/manager/CClientObjCreate.h"
#include "game/sound/SoundInterface2.h"
#include "game/ui/action-bars/ActionBarFrame.h"
#include "game/ui/pvp/BattlefieldInfo.h"
#include "game/ui/chat/ChatBubbleFrame.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/map/MinimapFrame.h"
#include "game/ui/world-overlay/NamePlateFrame.h"
#include "game/ui/group/PartyFrame.h"
#include "game/ui/group/RaidInfo.h"
#include "game/ui/abilities/SpellBookFrame.h"
#include "game/world/AreaList.h"
#include "game/world/weather/MapWeather.h"
#include "game/world/World.h"
#include <malloc.h>
#include "engine/ui/frames/CLayoutFrame.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/math/geometry/CAaSphere.h"
#include "third-party/zlib/zlib.h"
#include "game/data/cache/GameObjectStats_C.h"
#include "game/data/records/CreatureDisplayInfoExtraRec.h"
#include "game/data/records/CreatureFamilyRec.h"
#include "game/data/records/EnvironmentalDamageRec.h"
#include "game/data/records/MapRec.h"
#include "game/data/records/SkillLineAbilityRec.h"
#include "game/data/records/SkillRaceClassInfoRec.h"
#include "game/data/records/SoundEntriesRec.h"
#include "game/data/records/SpellDispelTypeRec.h"
#include "game/data/records/SpellMissileMotionRec.h"
#include "game/data/records/SpellShapeshiftFormRec.h"
#include "game/data/records/SpellVisualEffectNameRec.h"
#include "game/data/records/TerrainTypeRec.h"
#include "game/data/records/UnitBloodRec.h"
#include "game/data/names/NameCache.h"
#include "game/data/names/PetNameCache.h"
#include "game/world/shadows/ProjectTex.h"
#include "game/data/dbc/tables.h"
#include "game/entities/effects/WTOBJECT.h"
#include "game/world/time/GameTime.h"
#include "game/entities/effects/ViolenceLevels.h"
#include "game/ui/character-select/ComponentData.h"
#include "game/spells/SpellTable.h"
#include "game/spells/Spell.h"
#include "game/entities/movement/CMovementStatus.h"
#include "game/entities/movement/MovementShared.h"
#include "game/entities/units/UnitCombat_C.h"
#include "game/entities/units/UnitCombatLog_C.h"
#include "game/sound/UnitSound_C.h"
#include "game/entities/objects/WGUID.h"
#include "engine/memory/ObjectAlloc.h"
#include "game/ui/character/BarberShop.h"
#include "game/ui/inventory/CGBankInfo.h"
#include "game/ui/chat/ChatFrame.h"
#include "game/ui/abilities/ClassTrainerFrame.h"
#include "game/ui/pvp/DuelInfo.h"
#include "game/ui/quests/GossipInfo.h"
#include "game/ui/guild/GuildBankFrame.h"
#include "game/ui/trade/MailInfo.h"
#include "game/ui/quests/QuestFrame.h"
#include "game/ui/character/ReputationInfo.h"
#include "game/ui/unit-frames/RuneInfo.h"
#include "game/ui/character/StableInfo.h"
#include "game/ui/map/TaxiMapFrame.h"
#include "game/ui/unit-frames/TotemInfo.h"
#include "game/ui/support/Tutorial.h"
#include "game/ui/input/Cursor.h"
#include "game/ui/world-overlay/SmartScreenRect.h"
#include "game/ui/tooltips/Tooltip.h"
#include "game/world/map/CMap.h"

int32_t UnitBase::AddPassenger(CGObject_C& object, CPassenger* passenger, int32_t reason) {
    Unit unit = Unit::Of(object);

    STORM_ASSERT(!unit->IsDisabled());
    STORM_ASSERT(unit.State().m_vehicle);

    if (!unit.State().m_vehicle) {
        return 0;
    }

    return unit.State().m_vehicle->AddPassenger(passenger);
}

void UnitBase::CleanUpVehicleBoneAnimsBeforeObjectModelChange(CGObject_C& object) {
    Unit unit = Unit::Of(object);

    CVehicle_C* vehicle = unit.State().m_vehicle;

    if (!vehicle || !(vehicle->m_flags & CVehicle_C::FLAGS::BONE_ANIMS_PLAYING)) {
        return;
    }

    CM2Model* model = vehicle->m_unit->GetObjectModel();

    if (!model) {
        return;
    }

    if (model->IsLoaded(0, 0)) {
        for (uint32_t bone = 0; bone < NUM_KEY_BONES; bone++) {
            if (vehicle->TestBoneAnimBit(bone)) {
                vehicle->PlayBoneAnimOrFallback(model, bone);
            }
        }
    }

    vehicle->ClearBoneAnimBits();

    for (uint32_t i = 0; i < CVehicle_C::MAX_BONE_ANIM_LISTENERS; i++) {
        vehicle->m_boneAnimListeners[i].m_guid = WOWGUID();
    }

    vehicle->m_flags &= ~CVehicle_C::FLAGS::BONE_ANIMS_PLAYING;
    vehicle->m_forceFacingGuid = WOWGUID();
}

BOOL Units::VehiclePassengerIsTransitionAllowed(Unit unit, const VehicleSeatRec* seat, BOOL checkSeat) {
    return (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_ALLOW_VEHICLE_TRANSITION) || (checkSeat && seat && (seat->m_flagsB & VEHICLE_SEAT_FLAGS_B::VEHICLE_SEAT_FLAG_B_ALLOW_PASSENGER_TRANSITION));
}

void Units::VehiclePassengerInitWorldCameraState() {
    Units::s_vehiclePassengerCameraActive = 0;
    Units::s_vehiclePassengerCameraVehicle = nullptr;
    Units::s_vehiclePassengerCameraSeat = nullptr;
}

void Units::VehiclePassengerOnUninit(Unit unit) {
    unit.State().m_vehiclePassenger = nullptr;
}

BOOL Units::HasVehicleTransport(Unit unit) {
    return unit.State().m_movement->GetTransportGUID().IsVehicle() || unit.State().m_movement->GetTransportGUID().IsPlayer();
}

Unit Units::FindRootVehicle(Unit unit, Unit stop) {
    Unit other = unit;

    if (unit == stop && unit.State().m_vehicle && unit.State().m_vehicle->m_vehicleRec) {
        return unit;
    }

    WOWGUID guid = { unit->GetTransportGUID() };

    if (guid.IsVehicle() || guid.IsPlayer()) {
        other = Unit::Find(guid);

        if (!other) {
            return nullptr;
        }

        while (other != stop) {
            guid.m_guid = other->GetTransportGUID();

            if (!guid.IsVehicle() && !guid.IsPlayer()) {
                break;
            }

            other = Unit::Find(guid);

            if (!other) {
                return nullptr;
            }
        }

        return other;
    }

    if (other.State().m_vehicle && other.State().m_vehicle->m_vehicleRec) {
        return other;
    }

    return nullptr;
}

Unit Units::FindRootVehicleOfPassengerChain(Unit unit, Unit stop) {
    Unit other = unit;
    WOWGUID guid = unit.State().m_vehiclePassenger ? unit.State().m_vehiclePassenger->m_transitionVehicleGuid : WOWGUID();

    if (!guid) {
        if (!unit.State().m_vehicle || !unit.State().m_vehicle->m_vehicleRec) {
            return nullptr;
        }

        return other;
    }

    other = Unit::Find(guid);

    if (!other) {
        return nullptr;
    }

    while (other != stop) {
        guid = other.State().m_vehiclePassenger ? other.State().m_vehiclePassenger->m_transitionVehicleGuid : WOWGUID();

        if (!guid) {
            break;
        }

        other = Unit::Find(guid);

        if (!other) {
            return nullptr;
        }
    }

    return other;
}

bool Units::IsVehiclePreventingTurning(Unit unit) {
    if (!Units::HasVehicleTransport(unit)) {
        return false;
    }

    Unit transport = Unit::Find(unit.State().m_movement->GetTransportGUID());

    if (!transport || !transport.State().m_vehicle) {
        return false;
    }

    VehicleSeatRec* seat = transport.State().m_vehicle->GetVehicleSeatRec(static_cast<uint8_t>(unit.State().m_movement->m_transportSeat));
    return seat && !(seat->m_flags & VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_ALLOW_TURNING);
}

bool Units::IsAlteredFormTransitionPreventingMovement(Unit unit) {
    if (!Units::IsLocalClientControlled(unit)) {
        return false;
    }

    CVehiclePassenger_C* passenger = unit.State().m_vehiclePassenger;

    if (passenger && passenger->m_state && passenger->m_state != CVehiclePassenger_C::TRANSITION_STATE::STATE_RIDING) {
        return true;
    }

    if (passenger && (passenger->m_flags & VEHICLE_PASSENGER_FLAGS::VEHICLE_PASSENGER_FLAG_WAITING_FOR_TRANSITION_ANIM)) {
        return true;
    }

    Unit charmer = Unit::Find(unit.Fields().unitFieldCharmedby);

    if (charmer) {
        CVehiclePassenger_C* charmerPassenger = charmer.State().m_vehiclePassenger;

        if (!charmerPassenger
            || ((charmerPassenger->m_state == CVehiclePassenger_C::STATE_NONE || charmerPassenger->m_state == CVehiclePassenger_C::STATE_RIDING)
                && !(charmerPassenger->m_flags & VEHICLE_PASSENGER_FLAGS::VEHICLE_PASSENGER_FLAG_WAITING_FOR_TRANSITION_ANIM))) {
            return Units::IsInVehicle(charmer) && (charmerPassenger->m_flags & VEHICLE_PASSENGER_FLAGS::VEHICLE_PASSENGER_FLAG_MOVEMENT_STOPPED);
        }

        return true;
    }

    if (!(unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_POSSESSED) && unit->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return true;
    }

    return false;
}

void Units::ConvertVehicleCameraRelativeFacingToTransportRelativeFacing(Unit unit, float& facing) {
    if (unit.State().m_vehicleCamera) {
        CGObject_C* relativeTo = ClntObjMgrObjectPtr(WOWGUID{ unit.State().m_vehicleCamera->GetRelativeTo() }, TYPE_OBJECT, __FILE__, __LINE__);
        CVehicleCamera_C::ConvertFromRawToWorld(facing, relativeTo);
        facing = unit.State().m_movement->GetRawFacing(facing);
    }
}

void Units::UpdateVehicleUISliders(Unit unit, const VehicleRec* vehicleRec) {
    int32_t enable = unit && !Units::IsAlteredFormTransitionPreventingMovement(unit);

    if (enable && vehicleRec && (vehicleRec->m_flags & VehicleRec::FLAGS::ADJUSTABLE_AIM_ANGLE)) {
        FrameScript_SignalEvent(SCRIPT_EVENT_VEHICLE_ANGLE_SHOW, "%d", 1);
    } else {
        FrameScript_SignalEvent(SCRIPT_EVENT_VEHICLE_ANGLE_SHOW, nullptr);
    }

    if (enable && vehicleRec && (vehicleRec->m_flags & VehicleRec::FLAGS::ADJUSTABLE_AIM_POWER)) {
        FrameScript_SignalEvent(SCRIPT_EVENT_VEHICLE_POWER_SHOW, "%d", 1);
    } else {
        FrameScript_SignalEvent(SCRIPT_EVENT_VEHICLE_POWER_SHOW, nullptr);
    }

    if (unit) {
        CGInputControl::GetActive();
        CGInputControl::SendUIVehicleAngleUpdate(Units::GetPitch(unit));
    }
}

int32_t Units::VehiclePassengerShouldWaitForVehicleTransitionAnim(Unit unit, uint64_t transport, uint8_t seat) {
    if (transport == unit->GetTransportGUID() && seat == unit.State().m_movement->m_transportSeat) {
        return 0;
    }

    WOWGUID transportGuid = { transport };
    bool entering = transportGuid.IsVehicle() || transportGuid.IsPlayer();
    WOWGUID guid;

    if (entering) {
        guid.m_guid = transport;
    } else {
        if (!Units::HasVehicleTransport(unit)) {
            return 0;
        }

        guid.m_guid = unit->GetTransportGUID();
    }

    Unit other = Unit::Find(guid);

    if (!other) {
        return 0;
    }

    CVehicle_C* vehicle = other.State().m_vehicle;

    if (!vehicle) {
        return 0;
    }

    VehicleSeatRec* seatRec = vehicle->GetVehicleSeatRec(entering ? seat : unit.State().m_movement->m_transportSeat);

    if (!seatRec) {
        return 0;
    }

    CVehicle_C* animVehicle = vehicle->FindVehicleToPlayBoneAnim();

    if (entering) {
        if (!(seatRec->m_flags & VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_HAS_VEHICLE_ENTER_ANIM)) {
            return 0;
        }

        uint32_t anim = seatRec->m_vehicleEnterAnim;

        if (anim > (ANIM_COUNT - 1)) {
            return 0;
        }

        return animVehicle->CanPlayBoneAnim(anim) ? 1 : 0;
    }

    if (!(seatRec->m_flags & (Units::IsVehicleExitVoluntary(unit)
        ? VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_HAS_VEHICLE_EXIT_ANIM_ON_VOLUNTARY_EXIT
        : VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_HAS_VEHICLE_EXIT_ANIM_ON_FORCED_EXIT))) {
        return 0;
    }

    uint32_t anim = seatRec->m_vehicleExitAnim;
    return anim <= (ANIM_COUNT - 1) && animVehicle->CanPlayBoneAnim(anim);
}

int32_t Units::VehiclePassengerStartWaitingForVehicleTransitionAnim(Unit unit, uint64_t transport, uint8_t seat) {
    WOWGUID transportGuid = { transport };
    int32_t entering = transportGuid.IsVehicle() || transportGuid.IsPlayer();
    WOWGUID guid;

    if (entering) {
        guid.m_guid = transport;
    } else {
        if (!Units::HasVehicleTransport(unit)) {
            return 0;
        }

        guid.m_guid = unit->GetTransportGUID();
    }

    Unit other = Unit::Find(guid);

    if (!other) {
        return 0;
    }

    CVehicle_C* vehicle = other.State().m_vehicle;

    if (!vehicle) {
        return 0;
    }

    VehicleSeatRec* seatRec = vehicle->GetVehicleSeatRec(entering ? seat : unit.State().m_movement->m_transportSeat);

    if (!seatRec) {
        return 0;
    }

    if (unit.State().m_vehiclePassenger) {
        unit.State().m_vehiclePassenger->StopWaitingForVehicleTransitionAnim();
    }

    CVehicle_C* animVehicle = vehicle->FindVehicleToPlayBoneAnim();

    if (entering) {
        if (!(seatRec->m_flags & VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_HAS_VEHICLE_ENTER_ANIM)
            || static_cast<uint32_t>(seatRec->m_vehicleEnterAnim) > (ANIM_COUNT - 1)
            || !animVehicle->PlayBoneAnim(seatRec->m_field33512213034, seatRec->m_vehicleEnterAnim)) {
            return 0;
        }

        animVehicle->InstallBoneAnimListener(unit->m_obj->m_guid, seatRec->m_field33512213034, &CVehiclePassenger_C::OnVehicleTransitionAnimEnd);

        if (seatRec->m_flagsB & VEHICLE_SEAT_FLAGS_B::VEHICLE_SEAT_FLAG_B_FORCE_ENTER_ANIM_FACING) {
            animVehicle->SetBoneAnimForceFacing(unit->m_obj->m_guid, seatRec->m_field33512213034);
        }
    } else {
        if (!(seatRec->m_flags & (Units::IsVehicleExitVoluntary(unit)
            ? VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_HAS_VEHICLE_EXIT_ANIM_ON_VOLUNTARY_EXIT
            : VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_HAS_VEHICLE_EXIT_ANIM_ON_FORCED_EXIT))
            || static_cast<uint32_t>(seatRec->m_vehicleExitAnim) > (ANIM_COUNT - 1)
            || !animVehicle->PlayBoneAnim(seatRec->m_vehicleExitAnimBone, seatRec->m_vehicleExitAnim)) {
            return 0;
        }

        if (unit.State().m_vehiclePassenger) {
            unit.State().m_vehiclePassenger->StopBoneAnimIfSameBone(animVehicle->m_unit->m_obj->m_guid, seatRec);
        }

        animVehicle->InstallBoneAnimListener(unit->m_obj->m_guid, seatRec->m_vehicleExitAnimBone, &CVehiclePassenger_C::OnVehicleTransitionAnimEnd);
    }

    if (!unit.State().m_vehiclePassenger) {
        unit.State().m_vehiclePassenger = CVehiclePassenger_C::Alloc(unit);
    }

    unit.State().m_vehiclePassenger->StartWaitingForVehicleTransitionAnim(WOWGUID{ transport }, seat, seatRec, entering, animVehicle);
    return 1;
}

void Units::DestroyVehicleCamera(Unit unit) {
    if (!unit.State().m_vehicleCamera) {
        return;
    }

    Unit other = Unit::Find(unit.State().m_vehicleCamera->m_nextCameraGuid);
    CVehicleCamera_C* camera = unit.State().m_vehicleCamera;
    camera->Destroy();
    unit.State().m_vehicleCamera = nullptr;
    CGCamera* activeCamera = CGWorldFrame::GetActiveCamera();

    if (activeCamera && activeCamera->m_vehicleCamera == camera) {
        activeCamera->OnVehicleCameraDestroyed();
    }

    if (other) {
        Units::OnVehicleCameraPossiblyUnneeded(other);
    }
}

Unit Units::GetRootVehicleUnit(Unit unit) {
    if (unit.State().m_vehiclePassenger) {
        return unit.State().m_vehiclePassenger->GetStoredRootVehicleUnit();
    }

    return Units::FindRootVehicle(unit, nullptr);
}

void Units::PlayVehicleExitEndAnimation(Unit unit, const VehicleSeatRec* seat, uint32_t anim) {
    if (!seat || !(seat->m_flags & VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_FORCE_EXIT_END_ANIM) || anim == INVALID_ANIMATION) {
        uint32_t flags = unit.State().m_movement->m_flags;

        if (flags & MOVEMENTFLAG_FALLING) {
            Units::PlayBaseAnimation(unit, ANIM_FALL, ANIM_PLAY_FLAGS::PLAY_NONE);
            unit.State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_FALL_LAND_PENDING;
            return;
        }

        if (flags & MOVEMENTFLAG_SWIMMING) {
            Units::PlayBaseAnimation(unit, ANIM_SWIM_IDLE, ANIM_PLAY_FLAGS::PLAY_NONE);
            return;
        }

        if ((flags & MOVEMENTFLAG_FLYING) || anim == INVALID_ANIMATION) {
            return;
        }
    }

    Units::PlayBaseAnimation(unit, anim, ANIM_PLAY_FLAGS::PLAY_NO_BLEND);
}

void Units::OnVehicleCameraPossiblyUnneeded(Unit unit) {
    CVehicleCamera_C* camera = unit.State().m_vehicleCamera;

    if (!camera || static_cast<int8_t>(camera->m_flags) < 0) {
        return;
    }

    CGCamera* active = CGWorldFrame::GetActiveCamera();

    if (active) {
        CVehicleCamera_C* current = active->m_vehicleCamera;

        while (current) {
            if (current == unit.State().m_vehicleCamera) {
                return;
            }

            if (!current->m_nextCameraGuid) {
                break;
            }

            Unit other = Unit::Find(current->m_nextCameraGuid);

            if (!other) {
                break;
            }

            current = other.State().m_vehicleCamera;
        }
    }

    Units::DestroyVehicleCamera(unit);
}

void Units::VehiclePassengerOnUpdateTransport(Unit unit, WOWGUID transport, uint8_t seat, BOOL deferred) {
    if (!(unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_POST_INIT_COMPLETE) && !deferred) {
        return;
    }

    Unit root = unit.State().m_vehiclePassenger ? unit.State().m_vehiclePassenger->GetStoredRootVehicleUnit() : Units::FindRootVehicle(unit, nullptr);

    if (root) {
        Units::SetMaxAlpha(root, 1.0f);
    }

    WOWGUID guid = transport;
    Unit vehicle;

    if (guid.IsVehicle() || guid.IsPlayer()) {
        vehicle = Unit::Find(guid);

        if (!vehicle) {
            guid = WOWGUID{ 0 };
            seat = 0xFF;

            if (!unit.State().m_vehiclePassenger || !unit.State().m_vehiclePassenger->m_transitionVehicleGuid) {
                return;
            }
        }
    } else {
        vehicle = nullptr;
    }

    if (!unit.State().m_vehiclePassenger) {
        if (!guid) {
            return;
        }

        unit.State().m_vehiclePassenger = CVehiclePassenger_C::Alloc(unit);
    }

    STORM_ASSERT(unit.State().m_vehiclePassenger->GetUnit() == unit);
    unit.State().m_vehiclePassenger->OnUpdateTransport(guid, seat, vehicle, deferred);

    if (unit.State().m_vehicleCamera) {
        unit.State().m_vehicleCamera->BeginTransition(FrameTime::s_curTimeMs);

        if (!unit.State().m_vehicleCamera->m_state) {
            Units::DestroyVehicleCamera(unit);
        }
    } else {
        Units::OnVehicleCameraPossiblyNeeded(unit);
    }
}

uint32_t Units::IsStrafingDisabled(Unit unit) {
    return unit.State().m_movement->m_moveFlags2 & MOVEFLAG2_NO_STRAFE;
}

void Units::SetVehicleExitVoluntary(Unit unit, BOOL enable) {
    unit.State().m_movement->SetVehicleExitVoluntary(enable);
}

void Units::OnDismissControlledVehicleLocal(Unit unit, uint32_t eventTime) {
    unit.State().m_movement->OnDismissControlledVehicleLocal(eventTime);
}

void Units::OnChangeSeatsOnControlledVehicleLocal(Unit unit, uint32_t eventTime, WOWGUID transport, uint8_t seat) {
    unit.State().m_movement->OnChangeSeatsOnControlledVehicleLocal(eventTime, transport, seat);
}

BOOL Units::ShouldUseVehicleSeatExitAnimation(Unit unit, const VehicleSeatRec* rec) {
    STORM_ASSERT(rec);

    return rec->m_flags & (Units::IsVehicleExitVoluntary(unit)
        ? VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_USE_EXIT_ANIM_ON_VOLUNTARY_EXIT
        : VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_USE_EXIT_ANIM_ON_FORCED_EXIT);
}

uint32_t Units::IsVehicleCurrentlyUnstoppable(Unit unit) {
    VehicleRec* vehicle = unit.State().m_vehicle ? unit.State().m_vehicle->m_vehicleRec : nullptr;

    if (!vehicle) {
        return 0;
    }

    return vehicle->m_flags & ((unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK) ? VehicleRec::FLAGS::UNSTOPPABLE_SWIMMING_OR_FLYING : VehicleRec::FLAGS::UNSTOPPABLE_GROUND);
}

void Units::SignalPlayerGainsVehicleDataEvent(Unit unit) {
    VehicleRec* vehicleRec = unit.State().m_vehicle ? unit.State().m_vehicle->m_vehicleRec : nullptr;
    WOWGUID guid = unit->m_obj->m_guid;
    int32_t count;
    char** tokens = Script_GetTokenIDsFromGUID(guid, &count);

    for (int32_t i = 0; i < count; i++) {
        FrameScript_SignalEvent(SCRIPT_EVENT_PLAYER_GAINS_VEHICLE_DATA, "%s%d", tokens[i], vehicleRec ? vehicleRec->m_vehicleUiindicatorID : 0);
    }
}

void Units::SignalPlayerLosesVehicleDataEvent(Unit unit) {
    WOWGUID guid = unit->m_obj->m_guid;
    int32_t count;
    char** tokens = Script_GetTokenIDsFromGUID(guid, &count);

    for (int32_t i = 0; i < count; i++) {
        FrameScript_SignalEvent(SCRIPT_EVENT_PLAYER_LOSES_VEHICLE_DATA, "%s", tokens[i]);
    }
}

int32_t Units::DeferVehicleTransitionSpline(Unit unit, CDataStore* msg, uint64_t transport, uint8_t seat) {
    if (unit.State().m_vehiclePassenger) {
        unit.State().m_vehiclePassenger->DeleteAllDeferredVehicleTransitionAnimSplines();
        unit.State().m_vehiclePassenger->StopWaitingForVehicleTransitionAnim();
    }

    int32_t result = Units::VehiclePassengerShouldWaitForVehicleTransitionAnim(unit, transport, seat);

    if (!result) {
        return result;
    }

    unit.State().m_movement->FlushMoveQueue(0, 0);

    if (!unit.State().m_vehiclePassenger) {
        unit.State().m_vehiclePassenger = CVehiclePassenger_C::Alloc(unit);
    }

    unit.State().m_vehiclePassenger->StartDeferringVehicleTransitionAnimSpline(msg);

    if (!Units::VehiclePassengerStartWaitingForVehicleTransitionAnim(unit, transport, seat)) {
        unit.State().m_vehiclePassenger->ExecuteAllDeferredVehicleTransitionAnimSplines();
    }

    return 1;
}

void Units::VehiclePassengerUpdateWorldCameraState(Unit unit, VehicleRec* vehicleRec, VehicleSeatRec* seatRec, uint32_t startTime, uint32_t endTime) {
    CGCamera* camera = CGWorldFrame::GetActiveCamera();

    if (!camera) {
        return;
    }

    uint32_t active = 0;

    if (unit.State().m_vehiclePassenger && (unit.State().m_vehiclePassenger->m_state == CVehiclePassenger_C::TRANSITION_STATE::STATE_ENTER_DELAY || unit.State().m_vehiclePassenger->m_state == CVehiclePassenger_C::TRANSITION_STATE::STATE_ENTERING || unit.State().m_vehiclePassenger->m_state == CVehiclePassenger_C::TRANSITION_STATE::STATE_RIDING)) {
        active = 1;
    }

    if (Units::s_vehiclePassengerCameraActive == active && Units::s_vehiclePassengerCameraVehicle == vehicleRec && Units::s_vehiclePassengerCameraSeat == seatRec) {
        return;
    }

    uint32_t restoreZoom = camera->m_flags & CGCamera::FLAGS::FLAG_VEHICLE_EXIT_ZOOM;
    Units::s_vehiclePassengerCameraVehicle = vehicleRec;
    Units::s_vehiclePassengerCameraActive = active;
    Units::s_vehiclePassengerCameraSeat = seatRec;
    int32_t resetMin = 1;
    int32_t resetMax = 1;
    float duration = static_cast<float>(endTime - startTime) * 0.001f;

    if (!active) {
        camera->SetVehicleZoomEnabled(0, duration, restoreZoom == 0);
        camera->SetDesiredVehicleYawOffset(0.0f, startTime, endTime);
        camera->SetDesiredVehiclePitchOffset(0.0f, startTime, endTime);
        camera->SetVehicleTrackingStyle(CGCamera::VEHICLE_TRACKING_STYLE::TRACKING_USER_STYLE);
    } else {
        if (seatRec && (seatRec->m_flags & VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_ENABLE_VEHICLE_ZOOM)) {
            camera->SetVehicleZoomEnabled(1, duration, 1);
            restoreZoom = 0;
        } else if (seatRec && (seatRec->m_flagsB & VEHICLE_SEAT_FLAGS_B::VEHICLE_SEAT_FLAG_B_CAMERA_USE_SEAT_ZOOM)) {
            camera->SetVehicleZoomEnabled(0, duration, 0);
            float current = camera->m_distance;
            float target = current;
            uint32_t flagsB = seatRec->m_flagsB;
            int32_t hasMin = flagsB & VEHICLE_SEAT_FLAGS_B::VEHICLE_SEAT_FLAG_B_CAMERA_HAS_ZOOM_MIN;
            int32_t hasMax = flagsB & VEHICLE_SEAT_FLAGS_B::VEHICLE_SEAT_FLAG_B_CAMERA_HAS_ZOOM_MAX;
            uint32_t wasRestore = restoreZoom;
            restoreZoom = 0;
            float minDistance = hasMin ? seatRec->m_cameraSeatZoomMin : camera->GetDefaultZoomMinDistance();
            float maxDistance = hasMax ? seatRec->m_cameraSeatZoomMax : CGCamera::GetDefaultZoomMaxDistance();

            if (seatRec->m_flagsB & VEHICLE_SEAT_FLAGS_B::VEHICLE_SEAT_FLAG_B_CAMERA_HAS_ENTER_ZOOM) {
                float preferred = seatRec->m_cameraEnteringZoom;

                if (preferred > current && !(seatRec->m_flagsB & VEHICLE_SEAT_FLAGS_B::VEHICLE_SEAT_FLAG_B_CAMERA_SKIP_ZOOM_OUT)) {
                    target = preferred;
                }

                if (preferred < target && !(seatRec->m_flagsB & VEHICLE_SEAT_FLAGS_B::VEHICLE_SEAT_FLAG_B_CAMERA_SKIP_ZOOM_IN)) {
                    target = preferred;
                }

                if (!hasMin && minDistance > preferred) {
                    hasMin = 1;
                    minDistance = preferred;
                }

                if (!hasMax && maxDistance < preferred) {
                    hasMax = 1;
                    maxDistance = preferred;
                }
            }

            if (hasMin) {
                resetMin = 0;
                camera->SetVehicleSeatZoomMinDistance(minDistance);

                if (minDistance > target) {
                    target = minDistance;
                }
            }

            if (hasMax) {
                resetMax = 0;
                camera->SetVehicleSeatZoomMaxDistance(maxDistance);

                if (maxDistance < target) {
                    target = maxDistance;
                }
            }

            if (fnotequalz(current, target, 0.001f)) {
                if (!wasRestore) {
                    camera->SetVehicleExitZoomDistance(current);
                }

                camera->ZoomToDistance(target, startTime, duration, 1);
            }
        } else {
            camera->SetVehicleZoomEnabled(0, duration, restoreZoom == 0);
        }

        camera->SetDesiredVehicleYawOffset(vehicleRec ? vehicleRec->m_cameraYawOffset : 0.0f, startTime, endTime);
        camera->SetDesiredVehiclePitchOffset(vehicleRec ? vehicleRec->m_cameraPitchOffset : 0.0f, startTime, endTime);

        if (seatRec
            && (seatRec->m_flags & VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_CAN_CONTROL)
            && (seatRec->m_flagsB & VEHICLE_SEAT_FLAGS_B::VEHICLE_SEAT_FLAG_B_CAMERA_FACING_INTERPOLATION_MASK)) {
            camera->SetVehicleTrackingStyle(CGCamera::VEHICLE_TRACKING_STYLE::TRACKING_IGNORE_FACING);
        } else {
            camera->SetVehicleTrackingStyle(CGCamera::VEHICLE_TRACKING_STYLE::TRACKING_FOLLOW_FACING);
        }
    }

    if (restoreZoom) {
        camera->ZoomToDistance(camera->m_vehicleExitZoomDistance, startTime, duration, 1);
        camera->ClearVehicleExitZoomDistance();
    }

    if (resetMin) {
        camera->SetVehicleSeatZoomMinDistanceToDefault();
    }

    if (resetMax) {
        camera->SetVehicleSeatZoomMaxDistanceToDefault();
    }
}

void Units::VehiclePassengerUpdateWorldCameraStateInstantly(Unit unit) {
    CVehiclePassenger_C* passenger = unit.State().m_vehiclePassenger;
    VehicleRec* vehicleRec = passenger ? passenger->m_vehicleRec : nullptr;

    if (passenger) {
        Units::VehiclePassengerUpdateWorldCameraState(unit, vehicleRec, passenger->m_seatRec, FrameTime::s_curTimeMs, FrameTime::s_curTimeMs);
    } else {
        Units::VehiclePassengerUpdateWorldCameraState(unit, vehicleRec, nullptr, FrameTime::s_curTimeMs, FrameTime::s_curTimeMs);
    }
}

void Units::CreateVehicleData(Unit unit, const CClientObjCreate* create, int32_t vehicleId) {
    if (unit.State().m_vehicle) {
        unit.State().m_vehicle->ReceiveVehicleRecIDFromServer(vehicleId);
        return;
    }

    unit.State().m_vehicle = CVehicle_C::Create(create, unit, vehicleId);

    if ((unit->m_modelFlags & OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_POST_INITED) && Units::IsActivePlayer(unit)) {
        Units::SignalPlayerGainsVehicleDataEvent(unit);
    }
}

void Units::DestroyVehicleData(Unit unit, int32_t removePassengers) {
    if (!unit.State().m_vehicle) {
        return;
    }

    unit.State().m_vehicle->Destroy(removePassengers);
    unit.State().m_vehicle = nullptr;

    if (Units::IsActivePlayer(unit)) {
        Units::SignalPlayerLosesVehicleDataEvent(unit);
    }
}

void Units::VehicleExit(Unit unit) {
    Player player = ClntObjMgrGetActivePlayerObj();

    if (unit->m_obj->m_guid == Units::s_activeMover && player && player->GetTransportGUID() == unit->m_obj->m_guid.m_guid) {
        CGPetInfo::PetDismiss();
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_REQUEST_VEHICLE_EXIT));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Units::VehiclePrevSeat(Unit unit) {
    Player player = ClntObjMgrGetActivePlayerObj();
    WOWGUID guid = unit->m_obj->m_guid;

    if (guid == Units::s_activeMover && player && player->GetTransportGUID() == guid.m_guid) {
        if (player.State().m_vehiclePassenger) {
            player.State().m_vehiclePassenger->StopMovement();
        }

        unit.State().m_movement->OnChangeSeatsOnControlledVehicleLocal(FrameTime::s_curTimeMs, WOWGUID(), 0xFF);
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_REQUEST_VEHICLE_PREV_SEAT));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Units::VehicleNextSeat(Unit unit) {
    Player player = ClntObjMgrGetActivePlayerObj();
    WOWGUID guid = unit->m_obj->m_guid;

    if (guid == Units::s_activeMover && player && player->GetTransportGUID() == guid.m_guid) {
        if (player.State().m_vehiclePassenger) {
            player.State().m_vehiclePassenger->StopMovement();
        }

        unit.State().m_movement->OnChangeSeatsOnControlledVehicleLocal(FrameTime::s_curTimeMs, WOWGUID(), 1);
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_REQUEST_VEHICLE_NEXT_SEAT));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

int32_t Units::SwitchToVehicleSeat(Unit unit, Unit vehicle, int32_t virtualSeat) {
    CVehicle_C* root = vehicle.State().m_vehicle;
    const CVehicle_C* target;
    uint8_t seat;

    if (!root || !root->m_vehicleRec || !root->GetVehicleAndSeatFromVirtualSeat(virtualSeat, target, seat)) {
        return 0;
    }

    VehicleSeatRec* seatRec = target->GetVehicleSeatRec(seat);

    if (!seatRec
        || const_cast<CVehicle_C*>(target)->FindPassengerUnit(seat)
        || !(seatRec->m_flags & VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_CAN_SWITCH)
        || !CGInputControl::GetActive()
        || !CGInputControl::GetActive()->IsVehicleSeatFlagSet(VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_CAN_SWITCH)) {
        return 0;
    }

    if (unit->GetTransportGUID() != Units::s_activeMover.m_guid) {
        CDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_REQUEST_VEHICLE_SWITCH_SEAT));
        SmartGUID guid;
        guid.m_guid = target->m_unit->m_obj->m_guid.m_guid;
        msg << guid;
        msg.Put(seat);
        msg.Finalize();
        ClientServices::Send2(&msg);
        return 1;
    }

    Unit mover = Unit::Find(Units::s_activeMover);

    if (!mover) {
        return 1;
    }

    if (unit.State().m_vehiclePassenger) {
        unit.State().m_vehiclePassenger->StopMovement();
    }

    Units::OnChangeSeatsOnControlledVehicleLocal(mover, FrameTime::s_curTimeMs, target->m_unit->m_obj->m_guid, seat);
    return 1;
}

void Units::CheckVehicleExitOnCast(Unit unit) {
    VehicleSeatRec* seat = unit.State().m_vehiclePassenger ? unit.State().m_vehiclePassenger->m_seatRec : nullptr;

    if (!seat || !(seat->m_flagsB & VEHICLE_SEAT_FLAGS_B::VEHICLE_SEAT_FLAG_B_EXIT_ON_CAST)) {
        return;
    }

    Player player = ClntObjMgrGetActivePlayerObj();

    if (unit->m_obj->m_guid != Units::s_activeMover || !player || player->GetTransportGUID() != unit->m_obj->m_guid.m_guid) {
        Units::VehicleExit(unit);
    }
}

CVehicleCamera_C* Units::CreateVehicleCamera(Unit unit) {
    Units::DestroyVehicleCamera(unit);
    unit.State().m_vehicleCamera = CVehicleCamera_C::Create(unit, FrameTime::s_curTimeMs);

    if (!unit.State().m_vehicleCamera) {
        return nullptr;
    }

    if (!unit.State().m_vehicleCamera->m_state) {
        Units::DestroyVehicleCamera(unit);
        return nullptr;
    }

    CGCamera* camera = CGWorldFrame::GetActiveCamera();

    if (camera) {
        camera->PickVehicleCamera();
    }

    return unit.State().m_vehicleCamera;
}

void Units::OnVehicleCameraPossiblyNeeded(Unit unit) {
    if (!unit.State().m_vehiclePassenger || !unit.State().m_vehiclePassenger->m_state || unit.State().m_vehicleCamera) {
        return;
    }

    CGCamera* camera = CGWorldFrame::GetActiveCamera();

    if (!camera) {
        return;
    }

    CVehicleCamera_C* activeVehicleCamera = camera->m_vehicleCamera;
    Unit player = Unit::From(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (Units::IsActivePlayer(unit) || unit->m_obj->m_guid == camera->m_targetGUID || (player && Units::FindRootVehicleOfPassengerChain(player, unit) == unit) || (activeVehicleCamera && activeVehicleCamera->m_unit && activeVehicleCamera->m_unit != player && Units::FindRootVehicleOfPassengerChain(activeVehicleCamera->m_unit, unit) == unit)) {
        Units::CreateVehicleCamera(unit);

        if (unit.State().m_vehicleCamera && unit.State().m_vehicleCamera != camera->m_vehicleCamera && !unit.State().m_vehicleCamera->AttachToHierarchy()) {
            Units::DestroyVehicleCamera(unit);
        }
    }
}
