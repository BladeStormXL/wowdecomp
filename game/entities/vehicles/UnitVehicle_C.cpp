#include "game/entities/vehicles/UnitVehicle_C.h"
#include "engine/storm/storm.h"
#include "game/entities/objects/Types.h"
#include "engine/base/CDataStore.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/math/cmath.h"
#include "game/data/records/VehicleRec.h"
#include "game/data/records/VehicleSeatRec.h"
#include "game/entities/players/Player_C.h"
#include "game/entities/units/Unit_C.h"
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
#include "game/entities/units/Unit_C.h"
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
#include "game/data/db/DBClient.h"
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
#include "game/data/db/tables.h"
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
    CGUnit_C* unit = static_cast<CGUnit_C*>(&object);

    STORM_ASSERT(!unit->IsDisabled());
    STORM_ASSERT(unit->State().m_vehicle);

    if (!unit->State().m_vehicle) {
        return 0;
    }

    return unit->State().m_vehicle->AddPassenger(passenger);
}

void UnitBase::CleanUpVehicleBoneAnimsBeforeObjectModelChange(CGObject_C& object) {
    CGUnit_C* unit = static_cast<CGUnit_C*>(&object);

    CVehicle_C* vehicle = unit->State().m_vehicle;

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

BOOL CGUnit_C::VehiclePassengerIsTransitionAllowed(const VehicleSeatRec* seat, BOOL checkSeat) const {
    return (this->State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_ALLOW_VEHICLE_TRANSITION) || (checkSeat && seat && (seat->m_flagsB & VEHICLE_SEAT_FLAGS_B::VEHICLE_SEAT_FLAG_B_ALLOW_PASSENGER_TRANSITION));
}

void CGUnit_C::VehiclePassengerInitWorldCameraState() {
    CGUnit_C::s_vehiclePassengerCameraActive = 0;
    CGUnit_C::s_vehiclePassengerCameraVehicle = nullptr;
    CGUnit_C::s_vehiclePassengerCameraSeat = nullptr;
}

void CGUnit_C::VehiclePassengerOnUninit() {
    this->State().m_vehiclePassenger = nullptr;
}

BOOL CGUnit_C::HasVehicleTransport() const {
    return this->State().m_movement->GetTransportGUID().IsVehicle() || this->State().m_movement->GetTransportGUID().IsPlayer();
}

CGUnit_C* CGUnit_C::FindRootVehicle(CGUnit_C* stop) {
    CGUnit_C* unit = this;

    if (this == stop && this->State().m_vehicle && this->State().m_vehicle->m_vehicleRec) {
        return this;
    }

    WOWGUID guid = { this->GetTransportGUID() };

    if (guid.IsVehicle() || guid.IsPlayer()) {
        unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(guid, TYPE_UNIT, __FILE__, __LINE__));

        if (!unit) {
            return nullptr;
        }

        while (unit != stop) {
            guid.m_guid = unit->GetTransportGUID();

            if (!guid.IsVehicle() && !guid.IsPlayer()) {
                break;
            }

            unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(guid, TYPE_UNIT, __FILE__, __LINE__));

            if (!unit) {
                return nullptr;
            }
        }

        return unit;
    }

    if (unit->State().m_vehicle && unit->State().m_vehicle->m_vehicleRec) {
        return unit;
    }

    return nullptr;
}

CGUnit_C* CGUnit_C::FindRootVehicleOfPassengerChain(CGUnit_C* stop) {
    CGUnit_C* unit = this;
    WOWGUID guid = this->State().m_vehiclePassenger ? this->State().m_vehiclePassenger->m_transitionVehicleGuid : WOWGUID();

    if (!guid) {
        if (!this->State().m_vehicle || !this->State().m_vehicle->m_vehicleRec) {
            return nullptr;
        }

        return unit;
    }

    unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(guid, TYPE_UNIT, __FILE__, __LINE__));

    if (!unit) {
        return nullptr;
    }

    while (unit != stop) {
        guid = unit->State().m_vehiclePassenger ? unit->State().m_vehiclePassenger->m_transitionVehicleGuid : WOWGUID();

        if (!guid) {
            break;
        }

        unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(guid, TYPE_UNIT, __FILE__, __LINE__));

        if (!unit) {
            return nullptr;
        }
    }

    return unit;
}

