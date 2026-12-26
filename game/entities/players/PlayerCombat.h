#pragma once

#include <cstdint>
#include <windows.h>
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/units/Unit.h"
#include "game/network/Types.h"

class CDataStore;

int32_t Packet_SMSG_CANCEL_COMBAT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
void SetAttackSwingError(int32_t error);
void __stdcall SignalPlayerAttackEvent(int32_t unused1);

/** The own character in a fight: the mode of combat, the weapons drawn, what stops a blow. */
namespace Players {
    int32_t GetCombatModeFlashDuration();
    int32_t AutoCombatModeEventHandler(const void* data, void* param);
    void ReportPVPAFK(WOWGUID guid);
    void ToggleSheathe(Player player);
    const char* GetPVPRankString(Player player, int32_t rank);
    int32_t GetPVPToggleTimer(Player player);
    int32_t GetModDamageDonePos(Player player, int32_t school);
    int32_t GetModDamageDoneNeg(Player player, int32_t school);
    float GetModDamageDonePct(Player player, int32_t school);
    BOOL IsInMelee(Player player);
    void SetPvpCooldownTimestamp(Player player, uint32_t flags);
    void UpdateAttackPosition(Player player, Unit target);
    void SetCombatMode(Player player);
    float CalcRewardHonor(Player player, float honor);
    void CombatModeEnter(Player player, const WOWGUID& target, int32_t queueRanged, BOOL silent);
    void MeleeModeEnter(Player player, const WOWGUID& target);
    void ExitAutoCombatMode(Player player);
    int32_t GetAttackPowerContributionFromStat(Player player, int32_t stat, int32_t value);
    float GetCombatRatingPct(Player player, int32_t rating);
    void MeleeModeLeave(Player player);
    extern uint32_t s_attackSwingErrorTime;
    extern int32_t s_attackSwingError;
}
