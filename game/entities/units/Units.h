#pragma once

#include <cstdint>
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitBehaviour.h"
#include "game/network/Types.h"

class CDataStore;
class CGPartyPetState;
class CM2Model;
class VehicleRec;
class VehicleSeatRec;
struct CClientObjCreate;
struct PlayerState;

void CreatureQueryCallback(int32_t id, const WOWGUID& guid, void* param, bool success);
BOOL Packet_SMSG_UNKNOWN_1240(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);

/** The life of a unit: birth, what the server gives it first, out of range and back, death. */
namespace Units {
    /** The state of a player is made by who gives birth to it. */
    void Born(CGObject_C* object, const CClientObjCreate& create, PlayerState* player = nullptr);

    /** Before the destructor of the object: what the client keeps of the unit goes. */
    void Dying(Unit unit);
    void Initialize();
    void Shutdown();
    void PostShutdown();
    void RegisterMirrorHandlers();
    void UnregisterMirrorHandlers();
    extern BOOL s_initialized;

    // Why a unit is registered for script events: one bit per unit token family that refers to it
    // Only zero or not is read back.
    enum SCRIPT_REGISTRATION_FLAGS : uint32_t {
        SCRIPT_REGISTRATION_NONE = 0x0,
        SCRIPT_REGISTRATION_PLAYER = 0x1,
        SCRIPT_REGISTRATION_PET = 0x2,
        SCRIPT_REGISTRATION_PARTY = 0x10,
        SCRIPT_REGISTRATION_PARTY_PET = 0x20,
        SCRIPT_REGISTRATION_RAID = 0x100,
        SCRIPT_REGISTRATION_RAID_PET = 0x200,
        SCRIPT_REGISTRATION_TARGET = 0x1000,
        SCRIPT_REGISTRATION_FOCUS = 0x2000,
        SCRIPT_REGISTRATION_ARENA = 0x4000,
    };
    void ClientInitialize();

    inline bool IsDeadOrGhost(Unit unit) {
        return unit.Behaviour().m_isDeadOrGhost(*unit);
    }
    VehicleRec* GetVehicleRec(Unit unit);

    inline bool IsVehicle(Unit unit) {
        return Units::GetVehicleRec(unit) != nullptr;
    }

    inline CM2Model* GetCharacterModel(Unit unit) {
        return unit->m_worldModel;
    }
    bool IsActivePlayer(Unit unit);
    void OnDeath(Unit unit);
    void PostInit(Unit unit, uint32_t time, const CClientObjCreate& create, bool reenable);
    void SetClientInitData(Unit unit, const CClientObjCreate& create, bool activeMover);
    float GetDistanceToPos(Unit unit, const C3Vector& pos);
    VehicleSeatRec* GetVehicleSeatRec(Unit unit, uint8_t seat);
    void FreeComponent(Unit unit);
    const char* GetFrameScriptText(Unit unit, const char* token, int32_t count);
    const char* GetFrameScriptFormat(Unit unit, const char* token, int32_t count);
    void InitializeActivePlayerComponent(Unit unit);
    void RegisterScript(Unit unit, uint32_t flags);
    void UnregisterScript(Unit unit, uint32_t flags);
    bool IsOutdoors(Unit unit);
    void OnLife(Unit unit, bool deadFlagCleared);
    void UpdateScriptRegistration(Unit unit);
    void UpdatePartyMemberPetState(Unit unit);
    void FillPartyMemberPetState(Unit unit, CGPartyPetState* state);
    void RefreshDataPointers(Unit unit);
}
