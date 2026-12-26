#include "game/entities/players/PlayerCombatLog.h"
#include <cstdint>
#include "engine/base/CDataStore.h"
#include "engine/console/IConsole.h"
#include "engine/storm/storm.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/SpellRec.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitCombatLog_C.h"
#include "game/entities/units/UnitFight.h"
#include "game/entities/units/UnitNames.h"
#include "game/network/Types.h"
#include "game/ui/framework/GameUI.h"

int32_t Packet_SMSG_SPELLINSTAKILLLOG(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    WOWGUID casterGuid;
    WOWGUID targetGuid;
    msg->Get(casterGuid.m_guid);
    msg->Get(targetGuid.m_guid);
    uint32_t spellId = 0;
    msg->Get(spellId);
    UnitCombatLogInstakill(casterGuid, targetGuid, spellId);
    return 1;
}

int32_t Packet_SMSG_SPELLORDAMAGE_IMMUNE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint64_t value = 0;
    msg->Get(value);
    WOWGUID casterGuid = WOWGUID{ value };
    value = 0;
    msg->Get(value);
    WOWGUID targetGuid = WOWGUID{ value };
    uint32_t spellId = 0;
    msg->Get(spellId);
    uint8_t debug = 0;
    msg->Get(debug);
    bool isDebug = debug != 0;
    UnitCombatLogSpellMissed(casterGuid, targetGuid, spellId, MISS_REASON::MISS_IMMUNE, !isDebug, isDebug, 0);
    return 1;
}

int32_t Packet_SMSG_SPELLLOGMISS(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    return CombatLog::HandleSpellLogMiss(msg, 0);
}

int32_t Packet_SMSG_SPELLLOGEXECUTE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    return CombatLog::HandleSpellLogExecute(msg, 0);
}

int32_t Packet_SMSG_SPELLDAMAGESHIELD(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint64_t value = 0;
    msg->Get(value);
    WOWGUID victimGuid = WOWGUID{ value };
    value = 0;
    msg->Get(value);
    WOWGUID casterGuid = WOWGUID{ value };
    uint32_t spellId = 0;
    msg->Get(spellId);
    uint32_t damage = 0;
    msg->Get(damage);
    uint32_t overkill = 0;
    msg->Get(overkill);
    uint32_t schoolMask = 0;
    msg->Get(schoolMask);
    UnitCombatLogDamageShield(victimGuid, casterGuid, spellId, damage, overkill, schoolMask);
    Unit caster = Unit::Find(casterGuid);

    if (caster) {
        Units::AddWorldDamageText(caster, victimGuid, damage, nullptr, false, false, true);
    }

    CGGameUI::ShowCombatFeedback(casterGuid, damage, schoolMask, 0);
    return 1;
}

int32_t Packet_SMSG_SPELLNONMELEEDAMAGELOG(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    return CombatLog::HandleSpellNonMeleeDamageLog(msg, 0);
}

int32_t Packet_SMSG_SPELLHEALLOG(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    return CombatLog::HandleSpellHealLog(msg, 0);
}

int32_t Packet_SMSG_SPELLENERGIZELOG(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    return CombatLog::HandleSpellLogEnergizeLog(msg, 0);
}

static const int32_t NUM_DAMAGE_CALC_LABELS = 41;

struct DamageCalcLabel {
    int32_t m_id;
    int32_t m_unknown04;
    int32_t m_unknown08;
    const char* m_name;
};

static const DamageCalcLabel s_damageCalcLabels[NUM_DAMAGE_CALC_LABELS] = { { 0, 0, 0, "Base" }, { 1, 1, 3, "DPS Scaler" }, { 2, 1, 2, "Chain Reduction" }, { 3, 0, 2, "Combo Point Damage" }, { 4, 0, 3, "School Damage Done" }, { 5, 0, 3, "Creature Damage Done" }, { 6, 0, 3, "Creature Weapon Damage Done" }, { 7, 0, 2, "Weapon Effect" }, { 8, 1, 2, "Weapon Effect" }, { 9, 0, 3, "Spell Modifier" }, { 10, 1, 3, "Spell Modifier" }, { 11, 1, 3, "Offhand Penalty" }, { 12, 0, 3, "Attack Power Damage" }, { 13, 1, 3, "Creature Multiplier" }, { 14, 1, 3, "School Damage Done" }, { 15, 1, 3, "Weapon Multiplier" }, { 16, 1, 3, "School Damage Taken" }, { 17, 1, 3, "Source Damage Taken" }, { 18, 1, 3, "School Damage Taken" }, { 19, 1, 3, "Source Damage Taken" }, { 20, 1, 3, "Crit Damage Multiplier" }, { 21, 0, 4, "Crit Damage" }, { 22, 1, 2, "Resistance Coefficient" }, { 23, 1, 2, "Bonus Coefficient" }, { 24, 2, 3, "Critical Chance" }, { 25, 2, 3, "Critical Roll" }, { 26, 2, 3, "Seed For Rounding" }, { 27, 0, 4, "Fraction Adjust" }, { 28, 1, 3, "Resilience Modifier" }, { 29, 1, 3, "Armor Factor" }, { 30, 0, 4, "Armor Reduction" }, { 31, 0, 2, "Shield Block" }, { 32, 1, 2, "Melee Crit/Glance/Crush" }, { 33, 1, 3, "Pet Happiness Mult" }, { 34, 1, 3, "Creature Damage Done" }, { 35, 0, 2, "Number of Targets for Area Damage Cap" }, { 36, 0, 2, "Number of Targets" }, { 37, 1, 2, "Crowd Damage" }, { 38, 1, 3, "Mechanic Modifier" }, { 39, 0, 3, "Bonus From Attack Power Coefficient" }, { 40, 1, 3, "Aura State Modifier" } };

