#include "game/entities/units/UnitPower.h"
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <windows.h>
#include "engine/base/CDataStore.h"
#include "engine/console/ConsoleVar.h"
#include "engine/math/cmath.h"
#include "engine/storm/storm.h"
#include "game/data/Types.h"
#include "game/data/cache/CreatureStats_C.h"
#include "game/data/cache/DBCacheInstances.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/dbc/tables.h"
#include "game/data/records/SpellRec.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAuras.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/Units.h"
#include "game/network/Types.h"
#include "game/spells/SpellEnums.h"
#include "game/spells/Spell_C.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/unit-frames/RuneInfo.h"
#include "game/world/time/FrameTime.h"

static int32_t s_baseSpiritRegenCap = 50;

void Units::SetPredictedHealth(Unit unit, int32_t health) {
    unit.State().m_power.m_predictedHealth = health;
}

uint32_t Units::GetBasePowerForType(Unit unit, POWER_TYPE powerType) {
    switch (powerType) {
        case POWER_TYPE_HEALTH:
            return unit.Fields().unitFieldBaseHealth;

        case POWER_TYPE_MANA:
            return unit.Fields().unitFieldBaseMana;

        case POWER_TYPE_RAGE:
        case POWER_TYPE_RUNIC_POWER:
            return 1000;

        case POWER_TYPE_FOCUS:
        case POWER_TYPE_ENERGY:
            return 100;

        case POWER_TYPE_RUNES:
            return 1;

        default:
            return 0;
    }
}

void Units::ModifyPredictedHealth(Unit unit, int32_t delta) {
    if (delta < 0 && (unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_DISABLE_PREDICTED_STATS)) {
        return;
    }

    int32_t health = delta + unit.State().m_power.m_predictedHealth;

    if (health < 1) {
        unit.State().m_power.m_predictedHealth = 1;
    } else {
        if (health > static_cast<int32_t>(unit.Fields().unitFieldMaxhealth)) {
            health = unit.Fields().unitFieldMaxhealth;
        }

        unit.State().m_power.m_predictedHealth = health;
    }
}

void Units::InitPredictedPower(Unit unit) {
    for (uint32_t i = 0; i < NUM_POWER_TYPES; i++) {
        unit.State().m_power.m_predictedPower[i] = unit.Fields().unitFieldPower[i];
    }
}

void Units::SetManaRegenInterrupt(Unit unit) {
    unit.State().m_power.m_manaRegenInterruptTime = FrameTime::s_curTimeMs + 5000;
}

int32_t Units::GetPredictedHealth(Unit unit) {
    if (g_predictedHealthCVar->m_intValue) {
        return unit.State().m_power.m_predictedHealth;
    }

    return unit.Fields().unitFieldHealth;
}

int32_t Units::GetPredictedPower(Unit unit, POWER_TYPE powerType) {
    if (g_predictedPowerCVar->m_intValue) {
        return unit.State().m_power.m_predictedPower[powerType];
    }

    if (powerType == POWER_TYPE_HEALTH) {
        return unit.Fields().unitFieldHealth;
    }

    return unit.Fields().unitFieldPower[powerType];
}

void Units::ModifyPredictedPower(Unit unit, POWER_TYPE powerType, int32_t delta) {
    if (delta < 0 && (unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_DISABLE_PREDICTED_STATS)) {
        return;
    }

    if (powerType != unit.Fields().displayPower) {
        return;
    }

    int32_t value = delta + unit.State().m_power.m_predictedPower[powerType];

    if (value < 0) {
        Units::SetPredictedPower(unit, powerType, 0);
        return;
    }

    int32_t maximum = powerType == POWER_TYPE_HEALTH ? unit.Fields().unitFieldMaxhealth : unit.Fields().unitFieldMaxpower[powerType];

    if (value > maximum) {
        if (powerType == POWER_TYPE_HEALTH) {
            Units::SetPredictedPower(unit, POWER_TYPE_HEALTH, unit.Fields().unitFieldMaxhealth);
            return;
        }

        value = unit.Fields().unitFieldMaxpower[powerType];
    }

    Units::SetPredictedPower(unit, powerType, value);
}

BOOL Packet_SMSG_HEALTH_UPDATE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT(msgId == SMSG_HEALTH_UPDATE);

    SmartGUID guid;
    uint32_t health;
    *msg >> guid;
    msg->Get(health);
    Unit unit = Unit::Find(guid);

    if (unit) {
        unit.State().m_power.m_predictedHealth = health;
    }

    return TRUE;
}

BOOL Packet_SMSG_POWER_UPDATE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT(msgId == SMSG_POWER_UPDATE);

    SmartGUID guid;
    uint8_t powerType;
    uint32_t value;
    *msg >> guid;
    msg->Get(powerType);
    msg->Get(value);
    Unit unit = Unit::Find(guid);

    if (unit && powerType < NUM_POWER_TYPES) {
        Units::SetPredictedPower(unit, static_cast<POWER_TYPE>(powerType), value);
    }

    return TRUE;
}

