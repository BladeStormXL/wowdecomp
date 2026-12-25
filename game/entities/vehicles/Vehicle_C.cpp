#include "game/entities/vehicles/Vehicle_C.h"
#include "engine/base/CDataStore.h"
#include "engine/base/ObjectAlloc.h"
#include "engine/models/M2Model.h"
#include "engine/storm/storm.h"
#include "game/data/db/DBClient.h"
#include "game/network/Types.h"
#include "game/entities/movement/Movement.h"
#include "game/ecs/Ecs.h"
#include "game/entities/units/Unit_C.h"
#include "game/entities/vehicles/VehiclePassenger_C.h"
#include "game/entities/movement/Passenger.h"
#include "game/entities/manager/CClientObjCreate.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/world/camera/Camera.h"
#include "game/world/time/FrameTime.h"
#include "game/network/client-services/ClientServices.h"

static const char* s_vehicleSeatTypes[3] = { "None", "Root", "Child" };

CVehicleHeap* CVehicle_C::s_vehiclePool;

static int32_t s_inBoneAnimEnd;

uint32_t CVehicle_C::IsRootBoneAnimPlaying() const {
    return this->TestBoneAnimBit(KEY_BONE_ROOT);
}

int32_t CVehicle_C::InstallBoneAnimListener(WOWGUID guid, uint32_t boneId, void (*callback)(CGUnit_C* unit, BOOL& keepListening, TSGrowableArray<CVehiclePassenger_C*>& passengers)) {
    if (boneId >= NUM_KEY_BONES) {
        boneId = KEY_BONE_ROOT;
    }

    uint32_t i = 0;

    while (this->m_boneAnimListeners[i].m_guid) {
        if (++i >= 16) {
            return 0;
        }
    }

    this->m_boneAnimListeners[i].m_guid = guid;
    this->m_boneAnimListeners[i].m_boneId = boneId;
    this->m_boneAnimListeners[i].m_callback = callback;
    return 1;
}

void CVehicle_C::UninstallBoneAnimListener(WOWGUID guid) {
    for (uint32_t i = 0; i < MAX_BONE_ANIM_LISTENERS; i++) {
        if (this->m_boneAnimListeners[i].m_guid == guid) {
            this->m_boneAnimListeners[i].m_guid = WOWGUID();
        }
    }
}

void CVehicle_C::SetBoneAnimForceFacing(WOWGUID guid, uint32_t boneId) {
    if (boneId >= NUM_KEY_BONES) {
        boneId = KEY_BONE_ROOT;
    }

    this->m_forceFacingGuid = guid;
    this->m_forceFacingBone = boneId;
}

bool CVehicle_C::IsMirroringAnimsToPassengers() const {
    return this->m_mirroringAnimsMask != 0;
}

void CVehicle_C::OnPassengerStartMirroringAnims(uint8_t seat) {
    this->m_mirroringAnimsMask |= 1 << seat;
}

void CVehicle_C::OnPassengerStopMirroringAnims(uint8_t seat) {
    this->m_mirroringAnimsMask &= ~(1 << seat);
}

void CVehicle_C::InitSystem() {
    delete s_vehiclePool;

    CVehicleHeap* pool = static_cast<CVehicleHeap*>(SMemAlloc(sizeof(CVehicleHeap), __FILE__, __LINE__, 0));

    if (pool) {
        pool->m_heapId = ObjectAllocAddHeap(sizeof(CVehicle_C), 16, "Vehicle", true);
        s_vehiclePool = pool;
    } else {
        s_vehiclePool = nullptr;
    }
}

void CVehicle_C::UninitSystem() {
    if (s_vehiclePool) {
        delete s_vehiclePool;
        s_vehiclePool = nullptr;
    }
}

VehicleSeatRec* CVehicle_C::GetVehicleSeatRec(uint8_t seat) const {
    if (seat >= 8 || !this->m_vehicleRec) {
        return nullptr;
    }

    return g_vehicleSeatDB.GetRecord(this->m_vehicleRec->m_seatID[seat]);
}

