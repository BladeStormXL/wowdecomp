#pragma once

#include <cstdint>
#include "engine/storm/stpl.h"
#include "game/entities/units/AuraData.h"

/**
 * The aura slots of a unit, numbered as the server numbers them, and what the client works out from them. Each array
 * has one entry for each slot. A unit has no such box until its first slot is made (CGUnit_C::AddAuraSlot), which
 * clears every slot it makes; the box then stays to the end of the unit.
 */
struct UnitAuras {
    TSCGrowableArray<AuraData, 16> m_data;
    TSCGrowableArray<SortedAuraInfo, 16> m_sorted[2]; // the slots in the order an interface lists them: all, then the raid ones
    TSCGrowableArray<uint32_t, 16> m_handItemSpellIds; // the spell whose visual effect each slot shows, 0 for none
};