void Units::DoPowerRegen(Unit unit, POWER_TYPE powerType, uint32_t elapsed) {
    if (Units::IsActivePlayer(unit) && (Player::From(unit).PlayerData().m_powerRegenDisabledMask & (1 << powerType))) {
        return;
    }

    bool interrupted = false;

    if (!powerType) {
        if (unit.State().m_power.m_manaRegenInterruptTime) {
            if (static_cast<int32_t>(FrameTime::s_curTimeMs - unit.State().m_power.m_manaRegenInterruptTime) < 0) {
                interrupted = true;
            } else {
                unit.State().m_power.m_manaRegenInterruptTime = 0;
            }
        }

        int32_t channelSpell = unit.Fields().unitChannelSpell;

        if (channelSpell) {
            SpellRec spell;

            if (g_spellDB.GetRecord(channelSpell, &spell) && !(spell.m_attributesExB & SPELL_ATTR2::SPELL_ATTR2_DONT_BLOCK_MANA_REGEN) && !spell.m_powerType && Spell_C_GetPowerCost(&spell, unit) > 0) {
                interrupted = true;
            }
        }
    } else {
        interrupted = (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_IN_COMBAT) || Units::HasAuraEffect(unit, SPELL_AURA_INTERRUPT_REGEN);
    }

    float regen = Units::GetPowerRegen(unit, powerType, interrupted);

    if (fabs(regen) < 0.00000023841858f) {
        return;
    }

    float delta = regen * static_cast<float>(elapsed) * 0.001f;

    if (delta >= 0.0f) {
        int32_t maxPower = powerType == POWER_TYPE_HEALTH ? unit.Fields().unitFieldMaxhealth : unit.Fields().unitFieldMaxpower[powerType];

        if (Units::GetPredictedPower(unit, powerType) < maxPower) {
            int32_t predicted = Units::GetPredictedPower(unit, powerType);
            unit.State().m_power.m_powerRegenRemainder += static_cast<int32_t>(delta * 1000.0f);
            Units::SetPredictedPower(unit, powerType, predicted + unit.State().m_power.m_powerRegenRemainder / 1000);
            unit.State().m_power.m_powerRegenRemainder %= 1000;
            return;
        }
    }

    if (delta < 0.0f && Units::GetPredictedPower(unit, powerType) > 0 && !(unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_DISABLE_PREDICTED_STATS)) {
        int32_t predicted = Units::GetPredictedPower(unit, powerType);
        float value = delta + (static_cast<float>(unit.State().m_power.m_powerRegenRemainder) * 0.001f + static_cast<float>(predicted));

        if (value < 0.0f) {
            value = 0.0f;
        }

        int32_t power = CMath::ftrunc(value);
        Units::SetPredictedPower(unit, powerType, power);
        float remainder = value * 1000.0f - static_cast<float>(static_cast<uint32_t>(power * 1000));
        unit.State().m_power.m_powerRegenRemainder = CMath::fint_(remainder - 0.5f);
    }
}

void Units::DoPowerRegen(Unit unit, uint32_t elapsed) {
    if (Units::IsDeadOrGhost(unit) || !(unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_REGENERATE_POWER)) {
        return;
    }

    POWER_TYPE powerType = static_cast<POWER_TYPE>(unit.Fields().displayPower);
    Units::DoPowerRegen(unit, powerType, elapsed);

    if (unit.Fields().classId == CLASS_DRUID) {
        if (powerType) {
            Units::DoPowerRegen(unit, POWER_TYPE_MANA, elapsed);
        }

        if (powerType != POWER_TYPE_ENERGY) {
            Units::DoPowerRegen(unit, POWER_TYPE_ENERGY, elapsed);
        }
    }

    if (Units::IsActivePlayer(unit) && powerType == POWER_TYPE_RUNIC_POWER) {
        uint32_t runes = CGRuneInfo::GetPredictedRunes();
        uint32_t previous = CGRuneInfo::GetPredictedRunes();
        uint32_t now = FrameTime::s_curTimeMs;

        for (int32_t i = 0; i < 8; i++) {
            uint32_t bit = 1 << i;

            if (!(bit & CGRuneInfo::GetPredictedRunes()) && static_cast<int32_t>(now - CGRuneInfo::GetRuneRechargeTime(i)) >= 0) {
                runes |= bit;
            }
        }

        if (runes != previous) {
            CGRuneInfo::SetPredictedRunes(previous, runes, nullptr);
        }
    }
}

