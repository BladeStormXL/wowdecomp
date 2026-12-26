#pragma once

#include <cstdint>
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"

class CDataStore;
class CGPetition;

void GuildCharterTurnInCallback(int32_t id, const WOWGUID& guid, void* param, bool success);
void ArenaCharterTurnInCallback(int32_t id, const WOWGUID& guid, void* param, bool success);

/** The petitions for a guild or a team: bought, signed, handed in. */
namespace Players {
    void BuyPetition(const WOWGUID& vendor, CGPetition* petition);
    extern int32_t s_turnInArenaCharter;
    void TurnInGuildCharter(Player player);
    int32_t TurnInArenaCharter(Player player, int32_t turnIn);
    int32_t OnPetitionShowList(CDataStore* msg);
    int32_t OnPetitionShowSignatures(CDataStore* msg);
    int32_t OnPetitionDecline(CDataStore* msg);
    int32_t OnTurnInPetitionResults(CDataStore* msg);
    int32_t OnPetitionRename(CDataStore* msg);
    void RequestPetitionSignatures(WOWGUID petition);
    int32_t OnSignedResults(Player player, CDataStore* msg);
}