BOOL CVehicle_C::IsSuppressingCameraPitchWhileMouseAiming() const {
    if (!(this->m_unit->State().m_movement->m_flags & (MOVEMENTFLAG_SWIMMING | MOVEMENTFLAG_FLYING)) && this->m_vehicleRec && (this->m_vehicleRec->m_flags & VehicleRec::FLAGS::MOUSE_AIM_CAMERA_PITCH_MASK) == VehicleRec::FLAGS::ALLOW_CAMERA_PITCH_INPUT) {
        return 1;
    }

    return 0;
}

uint32_t CVehicle_C::IsBoneAnimPlaying(uint32_t bone) const {
    if (bone == KEY_BONE_ROOT) {
        return 0;
    }

    if (bone >= NUM_KEY_BONES) {
        bone = KEY_BONE_ROOT;
    }

    return this->TestBoneAnimBit(bone);
}

BOOL CVehicle_C::HasHighPriorityCastingAnim() const {
    if (this->m_vehicleRec && (this->m_vehicleRec->m_flags & VehicleRec::FLAGS::HIGH_PRIORITY_CASTING_ANIMATION)) {
        CGUnit_C* unit = this->m_unit;

        if ((unit->State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING) || unit->State().m_animation.m_specialIdleAnim != -1) {
            return 1;
        }
    }

    return 0;
}

BOOL CVehicle_C::HasHighPriorityAnim() const {
    if (this->TestBoneAnimBit(KEY_BONE_ROOT)) {
        return 1;
    }

    if (!this->m_vehicleRec || !(this->m_vehicleRec->m_flags & VehicleRec::FLAGS::HIGH_PRIORITY_CASTING_ANIMATION)) {
        return 0;
    }

    CGUnit_C* unit = this->m_unit;

    if (!(unit->State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING) && unit->State().m_animation.m_specialIdleAnim == -1) {
        return 0;
    }

    return 1;
}

void CVehicle_C::EjectPassenger(WOWGUID guid) {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_EJECT_PASSENGER));
    msg.Put(guid.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

int32_t CVehicle_C::GetVirtualSeatCount() const {
    if (!this->m_vehicleRec) {
        return 0;
    }

    int32_t count = 0;

    for (uint32_t i = 0; i < MAX_VEHICLE_SEATS; i++) {
        if (this->m_vehicleRec->m_seatID[i] > 0) {
            count++;
        }
    }

    for (CPassenger* passenger = const_cast<CVehicle_C*>(this)->m_passengers.Head(); passenger; passenger = const_cast<CVehicle_C*>(this)->m_passengers.Next(passenger)) {
        CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(*passenger->m_ownerGuid, TYPE_UNIT, __FILE__, __LINE__));
        CVehicle_C* vehicle = unit->State().m_vehicle;

        if (vehicle && vehicle->m_vehicleRec && !(unit->m_obj->m_type & TYPE_PLAYER)) {
            count += vehicle->GetVirtualSeatCount() - 1;
        }
    }

    return count;
}

int32_t CVehicle_C::GetVehicleAndSeatFromVirtualSeatsRemaining(int32_t& remaining, const CVehicle_C*& vehicle, uint8_t& seat) const {
    if (!this->m_vehicleRec) {
        return 0;
    }

    CGUnit_C* seatUnits[MAX_VEHICLE_SEATS] = {};

    for (CPassenger* passenger = const_cast<CVehicle_C*>(this)->m_passengers.Head(); passenger; passenger = const_cast<CVehicle_C*>(this)->m_passengers.Next(passenger)) {
        CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(*passenger->m_ownerGuid, TYPE_UNIT, __FILE__, __LINE__));
        CVehicle_C* unitVehicle = unit->State().m_vehicle;

        // The seat comes from a packet: a passenger in a seat a vehicle does not have is left out.
        if (unitVehicle && unitVehicle->m_vehicleRec && !(unit->m_obj->m_type & TYPE_PLAYER) && static_cast<uint8_t>(unit->State().m_movement->m_transportSeat) < MAX_VEHICLE_SEATS) {
            seatUnits[static_cast<uint8_t>(unit->State().m_movement->m_transportSeat)] = unit;
        }
    }

    for (uint32_t i = 0; i < MAX_VEHICLE_SEATS; i++) {
        if (seatUnits[i]) {
            if (seatUnits[i]->State().m_vehicle->GetVehicleAndSeatFromVirtualSeatsRemaining(remaining, vehicle, seat)) {
                return 1;
            }
        } else if (this->m_vehicleRec->m_seatID[i] > 0) {
            if (!remaining) {
                vehicle = this;
                seat = static_cast<uint8_t>(i);
                return 1;
            }

            remaining--;
        }
    }

    return 0;
}