bool CGUnit_C::IsVehiclePreventingTurning() const {
    if (!this->HasVehicleTransport()) {
        return false;
    }

    CGUnit_C* transport = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(this->State().m_movement->GetTransportGUID(), TYPE_UNIT, __FILE__, __LINE__));

    if (!transport || !transport->State().m_vehicle) {
        return false;
    }

    VehicleSeatRec* seat = transport->State().m_vehicle->GetVehicleSeatRec(static_cast<uint8_t>(this->State().m_movement->m_transportSeat));
    return seat && !(seat->m_flags & VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_ALLOW_TURNING);
}

bool CGUnit_C::IsAlteredFormTransitionPreventingMovement() const {
    if (!this->IsLocalClientControlled()) {
        return false;
    }

    CVehiclePassenger_C* passenger = this->State().m_vehiclePassenger;

    if (passenger && passenger->m_state && passenger->m_state != CVehiclePassenger_C::TRANSITION_STATE::STATE_RIDING) {
        return true;
    }

    if (passenger && (passenger->m_flags & VEHICLE_PASSENGER_FLAGS::VEHICLE_PASSENGER_FLAG_WAITING_FOR_TRANSITION_ANIM)) {
        return true;
    }

    CGUnit_C* charmer = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(this->Fields().unitFieldCharmedby, TYPE_UNIT, __FILE__, __LINE__));

    if (charmer) {
        CVehiclePassenger_C* charmerPassenger = charmer->State().m_vehiclePassenger;

        if (!charmerPassenger
            || ((charmerPassenger->m_state == CVehiclePassenger_C::STATE_NONE || charmerPassenger->m_state == CVehiclePassenger_C::STATE_RIDING)
                && !(charmerPassenger->m_flags & VEHICLE_PASSENGER_FLAGS::VEHICLE_PASSENGER_FLAG_WAITING_FOR_TRANSITION_ANIM))) {
            return charmer->IsInVehicle() && (charmerPassenger->m_flags & VEHICLE_PASSENGER_FLAGS::VEHICLE_PASSENGER_FLAG_MOVEMENT_STOPPED);
        }

        return true;
    }

    if (!(this->Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_POSSESSED) && this->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return true;
    }

    return false;
}

void CGUnit_C::ConvertVehicleCameraRelativeFacingToTransportRelativeFacing(float& facing) {
    if (this->State().m_vehicleCamera) {
        CGObject_C* relativeTo = ClntObjMgrObjectPtr(WOWGUID{ this->State().m_vehicleCamera->GetRelativeTo() }, TYPE_OBJECT, __FILE__, __LINE__);
        CVehicleCamera_C::ConvertFromRawToWorld(facing, relativeTo);
        facing = this->State().m_movement->GetRawFacing(facing);
    }
}

void CGUnit_C::UpdateVehicleUISliders(CGUnit_C* unit, const VehicleRec* vehicleRec) {
    int32_t enable = unit && !unit->IsAlteredFormTransitionPreventingMovement();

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
        CGInputControl::SendUIVehicleAngleUpdate(unit->GetPitch());
    }
}

