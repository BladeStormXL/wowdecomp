#pragma once

#include <cstdint>
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/units/Types.h"
#include "game/network/Types.h"

class CDataStore;
class DanceMovesRec;
class EmotesTextRec;

int32_t Packet_SMSG_EMOTE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);

/** How a player stands, sits and dances, and the emotes it gives. */
namespace Players {
    void DanceMoveAnimComplete(Player player);
    void StopDance(Player player);
    void Dance(Player player);
    void StartDance(Player player, PlayerDance* dance);
    void DanceMoveComplete(Player player);
    void PlayDanceMove(Player player, const DanceMovesRec* move);
    void ChangeStandState(Player player, UNITSTANDSTATE standState);
    void SendTextEmote(Player player, const EmotesTextRec* emote, WOWGUID target);
    void SetClientStandState(Player player, UNITSTANDSTATE standState);
}
