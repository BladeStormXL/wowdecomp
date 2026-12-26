#pragma once

#include <cstdint>
#include <windows.h>
#include "game/entities/items/Items.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitBehaviour.h"
#include "game/network/Types.h"

class CDataStore;
class SkillLineAbilityRec;
class SpellRec;
struct PendingSpellCast;

BOOL Packet_SMSG_CANCEL_AUTO_REPEAT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);
BOOL Packet_SMSG_PRE_RESURRECT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);

/** Which spells a unit knows, and what stops it from casting one: its form, a silence, what it does already. */
namespace Units {
    bool IsSpellKnown(Unit unit, int32_t spellId);
    bool IsSpellSuperceded(Unit unit, int32_t spellId);
    bool IsSpellAllowedInArena(const SpellRec* spell);
    bool IsAreaInAreaGroup(int32_t areaId, int32_t areaGroupId, int32_t* checked);
    int32_t GetSpellCostModifier(Unit unit, int32_t schoolMask);
    float GetSpellCostMultiplier(Unit unit, int32_t schoolMask);
    BOOL HasAuraState(Unit unit, int32_t state);

    inline int32_t GetSpellRank(Unit unit, const SpellRec* spell) {
        return unit.Behaviour().m_getSpellRank(*unit, spell);
    }

    inline int32_t GetSpellCastingTime(Unit unit, const SpellRec* spell) {
        return unit.Behaviour().m_getSpellCastingTime(*unit, spell);
    }
    void SetCastSchoolImmunities(Unit unit, int32_t immunities);
    void SetCastImmunities(Unit unit, int32_t immunities);
    uint32_t GetShapeshiftForm(Unit unit);
    bool IsShapeShifted(Unit unit);
    void PreemptivelyCancelShapeshift(Unit unit);
    void CancelShapeshift(Unit unit);
    bool IsCancelShapeshiftAtFlightMaster(Unit unit);
    uint8_t GetActivePlayerFieldBytes0(Unit unit);
    bool GetSpellRequiredLevel(Unit unit, int32_t spellId, int32_t* level);
    bool CheckAndReportSpellInhibitFlags(Unit unit, PendingSpellCast* cast, const SpellRec* spell, Item item);
    bool IsCastNotInterruptible(Unit unit);
    bool ProcessCastNotInterruptible(Unit unit, const SpellRec* spell);
    bool IgnoresAuraState(Unit unit, const SpellRec* spell);
    bool CheckStealthRules(Unit unit, const SpellRec* spell, int32_t* reason);
    bool CheckShapeshiftRules(Unit unit, const SpellRec* spell, int32_t* reason);
    SkillLineAbilityRec* LookupAbility(Unit unit, int32_t spellId);
    int32_t GetAbilitySkillLine(Unit unit, int32_t spellId);
    void CheckApplyPeriodicClientTriggers(Unit unit);
    bool CheckSelfResurrect(Unit unit);
    extern uint32_t s_spellInterruptTrackingMask;
    /** Whether one may fly here. A player needs to have learned it where the continent asks for that. */
    bool IsInFlyableZone(Unit unit, int32_t checkContinent);
}