CGUnit_C* CVehicle_C::FindPassengerUnit(uint8_t seat) {
    for (CPassenger* passenger = this->m_passengers.Head(); passenger; passenger = this->m_passengers.Next(passenger)) {
        CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(*passenger->m_ownerGuid, TYPE_UNIT, __FILE__, __LINE__));

        if (static_cast<uint8_t>(unit->State().m_movement->m_transportSeat) == seat) {
            return unit;
        }
    }

    return nullptr;
}

int32_t CVehicle_C::GetVirtualSeatInfo(int32_t virtualSeat, const char*& type, const char*& occupant, const char*& realm, int32_t& canEject, int32_t& canSwitch) const {
    const CVehicle_C* vehicle;
    uint8_t seat;

    if (!this->GetVehicleAndSeatFromVirtualSeat(virtualSeat, vehicle, seat)) {
        return 0;
    }

    VehicleSeatRec* seatRec;

    if (seat >= 8 || !vehicle->m_vehicleRec || !(seatRec = g_vehicleSeatDB.GetRecord(vehicle->m_vehicleRec->m_seatID[seat]))) {
        return 0;
    }

    if (seatRec->m_flags & VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_CAN_CONTROL) {
        type = vehicle == this ? s_vehicleSeatTypes[1] : s_vehicleSeatTypes[2];
    } else {
        type = s_vehicleSeatTypes[0];
    }

    realm = nullptr;
    CGUnit_C* passenger = const_cast<CVehicle_C*>(vehicle)->FindPassengerUnit(seat);

    if (passenger) {
        occupant = passenger->GetUnitName(&realm, 1);
    } else {
        occupant = nullptr;
    }

    canEject = seatRec->m_flagsB & VEHICLE_SEAT_FLAGS_B::VEHICLE_SEAT_FLAG_B_EJECTABLE;
    canSwitch = (seatRec->m_flags & VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_CAN_SWITCH) != 0;
    return 1;
}

CVehicle_C::CVehicle_C() = default;

void CVehicle_C::BuildWorldMatrix(const C44Matrix* parent) {
    C44Matrix* matrix = &this->m_worldMatrix;
    matrix->Identity();

    C3Vector position = this->m_unit->GetRawPosition();
    matrix->d0 = position.x;
    matrix->d1 = position.y;
    matrix->d2 = position.z;
    matrix->RotateAroundZ(this->m_unit->GetRawFacing());

    if (parent) {
        *matrix *= *parent;
    }

    for (CPassenger* passenger = this->m_passengers.Head(); passenger; passenger = this->m_passengers.Next(passenger)) {
        WOWGUID guid = *passenger->m_ownerGuid;

        if (guid.IsVehicle() || guid.IsPlayer()) {
            CVehicle_C* vehicle = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(guid, TYPE_UNIT, __FILE__, __LINE__))->State().m_vehicle;

            if (vehicle && vehicle->m_vehicleRec) {
                vehicle->BuildWorldMatrix(matrix);
            }
        }
    }
}

