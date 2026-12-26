#pragma once

#include <cstdint>
#include <windows.h>
#include "engine/storm/stpl.h"
#include "game/entities/units/AuraData.h"
#include "game/entities/units/Unit.h"
#include "game/network/Types.h"
#include "game/spells/SpellEnums.h"

class CDataStore;
class SpellRec;

/**
 * The aura slots of a unit, numbered as the server numbers them, and what the client works out from them. Each array
 * has one entry for each slot. A unit has no such box until its first slot is made (Units::AddAuraSlot), which
 * clears every slot it makes; the box then stays to the end of the unit.
 */
struct UnitAuras {
    TSCGrowableArray<AuraData, 16> m_data;
    TSCGrowableArray<SortedAuraInfo, 16> m_sorted[2]; // the slots in the order an interface lists them: all, then the raid ones
    TSCGrowableArray<uint32_t, 16> m_handItemSpellIds; // the spell whose visual effect each slot shows, 0 for none
};

BOOL Packet_AuraUpdate(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg);

/** The auras of a unit: the list, the order they are shown in, what they do to its look. */
namespace Units {
    void AuraVisionUpdated(Unit unit, uint8_t vision);
    uint32_t GetAuraCount(Unit unit);
    int32_t GetAuraSpellId(Unit unit, uint32_t index);
    AuraData* GetAura(Unit unit, uint32_t index);
    uint8_t GetAuraFlags(Unit unit, uint32_t index);
    uint8_t GetAuraLevel(Unit unit, uint32_t index);
    uint8_t GetAuraStackCount(Unit unit, uint32_t index);
    uint64_t GetAuraCaster(Unit unit, uint32_t index);
    bool HasAuraBySpellId(Unit unit, int32_t spellId);
    bool HasAuraActive(Unit unit, int32_t spellId);
    int32_t GetAuraIndex(Unit unit, int32_t spellId);
    void UpdateAuraEffectMask(Unit unit);
    bool HasAuraEffect(Unit unit, SPELL_AURA auraType);
    bool HasDispellableAura(Unit unit, int32_t dispelType, int32_t harmful, bool mechanic, bool steal);
    bool AffectedByAura(Unit unit, int32_t auraType, const SpellRec* spell);
    void ScanAuraSpellsOnDisplayUpdate(Unit unit);
    void MakeAuras(Unit unit);
    const AuraData& AuraAt(Unit unit, uint32_t index);
    void AddAuraSlot(Unit unit, uint8_t slot);
    void SortAuras(Unit unit);
    void ReleaseAurasBySpell(Unit unit, int32_t spellId);
    void InsertSortedAura(Unit unit, uint32_t list, uint32_t auraIndex, int32_t position);
    uint32_t GetSortedAuraSlot(Unit unit, int32_t index, const char* name, const char* rank, uint32_t filter);
    void OnAuraAdded(Unit unit, uint32_t index, uint8_t harmful, AuraData* aura, int32_t spellId);
    void OnAuraRemoved(Unit unit, uint32_t index, uint8_t harmful, AuraData* aura, int32_t spellId);
    void OnAuraUpdate(Unit unit, CDataStore* msg, bool updateAll);
    void AddAuraEffect(Unit unit, uint32_t index, const SpellRec* spell);
    void RemoveAuraEffect(Unit unit, uint32_t index, const SpellRec* spell);
}
