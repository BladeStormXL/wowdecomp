#pragma once

#include <cstdint>
#include <windows.h>
#include "game/entities/units/Unit.h"
#include "game/network/Types.h"

class CDataStore;
class CGPlayer_C;
class GameObject;

// Skinning result kind (SPELL_EFFECT_SKINNING misc value); names follow the UNIT_SKINNABLE_* tooltip tokens.
enum SKINNING_TYPE : uint32_t {
    SKINNING_TYPE_LEATHER = 0,
    SKINNING_TYPE_HERB = 1, // CREATURE_TYPE_FLAG_SKIN_WITH_HERBALISM
    SKINNING_TYPE_ROCK = 2, // CREATURE_TYPE_FLAG_SKIN_WITH_MINING
    SKINNING_TYPE_BOLTS = 3, // CREATURE_TYPE_FLAG_SKIN_WITH_ENGINEERING
    NUM_SKINNING_TYPES = 4,
};

// Added to an NPC's combat reach to get the distance it can be interacted with from
// (ERR_TOO_FAR_TO_INTERACT past it).
constexpr float NPC_INTERACT_DISTANCE = 4.0f;
BOOL Packet_SMSG_LOOT_LIST(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);

/** What the character does with a unit under the cursor: speak, trade, loot, skin, attack. */
namespace Units {
    BOOL UnitCanGossip(Unit unit);
    BOOL MaybeDeferTeleport(const WOWGUID* transport);
    BOOL IsControllable(Unit unit);
    bool IsForceGossip(Unit unit);
    bool CanInteractWhileDead(Unit unit);
    bool IsTracked(Unit unit);
    bool CanInteract(Unit unit, GameObject gameObject);
    uint32_t GetSkinningType(Unit unit);
    void GetCursorFile(Unit unit, int32_t unable, char* buffer, uint32_t size);
    uint64_t GetLooter(Unit unit);
    uint64_t GetMasterLooter(Unit unit);
    bool DoNotLogDeath(Unit unit);
    BOOL CanBeLooted(Unit unit, uint32_t time);
    BOOL IsLooting(Unit unit);
    bool CanAutoInteract(Unit unit);
    BOOL IsLowPrioritySelection(Unit unit, uint32_t time);
    int32_t GetCursorOverride(Unit unit, int32_t unable);
    bool CanAutoUnshift(Unit unit);
    bool CanBeSpellClickedByLocalPlayer(Unit unit, const CGPlayer_C* player);
    bool CanInteractNow(Unit unit, Unit other);
    bool CanAutoStand(Unit unit);
    void CancelOpenStable(Unit unit);
    bool ShouldKneelForLoot(Unit unit);
    void HandleNPCFeedback(Unit unit);
    void ShowLootEffect(Unit unit);
    void ClearLockedTarget(Unit unit);
    uint64_t GetComboPointTarget(Unit unit);
    void ReadLootList(Unit unit, CDataStore* msg);
    void RemoveLootEffect(Unit unit);
    void DropTargetOnDeath(Unit unit);
    int32_t OnAttackIconPressed(Unit unit, WOWGUID target, BOOL useGiven);
    int32_t VerifyAttackIconPressed(Unit unit, WOWGUID* target, BOOL useGiven, int32_t checkRange, bool autoTarget, bool showErrors);
}