void CVehicle_C::UpdateLargestPassengerBoundsRadius() {
    CVehicle_C* vehicle = this;

    while (true) {
        float previous = vehicle->m_largestPassengerBoundsRadius;
        vehicle->m_largestPassengerBoundsRadius = 0.0f;

        for (CPassenger* passenger = vehicle->m_passengers.Head(); passenger; passenger = vehicle->m_passengers.Next(passenger)) {
            CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(*passenger->m_ownerGuid, TYPE_UNIT, __FILE__, __LINE__));
            CM2Model* model = unit->GetObjectModel();

            if (model && model->IsLoaded(0, 0)) {
                float radius = model->GetBoundingSphere().r;
                CVehicle_C* unitVehicle = unit->State().m_vehicle;

                if (unitVehicle && unitVehicle->m_vehicleRec) {
                    radius = radius + unitVehicle->m_largestPassengerBoundsRadius + unitVehicle->m_largestPassengerBoundsRadius;
                }

                if (radius > vehicle->m_largestPassengerBoundsRadius) {
                    vehicle->m_largestPassengerBoundsRadius = radius;
                }
            }
        }

        if (vehicle->m_largestPassengerBoundsRadius == previous) {
            break;
        }

        CGUnit_C* unit = vehicle->m_unit;
        CVehiclePassenger_C* vehiclePassenger = unit->State().m_vehiclePassenger;

        if (!vehiclePassenger || vehiclePassenger->m_state != CVehiclePassenger_C::TRANSITION_STATE::STATE_RIDING) {
            break;
        }

        CGUnit_C* transport = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(WOWGUID{ unit->GetTransportGUID() }, TYPE_UNIT, __FILE__, __LINE__));

        if (!transport) {
            break;
        }

        CVehicle_C* transportVehicle = transport->State().m_vehicle;

        if (!transportVehicle || !transportVehicle->m_vehicleRec) {
            break;
        }

        vehicle = transportVehicle;
    }
}

void CVehicle_C::UpdateFreeSeatMask() {
    this->m_freeSeatMask = 0;

    if (!this->m_vehicleRec) {
        return;
    }

    uint8_t occupied = 0;

    for (CPassenger* passenger = this->m_passengers.Head(); passenger; passenger = this->m_passengers.Next(passenger)) {
        CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(*passenger->m_ownerGuid, TYPE_UNIT, __FILE__, __LINE__));

        if (unit) {
            occupied |= 1 << static_cast<uint8_t>(unit->State().m_movement->m_transportSeat);
        }
    }

    uint8_t bit = 1;

    for (uint32_t i = 0; i < MAX_VEHICLE_SEATS; i++) {
        if (this->m_vehicleRec->m_seatID[i] && !(occupied & bit)) {
            this->m_freeSeatMask |= bit;
        }

        bit *= 2;
    }
}

int32_t CVehicle_C::GetVehicleAndSeatFromVirtualSeat(int32_t virtualSeat, const CVehicle_C*& vehicle, uint8_t& seat) const {
    return this->GetVehicleAndSeatFromVirtualSeatsRemaining(virtualSeat, vehicle, seat);
}

int32_t CVehicle_C::AddPassenger(CPassenger* passenger) {
    STORM_ASSERT(passenger);

    if (!(passenger->m_passengerFlags & CPassenger::PASSENGER_MOVEMENT)) {
        return 0;
    }

    passenger->m_link.Unlink();
    this->m_passengers.LinkToTail(passenger);
    return 1;
}

void CVehicle_C::Destroy(int32_t removePassengers) {
    if (removePassengers) {
        this->RemoveAllPassengersLocally();
    }

    // Port: the entity of the unit owns the vehicle when there is one, and frees it through ReturnToPool.
    uint64_t entity = this->m_unit ? this->m_unit->m_entity : 0;

    if (entity && Ecs::BoxOf(entity, Ecs::BOX_VEHICLE) == this) {
        Ecs::BoxRelease(entity, Ecs::BOX_VEHICLE);
    } else {
        this->ReturnToPool();
    }
}

void CVehicle_C::ReturnToPool() {
    CVehicle_C::s_vehiclePool->Delete(this);
}

