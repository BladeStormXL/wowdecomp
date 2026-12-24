#pragma once

#include <cstdint>
#include <cstring>
#include "engine/storm/stpl.h"
#include "game/entities/units/AuraData.h"

/**
 * The aura slots of a unit, numbered as the server numbers them, and what the client works out from them. Each array
 * has one entry for each slot. A unit has no such box until its first slot is made (CGUnit_C::AddAuraSlot); the box
 * then stays to the end of the unit.
 */
struct UnitAuras {
    TSCGrowableArray<AuraData, 16> m_data;
    TSCGrowableArray<SortedAuraInfo, 16> m_sorted[2]; // the slots in the order an interface lists them: all, then the raid ones
    TSCGrowableArray<uint32_t, 16> m_handItemSpellIds; // the spell whose visual effect each slot shows, 0 for none

    // A slot is made with no spell and is not written whole before a message fills it: what it holds meanwhile is zero.
    UnitAuras() {
        memset(this->m_data.m_inline, 0, sizeof(this->m_data.m_inline));
        memset(this->m_sorted[0].m_inline, 0, sizeof(this->m_sorted[0].m_inline));
        memset(this->m_sorted[1].m_inline, 0, sizeof(this->m_sorted[1].m_inline));
        memset(this->m_handItemSpellIds.m_inline, 0, sizeof(this->m_handItemSpellIds.m_inline));
    }
};
