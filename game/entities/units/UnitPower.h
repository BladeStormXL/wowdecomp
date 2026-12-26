#pragma once

#include <cstdint>
#include <windows.h>
#include "game/entities/units/Unit.h"
#include "game/network/Types.h"

class CDataStore;

BOOL Packet_SMSG_HEALTH_UPDATE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SMSG_POWER_UPDATE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);

/** The health and the power of a unit, those the client foresees before the server tells them, and what gives them back. */
namespace Units {
    float GetHealthRegenRateFromSpirit(Unit unit);
    float GetManaRegenRateFromSpirit(Unit unit);
    int32_t GetQuestGreenRange(Unit unit);
    float GetPowerRegenBase(POWER_TYPE powerType, uint8_t inCombat);
    void GetResistanceAndBuffs(Unit unit, int32_t school, int32_t* baseValue, int32_t* total, int32_t* effective, int32_t* positive, int32_t* negative);
    uint32_t GetMaxHealth(Unit unit);
    int32_t GetEffectiveStat(Unit unit, int32_t statNumber);
    float GetPowerRegen(Unit unit, POWER_TYPE powerType, bool inCombat);
    double GetHealthModifier(Unit unit);
    double GetPowerModifier(Unit unit);
    int32_t GetPredictedHealth(Unit unit);
    void SetPredictedHealth(Unit unit, int32_t health);
    uint32_t GetBasePowerForType(Unit unit, POWER_TYPE powerType);
    void ModifyPredictedHealth(Unit unit, int32_t delta);
    void InitPredictedPower(Unit unit);
    void SetManaRegenInterrupt(Unit unit);
    int32_t GetPredictedPower(Unit unit, POWER_TYPE powerType);
    void DoPowerRegen(Unit unit, POWER_TYPE powerType, uint32_t elapsed);
    void DoPowerRegen(Unit unit, uint32_t elapsed);
    void SetPredictedPower(Unit unit, POWER_TYPE powerType, int32_t value);
    void ModifyPredictedPower(Unit unit, POWER_TYPE powerType, int32_t delta);
}