CVehicle_C* CVehicle_C::Create(const CClientObjCreate* create, CGUnit_C* unit, int32_t vehicleId) {
    CVehicle_C* vehicle;
    uint32_t memHandle;
    void* memory = nullptr;

    if (ObjectAlloc(s_vehiclePool->m_heapId, &memHandle, &memory, false)) {
        vehicle = static_cast<CVehicle_C*>(memory);

        if (vehicle) {
            new (vehicle) CVehicle_C();
        }

        vehicle->m_memHandle = memHandle;
    } else {
        vehicle = nullptr;
    }

    vehicle->m_flags = CVehicle_C::FLAGS::NONE;
    vehicle->m_unit = unit;

    float facing;

    if (create) {
        vehicle->m_vehicleRec = g_vehicleDB.GetRecord(create->vehicleId);
        vehicle->m_worldMatrix.Translate(create->move.status.position);
        vehicle->m_worldMatrix.RotateAroundZ(create->move.status.facing);
        facing = create->vehicleOrientation;
    } else {
        vehicle->m_vehicleRec = g_vehicleDB.GetRecord(vehicleId);
        vehicle->m_worldMatrix.Translate(unit->GetPosition());
        vehicle->m_worldMatrix.RotateAroundZ(unit->GetFacing());
        facing = unit->GetRawFacing();
    }

    vehicle->m_rawFacing = facing;
    vehicle->m_largestPassengerBoundsRadius = 0.0f;
    vehicle->UpdateFreeSeatMask();
    vehicle->ClearBoneAnimBits();

    for (uint32_t i = 0; i < MAX_BONE_ANIM_LISTENERS; i++) {
        vehicle->m_boneAnimListeners[i].m_guid = WOWGUID();
    }

    vehicle->m_forceFacingGuid = WOWGUID();
    vehicle->m_forceFacingBone = M2_KEY_BONE_NONE;
    vehicle->m_mirroringAnimsMask = 0;

    if (unit->m_entity) {
        bool attached = Ecs::BoxAttach(unit->m_entity, Ecs::BOX_VEHICLE, vehicle);
        STORM_ASSERT(attached);
        static_cast<void>(attached);
    }

    return vehicle;
}

void CVehicle_C::ReceiveVehicleRecIDFromServer(int32_t vehicleId) {
    this->m_vehicleRec = g_vehicleDB.GetRecord(vehicleId);
    this->UpdateFreeSeatMask();
}

void CVehicle_C::UpdateWorldMatrix() {
    if (!this->m_unit->GetTransportGUID()) {
        this->BuildWorldMatrix(nullptr);
        return;
    }

    CGObject_C* transport = ClntObjMgrObjectPtr(WOWGUID{ this->m_unit->GetTransportGUID() }, TYPE_OBJECT, __FILE__, __LINE__);

    if (transport) {
        C44Matrix transportMatrix = transport->GetMatrix();
        this->BuildWorldMatrix(&transportMatrix);
    }
}

void CVehicleHeap::Delete(CVehicle_C* vehicle) {
    vehicle->~CVehicle_C();
    ObjectFree(this->m_heapId, vehicle->m_memHandle);
}

CVehicle_C* CVehicle_C::FindVehicleToPlayBoneAnim() {
    CGUnit_C* unit = this->m_unit;

    while (unit->State().m_vehiclePassenger && unit->State().m_vehiclePassenger->OverridesModelAnimation()) {
        CGUnit_C* vehicleUnit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(unit->State().m_vehiclePassenger->m_transitionVehicleGuid, TYPE_UNIT, __FILE__, __LINE__));

        if (!vehicleUnit) {
            break;
        }

        unit = vehicleUnit;
    }

    return unit->State().m_vehicle ? unit->State().m_vehicle : this;
}

void CVehicle_C::StartMirroringAnimsToPassengers() {
    for (CPassenger* passenger = this->m_passengers.Head(); passenger; passenger = this->m_passengers.Next(passenger)) {
        CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(*passenger->m_ownerGuid, TYPE_UNIT, __FILE__, __LINE__));

        if (unit && unit->State().m_vehiclePassenger && unit->State().m_vehiclePassenger->OverridesModelAnimation()) {
            unit->State().m_vehiclePassenger->StartMirroringVehicleAnims();
        }
    }
}

