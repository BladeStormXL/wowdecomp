#pragma once

#include <cstdint>
#include <windows.h>
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/units/Unit.h"
#include "game/network/Types.h"

class CDataStore;
class GameObject;
class SpellRec;
struct CClientObjCreate;

int32_t Packet_SMSG_CROSSED_INEBRIATION_THRESHOLD(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_TALENTS_INFO(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Player_C_SetPlayerRenderDisabled(int32_t disabled);
int32_t Player_C_TogglePlayerRender();
void PlayerClientInitialize();
void PlayerClientShutdown();

/** The life of a player: birth, what the own character asks for first, out of range and back, death. */
namespace Players {
    void Born(CGObject_C* object, const CClientObjCreate& create);

    /** Before the destructor of the object: what the client keeps of the player goes, then what it keeps of the unit. */
    void Dying(Player player);
    bool HasPvpMedal(Player player, uint32_t medal);
    bool HasAuraVision(Player player, uint8_t vision);
    float GetDrunknessTurnValue(Player player);
    bool IsDrunk(Player player);
    BOOL IsXRayVisionActive();
    void Initialize();
    void Shutdown();
    extern uint32_t s_displayId;
    void ClearAFK(BOOL force);
    uint32_t GetPendingMovie();
    bool UnitIsTrivial(Unit unit);
    void DestructActivePlayer(Player player);
    bool CanTrackObject(Player player, GameObject object);
    bool CanTrackUnit(Player player, Unit unit);
    uint32_t GetCoinage(Player player);
    uint32_t GetCreatureTracking(Player player);
    uint32_t GetCurrentXP(Player player);
    uint32_t GetNextLevelXP(Player player);
    uint32_t GetDefaultLanguage(Player player);
    int32_t GetCharacterPoints(Player player, int32_t index);
    uint64_t GetFarSightGuid(Player player);
    int32_t GetPlayedTime(Player player);
    int32_t GetPVPFactionIndex(Player player);
    BOOL IsCommentatorUberOrInArena(Player player);
    void SetFarSightFocus(Player player, CGObject_C* object);
    void SetPlayedTime(Player player, int32_t playedTime);
    void SetAFK(Player player, const char* message);
    void UpdateActiveMoverDisplay(Player player, uint32_t time);
    void ClearFarSight(Player player);
    void UpdateXRayVision(const SpellRec* spell);
    int32_t XRayVisionEffectProc(WOWGUID guid, void* param);
    bool ToggleFarSight(Player player, CGObject_C* object);
    Unit GetPossessedUnit(Player player);
    bool VehicleAllowsInteraction(Player player);
    bool CanInteract(Player player, Unit unit);
    void PostInit(Player player, uint32_t time, const CClientObjCreate& create, bool reenable);

    inline uint32_t GetDuelTeam(Player player) {
        return player.PlayerData().playerDuelTeam;
    }

    void TogglePlayerFlag(Player player, uint32_t oldFlags);
    void PostInitActivePlayer(Player player);
    extern uint32_t s_pendingMovie;
}