int32_t Packet_SMSG_DAMAGE_CALC_LOG(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    WOWGUID attacker;
    WOWGUID target;
    uint32_t sourceType;
    uint32_t spellId;
    int32_t count;
    msg->Get(attacker.m_guid);
    msg->Get(target.m_guid);
    msg->Get(sourceType);
    msg->Get(spellId);
    msg->Get(reinterpret_cast<uint32_t&>(count));
    if (count > 0) {
        count = static_cast<int32_t>(msg->clampCount(static_cast<uint32_t>(count), 1));
    }
    Unit attackerUnit = Unit::Find(attacker);
    Unit targetUnit = Unit::Find(target);
    SpellRec spell;
    const char* spellName;

    if (spellId && g_spellDB.GetRecord(spellId, &spell)) {
        spellName = spell.m_name_lang;
    } else {
        spellName = "None";
    }

    const char* targetName = targetUnit ? Units::GetUnitName(targetUnit, nullptr, 1) : "Unknown Unit";
    const char* attackerName = attackerUnit ? Units::GetUnitName(attackerUnit, nullptr, 1) : "Non-unit";
    ConsolePrintf("DMG: '%s' attacks '%s' sourceType=%d, spell='%s'", attackerName, targetName, sourceType, spellName);

    for (int32_t i = 0; i < count; i++) {
        char label[30];
        int32_t index;
        float oldValue;
        float newValue;
        msg->GetString(label, sizeof(label));
        msg->Get(reinterpret_cast<uint32_t&>(index));
        msg->Get(oldValue);
        msg->Get(newValue);

        if (!SStrCmpI(label, "val", STORM_MAX_STR)) {
            ConsolePrintf("DMG: NOT VALIDATED: Old=%f, New=%f", oldValue, newValue);
        } else if (index >= 0 && index < NUM_DAMAGE_CALC_LABELS) {
            ConsolePrintf("DMG: (%s) '%s'=%8.2f, total=%f", label, s_damageCalcLabels[index].m_name, oldValue, newValue);
        } else {
            ConsolePrintf("DMG: (%s) '%d'=%8.2f, total=%f", label, index, oldValue, newValue);
        }
    }

    ConsolePrintf("DMG: ==============================================");
    return 1;
}

int32_t Packet_SMSG_COMBAT_LOG_MULTIPLE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    int32_t count;
    msg->Get(reinterpret_cast<uint32_t&>(count));
    uint32_t baseTime = 0;
    msg->Get(baseTime);

    for (int32_t i = 0; i < count && !msg->failed(); i++) {
        uint32_t entryTime = 0;
        msg->Get(entryTime);
        int32_t timeOffset = baseTime - entryTime;
        uint32_t type;
        msg->Get(type);

        switch (type) {
            case SMSG_SPELL_MISS_LOG:
                CombatLog::HandleSpellLogMiss(msg, timeOffset);
                break;
            case SMSG_SPELL_BREAK_LOG:
            case SMSG_SPELL_DISPELL_LOG:
            case SMSG_SPELL_STEAL_LOG:
                CombatLog::HandleSpellRemoveLog(static_cast<NETMESSAGE>(type), msg, timeOffset);
                break;
            case SMSG_SPELL_HEAL_LOG:
                CombatLog::HandleSpellHealLog(msg, timeOffset);
                break;
            case SMSG_SPELL_ENERGIZE_LOG:
                CombatLog::HandleSpellLogEnergizeLog(msg, timeOffset);
                break;
            case SMSG_SPELL_EXECUTE_LOG:
                CombatLog::HandleSpellLogExecute(msg, timeOffset);
                break;
            case SMSG_SPELL_PERIODIC_AURA_LOG:
                CombatLog::HandlePeriodicAuraLog(msg, timeOffset);
                break;
            case SMSG_SPELL_NON_MELEE_DAMAGE_LOG:
                CombatLog::HandleSpellNonMeleeDamageLog(msg, timeOffset);
                break;
        }
    }

    return 1;
}