int32_t CVehicle_C::PlayBoneAnim(uint32_t boneId, uint32_t animId) {
    CM2Model* model = this->m_unit->GetObjectModel();

    if (!model || animId > (ANIM_COUNT - 1)) {
        return 0;
    }

    uint32_t slot = boneId >= NUM_KEY_BONES ? KEY_BONE_ROOT : boneId;
    this->m_unit->SetKeyBoneSequence(model, slot == KEY_BONE_ROOT ? M2_KEY_BONE_NONE : slot, animId, M2_RANDOM_VARIATION, 0, 1.0f, 1, 1, 0);
    this->SetBoneAnimBit(slot);
    this->m_flags |= CVehicle_C::FLAGS::BONE_ANIMS_PLAYING;
    return 1;
}

BOOL CVehicle_C::CanPlayBoneAnim(uint32_t animId) const {
    if (!this->m_unit->GetObjectModel()) {
        return 0;
    }

    return animId <= (ANIM_COUNT - 1);
}

void CVehicle_C::HandleBoneAnimGrabEvent(uint32_t boneId, uint32_t eventId) {
    if (boneId >= NUM_KEY_BONES) {
        boneId = KEY_BONE_ROOT;
    }

    for (uint32_t i = 0; i < MAX_BONE_ANIM_LISTENERS; i++) {
        BoneAnimListener& listener = this->m_boneAnimListeners[i];

        if (!listener.m_guid || listener.m_boneId != boneId) {
            continue;
        }

        CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(listener.m_guid, TYPE_UNIT, __FILE__, __LINE__));

        if (unit && unit->State().m_vehiclePassenger && unit->State().m_vehiclePassenger->IsWaitingForVehicleTransitionAnimGrabEvent(eventId)) {
            unit->State().m_vehiclePassenger->StopWaitingForVehicleTransitionAnim();
            listener.m_guid = WOWGUID();
        }
    }
}

void CVehicle_C::HandleBoneAnimThrowEvent(uint32_t boneId, uint32_t eventId) {
    if (boneId >= NUM_KEY_BONES) {
        boneId = KEY_BONE_ROOT;
    }

    for (uint32_t i = 0; i < MAX_BONE_ANIM_LISTENERS; i++) {
        BoneAnimListener& listener = this->m_boneAnimListeners[i];

        if (!listener.m_guid || listener.m_boneId != boneId) {
            continue;
        }

        CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(listener.m_guid, TYPE_UNIT, __FILE__, __LINE__));

        if (unit && unit->State().m_vehiclePassenger && unit->State().m_vehiclePassenger->IsWaitingForVehicleTransitionAnimThrowEvent(eventId)) {
            unit->State().m_vehiclePassenger->StopWaitingForVehicleTransitionAnim();
            listener.m_guid = WOWGUID();
        }
    }
}

void CVehicle_C::EnterWorld() {
    CGUnit_C::UpdateVehicleUISliders(nullptr, nullptr);
    CGUnit_C* player = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (player && player->State().m_vehicle && player->State().m_vehicle->m_vehicleRec) {
        player->SignalPlayerGainsVehicleDataEvent();
    }
}