int32_t CGUnit_C::VehiclePassengerShouldWaitForVehicleTransitionAnim(uint64_t transport, uint8_t seat) const {
    if (transport == this->GetTransportGUID() && seat == this->State().m_movement->m_transportSeat) {
        return 0;
    }

    WOWGUID transportGuid = { transport };
    bool entering = transportGuid.IsVehicle() || transportGuid.IsPlayer();
    WOWGUID guid;

    if (entering) {
        guid.m_guid = transport;
    } else {
        if (!this->HasVehicleTransport()) {
            return 0;
        }

        guid.m_guid = this->GetTransportGUID();
    }

    CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(guid, TYPE_UNIT, __FILE__, __LINE__));

    if (!unit) {
        return 0;
    }

    CVehicle_C* vehicle = unit->State().m_vehicle;

    if (!vehicle) {
        return 0;
    }

    VehicleSeatRec* seatRec = vehicle->GetVehicleSeatRec(entering ? seat : this->State().m_movement->m_transportSeat);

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

    if (!(seatRec->m_flags & (this->IsVehicleExitVoluntary()
        ? VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_HAS_VEHICLE_EXIT_ANIM_ON_VOLUNTARY_EXIT
        : VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_HAS_VEHICLE_EXIT_ANIM_ON_FORCED_EXIT))) {
        return 0;
    }

    uint32_t anim = seatRec->m_vehicleExitAnim;
    return anim <= (ANIM_COUNT - 1) && animVehicle->CanPlayBoneAnim(anim);
}

int32_t CGUnit_C::VehiclePassengerStartWaitingForVehicleTransitionAnim(uint64_t transport, uint8_t seat) {
    WOWGUID transportGuid = { transport };
    int32_t entering = transportGuid.IsVehicle() || transportGuid.IsPlayer();
    WOWGUID guid;

    if (entering) {
        guid.m_guid = transport;
    } else {
        if (!this->HasVehicleTransport()) {
            return 0;
        }

        guid.m_guid = this->GetTransportGUID();
    }

    CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(guid, TYPE_UNIT, __FILE__, __LINE__));

    if (!unit) {
        return 0;
    }

    CVehicle_C* vehicle = unit->State().m_vehicle;

    if (!vehicle) {
        return 0;
    }

    VehicleSeatRec* seatRec = vehicle->GetVehicleSeatRec(entering ? seat : this->State().m_movement->m_transportSeat);

    if (!seatRec) {
        return 0;
    }

    if (this->State().m_vehiclePassenger) {
        this->State().m_vehiclePassenger->StopWaitingForVehicleTransitionAnim();
    }

    CVehicle_C* animVehicle = vehicle->FindVehicleToPlayBoneAnim();

    if (entering) {
        if (!(seatRec->m_flags & VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_HAS_VEHICLE_ENTER_ANIM)
            || static_cast<uint32_t>(seatRec->m_vehicleEnterAnim) > (ANIM_COUNT - 1)
            || !animVehicle->PlayBoneAnim(seatRec->m_field33512213034, seatRec->m_vehicleEnterAnim)) {
            return 0;
        }

        animVehicle->InstallBoneAnimListener(this->m_obj->m_guid, seatRec->m_field33512213034, &CVehiclePassenger_C::OnVehicleTransitionAnimEnd);

        if (seatRec->m_flagsB & VEHICLE_SEAT_FLAGS_B::VEHICLE_SEAT_FLAG_B_FORCE_ENTER_ANIM_FACING) {
            animVehicle->SetBoneAnimForceFacing(this->m_obj->m_guid, seatRec->m_field33512213034);
        }
    } else {
        if (!(seatRec->m_flags & (this->IsVehicleExitVoluntary()
            ? VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_HAS_VEHICLE_EXIT_ANIM_ON_VOLUNTARY_EXIT
            : VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_HAS_VEHICLE_EXIT_ANIM_ON_FORCED_EXIT))
            || static_cast<uint32_t>(seatRec->m_vehicleExitAnim) > (ANIM_COUNT - 1)
            || !animVehicle->PlayBoneAnim(seatRec->m_vehicleExitAnimBone, seatRec->m_vehicleExitAnim)) {
            return 0;
        }

        if (this->State().m_vehiclePassenger) {
            this->State().m_vehiclePassenger->StopBoneAnimIfSameBone(animVehicle->m_unit->m_obj->m_guid, seatRec);
        }

        animVehicle->InstallBoneAnimListener(this->m_obj->m_guid, seatRec->m_vehicleExitAnimBone, &CVehiclePassenger_C::OnVehicleTransitionAnimEnd);
    }

    if (!this->State().m_vehiclePassenger) {
        this->State().m_vehiclePassenger = CVehiclePassenger_C::Alloc(this);
    }

    this->State().m_vehiclePassenger->StartWaitingForVehicleTransitionAnim(WOWGUID{ transport }, seat, seatRec, entering, animVehicle);
    return 1;
}

