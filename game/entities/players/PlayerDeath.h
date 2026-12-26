#pragma once

#include <cstdint>
#include "game/entities/items/Items.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/network/Types.h"

class CDataStore;

int32_t Packet_SMSG_RESURRECT_REQUEST(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
int32_t Packet_SMSG_RESURRECT_FAILED(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);

/** The own character dead: released, a ghost, called back to life. */
namespace Players {
    extern WOWGUID s_resurrectOfferer;
    extern uint32_t s_resurrectOfferSickness;
    extern uint32_t s_resurrectOfferUseTimer;
    void AcceptResurrectRequest(int32_t accept);
    Item GetSoulstone(Player player);
    void UpdateRepopTimer(Player player);
    void ReceiveResurrectRequest(Player player, const char* name);
    void HandleRepopRequest(Player player, bool automatic);
    void OnDeath(Player player);
    void UpdateGhostStatus(Player player);
}