void CVehicle_C::PlayBoneAnimOrFallback(CM2Model* model, uint32_t boneId) {
    uint32_t bone = boneId == KEY_BONE_ROOT ? M2_KEY_BONE_NONE : boneId;

    if (!this->m_unit->UnsetKeyBoneSequence(model, bone, TRUE, TRUE, FALSE)) {
        this->BoneAnimEndHandler(model, bone, INVALID_ANIMATION, 1, 0);
        this->m_unit->UpdateBaseAnimation(ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
    }
}

void CVehicle_C::RemoveBoneAnimListener(uint32_t boneId, WOWGUID guid) {
    CM2Model* model = this->m_unit->GetObjectModel();

    if (!model) {
        return;
    }

    if (boneId >= NUM_KEY_BONES) {
        boneId = KEY_BONE_ROOT;
    }

    this->UninstallBoneAnimListener(guid);
    uint32_t i;

    for (i = 0; i < MAX_BONE_ANIM_LISTENERS; i++) {
        if (this->m_boneAnimListeners[i].m_guid && this->m_boneAnimListeners[i].m_boneId == boneId) {
            break;
        }
    }

    if (i != MAX_BONE_ANIM_LISTENERS || !this->TestBoneAnimBit(boneId)) {
        return;
    }

    if (boneId == KEY_BONE_ROOT) {
        boneId = M2_KEY_BONE_NONE;
    }

    if (!this->m_unit->UnsetKeyBoneSequence(model, boneId, TRUE, TRUE, FALSE)) {
        this->BoneAnimEndHandler(model, boneId, INVALID_ANIMATION, 1, 0);
        this->m_unit->UpdateBaseAnimation(ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
    }
}

void CVehicle_C::BoneAnimEndHandler(CM2Model* model, uint32_t boneId, uint32_t sequenceId, int32_t interrupted, uint32_t time) {
    if (interrupted && s_inBoneAnimEnd) {
        return;
    }

    if (boneId >= NUM_KEY_BONES) {
        boneId = KEY_BONE_ROOT;
    }

    TSGrowableArray<CVehiclePassenger_C*> passengers;
    BOOL handled = 0;

    for (int32_t i = 0; i < MAX_BONE_ANIM_LISTENERS; i++) {
        BoneAnimListener& listener = this->m_boneAnimListeners[i];

        if (!listener.m_guid || listener.m_boneId != boneId) {
            continue;
        }

        CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(listener.m_guid, TYPE_UNIT, __FILE__, __LINE__));
        BOOL keepListening = 0;

        if (unit && listener.m_callback && (listener.m_callback(unit, keepListening, passengers), keepListening)) {
            handled = 1;
        } else {
            listener.m_guid = WOWGUID{ 0 };
        }
    }

    if (interrupted || !handled) {
        this->ClearBoneAnimBit(boneId);
    }

    if (boneId == this->m_forceFacingBone) {
        this->m_forceFacingGuid = WOWGUID{ 0 };
        this->m_forceFacingBone = M2_KEY_BONE_NONE;
    }

    if (!interrupted) {
        if (handled) {
            s_inBoneAnimEnd = 1;
            this->m_unit->SetKeyBoneSequence(model, boneId == KEY_BONE_ROOT ? M2_KEY_BONE_NONE : boneId, sequenceId, M2_RANDOM_VARIATION, time, 1.0f, 1, 1, 0);
            s_inBoneAnimEnd = 0;
        } else if (boneId == KEY_BONE_ROOT) {
            this->m_unit->UpdateBaseAnimation(ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
        } else {
            this->PlayBoneAnimOrFallback(model, boneId);
        }
    }

    for (uint32_t i = 0; i < passengers.Count(); i++) {
        passengers[i]->StopWaitingForVehicleTransitionAnim();
    }
}

void CVehicle_C::RemoveAllPassengersLocally() {
    CGCamera* camera = CGWorldFrame::GetActiveCamera();
    uint32_t time = FrameTime::s_curTimeMs;
    CPassenger* passenger = this->m_passengers.Head();

    while (passenger) {
        CPassenger* next = this->m_passengers.Next(passenger);

        if (camera->m_targetGUID == *passenger->m_ownerGuid) {
            camera->MakeRelativeTo(WOWGUID{ 0 });
        }

        CGUnit_C* unit = static_cast<CGUnit_C*>(ClntObjMgrObjectPtr(*passenger->m_ownerGuid, TYPE_UNIT, __FILE__, __LINE__));
        CMovement_C* movement = static_cast<CMovement_C*>(passenger);

        if (unit->m_obj->m_guid == CGUnit_C::s_activeMover) {
            movement->OnFallLocal(time);
        } else {
            movement->TryStartFallingLocal();
        }

        unit->State().m_clientFlags |= UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_ALLOW_VEHICLE_TRANSITION;
        movement->ForceSetTransport(WOWGUID{ 0 }, 0xFF, 1);
        unit->State().m_clientFlags &= ~UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_ALLOW_VEHICLE_TRANSITION;
        passenger = next;
    }
}
