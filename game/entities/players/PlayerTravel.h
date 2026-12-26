#pragma once

#include <cstdint>
#include <windows.h>
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/units/Unit.h"

class CDataStore;

void AreaTriggersInitialize(uint32_t mapId);
int32_t AreaTriggerCheck(const void* data, void* param);
int32_t Player_C_ZoneUpdateHandler(const void* data, void* param);

/** Where the own character goes: areas that do something, the inn it calls home, the flights of the flight masters. */
namespace Players {
    int32_t GetNewContinentID();
    void EnableTaxiNode(const WOWGUID& guid);
    uint32_t GetBindAreaID();
    void OnTaxiNodeStatus(CDataStore* msg);
    void QueryTaxiNodes(const WOWGUID& guid);
    void SaveBindPoint(CDataStore* msg);
    void ShowTaxiNodes(CDataStore* msg);
    void HandleActivateTaxiReply(uint32_t code);
    void StartTaxi(Player player, WOWGUID guid, uint32_t source, uint32_t destination);
    void StartTaxiExpress(Player player, WOWGUID guid, const uint32_t* nodes, int32_t count);
    BOOL HasZoneExplored(Player player, int32_t zone);
    void UpdateTaxiStatus(Player player, Unit unit);
    extern uint32_t s_areaTriggerTimer;
    extern int32_t s_bindPointSet;
}