void CGUnit_C::DestroyVehicleCamera() {
    if (!this->State().m_vehicleCamera) {
        return;
    }

    CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(this->State().m_vehicleCamera->m_nextCameraGuid, TYPE_UNIT, __FILE__, __LINE__));
    CVehicleCamera_C* camera = this->State().m_vehicleCamera;
    camera->Destroy();
    this->State().m_vehicleCamera = nullptr;
    CGCamera* activeCamera = CGWorldFrame::GetActiveCamera();

    if (activeCamera && activeCamera->m_vehicleCamera == camera) {
        activeCamera->OnVehicleCameraDestroyed();
    }

    if (unit) {
        unit->OnVehicleCameraPossiblyUnneeded();
    }
}

CGUnit_C* CGUnit_C::GetRootVehicleUnit() {
    if (this->State().m_vehiclePassenger) {
        return this->State().m_vehiclePassenger->GetStoredRootVehicleUnit();
    }

    return this->FindRootVehicle(nullptr);
}

void CGUnit_C::PlayVehicleExitEndAnimation(const VehicleSeatRec* seat, uint32_t anim) {
    if (!seat || !(seat->m_flags & VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_FORCE_EXIT_END_ANIM) || anim == INVALID_ANIMATION) {
        uint32_t flags = this->State().m_movement->m_flags;

        if (flags & MOVEMENTFLAG_FALLING) {
            this->PlayBaseAnimation(ANIM_FALL, ANIM_PLAY_FLAGS::PLAY_NONE);
            this->State().m_animation.m_animFlags |= UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_FALL_LAND_PENDING;
            return;
        }

        if (flags & MOVEMENTFLAG_SWIMMING) {
            this->PlayBaseAnimation(ANIM_SWIM_IDLE, ANIM_PLAY_FLAGS::PLAY_NONE);
            return;
        }

        if ((flags & MOVEMENTFLAG_FLYING) || anim == INVALID_ANIMATION) {
            return;
        }
    }

    this->PlayBaseAnimation(anim, ANIM_PLAY_FLAGS::PLAY_NO_BLEND);
}

void CGUnit_C::OnVehicleCameraPossiblyUnneeded() {
    CVehicleCamera_C* camera = this->State().m_vehicleCamera;

    if (!camera || static_cast<int8_t>(camera->m_flags) < 0) {
        return;
    }

    CGCamera* active = CGWorldFrame::GetActiveCamera();

    if (active) {
        CVehicleCamera_C* current = active->m_vehicleCamera;

        while (current) {
            if (current == this->State().m_vehicleCamera) {
                return;
            }

            if (!current->m_nextCameraGuid) {
                break;
            }

            CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(current->m_nextCameraGuid, TYPE_UNIT, __FILE__, __LINE__));

            if (!unit) {
                break;
            }

            current = unit->State().m_vehicleCamera;
        }
    }

    this->DestroyVehicleCamera();
}

void CGUnit_C::VehiclePassengerOnUpdateTransport(WOWGUID transport, uint8_t seat, BOOL deferred) {
    if (!(this->State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_POST_INIT_COMPLETE) && !deferred) {
        return;
    }

    CGUnit_C* root = this->State().m_vehiclePassenger ? this->State().m_vehiclePassenger->GetStoredRootVehicleUnit() : this->FindRootVehicle(nullptr);

    if (root) {
        root->SetMaxAlpha(1.0f);
    }

    WOWGUID guid = transport;
    CGUnit_C* vehicle;

    if (guid.IsVehicle() || guid.IsPlayer()) {
        vehicle = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(guid, TYPE_UNIT, __FILE__, __LINE__));

        if (!vehicle) {
            guid = WOWGUID{ 0 };
            seat = 0xFF;

            if (!this->State().m_vehiclePassenger || !this->State().m_vehiclePassenger->m_transitionVehicleGuid) {
                return;
            }
        }
    } else {
        vehicle = nullptr;
    }

    if (!this->State().m_vehiclePassenger) {
        if (!guid) {
            return;
        }

        this->State().m_vehiclePassenger = CVehiclePassenger_C::Alloc(this);
    }

    STORM_ASSERT(State().m_vehiclePassenger->GetUnit() == this);
    this->State().m_vehiclePassenger->OnUpdateTransport(guid, seat, vehicle, deferred);

    if (this->State().m_vehicleCamera) {
        this->State().m_vehicleCamera->BeginTransition(FrameTime::s_curTimeMs);

        if (!this->State().m_vehicleCamera->m_state) {
            this->DestroyVehicleCamera();
        }
    } else {
        this->OnVehicleCameraPossiblyNeeded();
    }
}