double Units::GetHealthModifier(Unit unit) {
    if (unit.Fields().unitFieldPetnumber) {
        Unit owner = Unit::From(ClntObjMgrObjectPtr(unit.Fields().unitFieldCreatedby, TYPE_PLAYER, __FILE__, __LINE__));

        if (owner && owner.Fields().classId == CLASS_HUNTER) {
            return 1.0;
        }
    }

    WOWGUID none = WOWGUID();
    CreatureStats_C* stats = g_creatureDBCache.GetRecord(unit->m_obj->m_entryID, none, nullptr, nullptr, false);

    if (stats) {
        return stats->m_hpModifier;
    }

    return 0.0;
}

double Units::GetPowerModifier(Unit unit) {
    if (unit.Fields().unitFieldPetnumber) {
        Unit owner = Unit::From(ClntObjMgrObjectPtr(unit.Fields().unitFieldCreatedby, TYPE_PLAYER, __FILE__, __LINE__));

        if (owner && owner.Fields().classId == CLASS_HUNTER) {
            return 1.0;
        }
    }

    WOWGUID none = WOWGUID();
    CreatureStats_C* stats = g_creatureDBCache.GetRecord(unit->m_obj->m_entryID, none, nullptr, nullptr, false);

    if (stats) {
        return stats->m_mpModifier;
    }

    return 0.0;
}

float Units::GetManaRegenRateFromSpirit(Unit unit) {
    int32_t spirit = Units::GetEffectiveStat(unit, STAT_SPIRIT);
    int32_t intellect = Units::GetEffectiveStat(unit, STAT_INTELLECT);
    return GetGameTableValue(GAME_TABLE_REGEN_MP_PER_SPIRIT, unit.Fields().unitFieldLevel - 1, unit.Fields().classId - 1) * sqrt(static_cast<double>(intellect)) * spirit;
}

float Units::GetHealthRegenRateFromSpirit(Unit unit) {
    int32_t spirit = Units::GetEffectiveStat(unit, STAT_SPIRIT);
    int32_t baseSpirit = spirit <= s_baseSpiritRegenCap ? spirit : s_baseSpiritRegenCap;
    int32_t classIndex = unit.Fields().classId - 1;
    int32_t levelIndex = unit.Fields().unitFieldLevel - 1;
    float baseRatio = GetGameTableValue(GAME_TABLE_OCT_REGEN_HP, levelIndex, classIndex);
    float ratio = GetGameTableValue(GAME_TABLE_REGEN_HP_PER_SPIRIT, levelIndex, classIndex);
    return ratio * (spirit - baseSpirit) + baseSpirit * baseRatio;
}

void Units::GetResistanceAndBuffs(Unit unit, int32_t school, int32_t* baseValue, int32_t* total, int32_t* effective, int32_t* positive, int32_t* negative) {
    int32_t resistance = unit.Fields().unitFieldResistances[school];
    *effective = resistance;
    *total = resistance;
    *positive = unit.Fields().unitFieldResistancebuffmodspositive[school];
    *negative = unit.Fields().unitFieldResistancebuffmodsnegative[school];
    *baseValue = *total - *positive - *negative;

    if (*total < 0) {
        *effective = 0;
        *total = 0;
    }
}

int32_t Units::GetEffectiveStat(Unit unit, int32_t statNumber) {
    STORM_ASSERT(static_cast<uint32_t>(statNumber) < ARRSIZE(unit.Fields().unitFieldStat));
    return unit.Fields().unitFieldStat[statNumber] < 0 ? 0 : unit.Fields().unitFieldStat[statNumber];
}

float Units::GetPowerRegenBase(POWER_TYPE powerType, uint8_t inCombat) {
    static float s_regen[7][2] = {
        { 0.0f, 0.0f },
        { -12.5f, 0.0f },
        { 5.0f, 5.0f },
        { 10.0f, 10.0f },
        { 0.0f, 0.0f },
        { 0.0f, 0.0f },
        { -12.5f, 0.0f }
    };

    return s_regen[powerType][inCombat];
}

float Units::GetPowerRegen(Unit unit, POWER_TYPE powerType, bool inCombat) {
    if (inCombat) {
        return Units::GetPowerRegenBase(powerType, 1) + unit.Fields().unitFieldPowerRegenInterruptedFlatModifier[powerType];
    }

    return Units::GetPowerRegenBase(powerType, 0) + unit.Fields().unitFieldPowerRegenFlatModifier[powerType];
}

int32_t Units::GetQuestGreenRange(Unit unit) {
    static const int32_t s_questGreenRange[20] = { 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8 };
    uint32_t band = static_cast<int32_t>(unit.Fields().unitFieldLevel) / 5;
    return band < 20 ? s_questGreenRange[band] : 8;
}

uint32_t Units::GetMaxHealth(Unit unit) {
    return unit.Fields().unitFieldMaxhealth;
}