uint32_t CGUnit_C::IsStrafingDisabled() const {
    return this->State().m_movement->m_moveFlags2 & MOVEFLAG2_NO_STRAFE;
}

void CGUnit_C::SetVehicleExitVoluntary(BOOL enable) {
    this->State().m_movement->SetVehicleExitVoluntary(enable);
}

void CGUnit_C::OnDismissControlledVehicleLocal(uint32_t eventTime) {
    this->State().m_movement->OnDismissControlledVehicleLocal(eventTime);
}

void CGUnit_C::OnChangeSeatsOnControlledVehicleLocal(uint32_t eventTime, WOWGUID transport, uint8_t seat) {
    this->State().m_movement->OnChangeSeatsOnControlledVehicleLocal(eventTime, transport, seat);
}

BOOL CGUnit_C::ShouldUseVehicleSeatExitAnimation(const VehicleSeatRec* rec) const {
    STORM_ASSERT(rec);

    return rec->m_flags & (this->IsVehicleExitVoluntary()
        ? VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_USE_EXIT_ANIM_ON_VOLUNTARY_EXIT
        : VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_USE_EXIT_ANIM_ON_FORCED_EXIT);
}

uint32_t CGUnit_C::IsVehicleCurrentlyUnstoppable() const {
    VehicleRec* vehicle = this->State().m_vehicle ? this->State().m_vehicle->m_vehicleRec : nullptr;

    if (!vehicle) {
        return 0;
    }

    return vehicle->m_flags & ((this->State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK) ? VehicleRec::FLAGS::UNSTOPPABLE_SWIMMING_OR_FLYING : VehicleRec::FLAGS::UNSTOPPABLE_GROUND);
}

void CGUnit_C::SignalPlayerGainsVehicleDataEvent() {
    VehicleRec* vehicleRec = this->State().m_vehicle ? this->State().m_vehicle->m_vehicleRec : nullptr;
    WOWGUID guid = this->m_obj->m_guid;
    int32_t count;
    char** tokens = Script_GetTokenIDsFromGUID(guid, &count);

    for (int32_t i = 0; i < count; i++) {
        FrameScript_SignalEvent(SCRIPT_EVENT_PLAYER_GAINS_VEHICLE_DATA, "%s%d", tokens[i], vehicleRec ? vehicleRec->m_vehicleUiindicatorID : 0);
    }
}

void CGUnit_C::SignalPlayerLosesVehicleDataEvent() {
    WOWGUID guid = this->m_obj->m_guid;
    int32_t count;
    char** tokens = Script_GetTokenIDsFromGUID(guid, &count);

    for (int32_t i = 0; i < count; i++) {
        FrameScript_SignalEvent(SCRIPT_EVENT_PLAYER_LOSES_VEHICLE_DATA, "%s", tokens[i]);
    }
}

int32_t CGUnit_C::DeferVehicleTransitionSpline(CDataStore* msg, uint64_t transport, uint8_t seat) {
    if (this->State().m_vehiclePassenger) {
        this->State().m_vehiclePassenger->DeleteAllDeferredVehicleTransitionAnimSplines();
        this->State().m_vehiclePassenger->StopWaitingForVehicleTransitionAnim();
    }

    int32_t result = this->VehiclePassengerShouldWaitForVehicleTransitionAnim(transport, seat);

    if (!result) {
        return result;
    }

    this->State().m_movement->FlushMoveQueue(0, 0);

    if (!this->State().m_vehiclePassenger) {
        this->State().m_vehiclePassenger = CVehiclePassenger_C::Alloc(this);
    }

    this->State().m_vehiclePassenger->StartDeferringVehicleTransitionAnimSpline(msg);

    if (!this->VehiclePassengerStartWaitingForVehicleTransitionAnim(transport, seat)) {
        this->State().m_vehiclePassenger->ExecuteAllDeferredVehicleTransitionAnimSplines();
    }

    return 1;
}

void CGUnit_C::VehiclePassengerUpdateWorldCameraState(VehicleRec* vehicleRec, VehicleSeatRec* seatRec, uint32_t startTime, uint32_t endTime) {
    CGCamera* camera = CGWorldFrame::GetActiveCamera();

    if (!camera) {
        return;
    }

    uint32_t active = 0;

    if (this->State().m_vehiclePassenger && (this->State().m_vehiclePassenger->m_state == CVehiclePassenger_C::TRANSITION_STATE::STATE_ENTER_DELAY || this->State().m_vehiclePassenger->m_state == CVehiclePassenger_C::TRANSITION_STATE::STATE_ENTERING || this->State().m_vehiclePassenger->m_state == CVehiclePassenger_C::TRANSITION_STATE::STATE_RIDING)) {
        active = 1;
    }

    if (CGUnit_C::s_vehiclePassengerCameraActive == active && CGUnit_C::s_vehiclePassengerCameraVehicle == vehicleRec && CGUnit_C::s_vehiclePassengerCameraSeat == seatRec) {
        return;
    }

    uint32_t restoreZoom = camera->m_flags & CGCamera::FLAGS::FLAG_VEHICLE_EXIT_ZOOM;
    CGUnit_C::s_vehiclePassengerCameraVehicle = vehicleRec;
    CGUnit_C::s_vehiclePassengerCameraActive = active;
    CGUnit_C::s_vehiclePassengerCameraSeat = seatRec;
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

void CGUnit_C::VehiclePassengerUpdateWorldCameraStateInstantly() {
    CVehiclePassenger_C* passenger = this->State().m_vehiclePassenger;
    VehicleRec* vehicleRec = passenger ? passenger->m_vehicleRec : nullptr;

    if (passenger) {
        this->VehiclePassengerUpdateWorldCameraState(vehicleRec, passenger->m_seatRec, FrameTime::s_curTimeMs, FrameTime::s_curTimeMs);
    } else {
        this->VehiclePassengerUpdateWorldCameraState(vehicleRec, nullptr, FrameTime::s_curTimeMs, FrameTime::s_curTimeMs);
    }
}

void CGUnit_C::CreateVehicleData(const CClientObjCreate* create, int32_t vehicleId) {
    if (this->State().m_vehicle) {
        this->State().m_vehicle->ReceiveVehicleRecIDFromServer(vehicleId);
        return;
    }

    this->State().m_vehicle = CVehicle_C::Create(create, this, vehicleId);

    if ((this->m_modelFlags & OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_POST_INITED) && this->IsActivePlayer()) {
        this->SignalPlayerGainsVehicleDataEvent();
    }
}

void CGUnit_C::DestroyVehicleData(int32_t removePassengers) {
    if (!this->State().m_vehicle) {
        return;
    }

    this->State().m_vehicle->Destroy(removePassengers);
    this->State().m_vehicle = nullptr;

    if (this->IsActivePlayer()) {
        this->SignalPlayerLosesVehicleDataEvent();
    }
}

void CGUnit_C::VehicleExit() {
    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

    if (this->m_obj->m_guid == CGUnit_C::s_activeMover && player && player->GetTransportGUID() == this->m_obj->m_guid.m_guid) {
        CGPetInfo::PetDismiss();
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_REQUEST_VEHICLE_EXIT));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void CGUnit_C::VehiclePrevSeat() {
    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();
    WOWGUID guid = this->m_obj->m_guid;

    if (guid == CGUnit_C::s_activeMover && player && player->GetTransportGUID() == guid.m_guid) {
        if (player->State().m_vehiclePassenger) {
            player->State().m_vehiclePassenger->StopMovement();
        }

        this->State().m_movement->OnChangeSeatsOnControlledVehicleLocal(FrameTime::s_curTimeMs, WOWGUID(), 0xFF);
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_REQUEST_VEHICLE_PREV_SEAT));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void CGUnit_C::VehicleNextSeat() {
    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();
    WOWGUID guid = this->m_obj->m_guid;

    if (guid == CGUnit_C::s_activeMover && player && player->GetTransportGUID() == guid.m_guid) {
        if (player->State().m_vehiclePassenger) {
            player->State().m_vehiclePassenger->StopMovement();
        }

        this->State().m_movement->OnChangeSeatsOnControlledVehicleLocal(FrameTime::s_curTimeMs, WOWGUID(), 1);
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_REQUEST_VEHICLE_NEXT_SEAT));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

int32_t CGUnit_C::SwitchToVehicleSeat(CGUnit_C* vehicle, int32_t virtualSeat) {
    CVehicle_C* root = vehicle->State().m_vehicle;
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

    if (this->GetTransportGUID() != CGUnit_C::s_activeMover.m_guid) {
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

    CGUnit_C* mover = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(CGUnit_C::s_activeMover, TYPE_UNIT, __FILE__, __LINE__));

    if (!mover) {
        return 1;
    }

    if (this->State().m_vehiclePassenger) {
        this->State().m_vehiclePassenger->StopMovement();
    }

    mover->OnChangeSeatsOnControlledVehicleLocal(FrameTime::s_curTimeMs, target->m_unit->m_obj->m_guid, seat);
    return 1;
}

void CGUnit_C::CheckVehicleExitOnCast() {
    VehicleSeatRec* seat = this->State().m_vehiclePassenger ? this->State().m_vehiclePassenger->m_seatRec : nullptr;

    if (!seat || !(seat->m_flagsB & VEHICLE_SEAT_FLAGS_B::VEHICLE_SEAT_FLAG_B_EXIT_ON_CAST)) {
        return;
    }

    CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

    if (this->m_obj->m_guid != CGUnit_C::s_activeMover || !player || player->GetTransportGUID() != this->m_obj->m_guid.m_guid) {
        this->VehicleExit();
    }
}

CVehicleCamera_C* CGUnit_C::CreateVehicleCamera() {
    this->DestroyVehicleCamera();
    this->State().m_vehicleCamera = CVehicleCamera_C::Create(this, FrameTime::s_curTimeMs);

    if (!this->State().m_vehicleCamera) {
        return nullptr;
    }

    if (!this->State().m_vehicleCamera->m_state) {
        this->DestroyVehicleCamera();
        return nullptr;
    }

    CGCamera* camera = CGWorldFrame::GetActiveCamera();

    if (camera) {
        camera->PickVehicleCamera();
    }

    return this->State().m_vehicleCamera;
}

void CGUnit_C::OnVehicleCameraPossiblyNeeded() {
    if (!this->State().m_vehiclePassenger || !this->State().m_vehiclePassenger->m_state || this->State().m_vehicleCamera) {
        return;
    }

    CGCamera* camera = CGWorldFrame::GetActiveCamera();

    if (!camera) {
        return;
    }

    CVehicleCamera_C* activeVehicleCamera = camera->m_vehicleCamera;
    CGUnit_C* player = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (this->IsActivePlayer() || this->m_obj->m_guid == camera->m_targetGUID || (player && player->FindRootVehicleOfPassengerChain(this) == this) || (activeVehicleCamera && activeVehicleCamera->m_unit && activeVehicleCamera->m_unit != player && activeVehicleCamera->m_unit->FindRootVehicleOfPassengerChain(this) == this)) {
        this->CreateVehicleCamera();

        if (this->State().m_vehicleCamera && this->State().m_vehicleCamera != camera->m_vehicleCamera && !this->State().m_vehicleCamera->AttachToHierarchy()) {
            this->DestroyVehicleCamera();
        }
    }
}
