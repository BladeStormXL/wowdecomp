#pragma once

#include <cstdint>
#include "game/entities/units/UnitCombat_C.h"

/**
 * The last round of a unit that attacks: what the server told of its swing, kept until the animation of the attack
 * ends it or another swing comes. A unit has no such box while no round of its own waits, that is while the round
 * names neither an attacker nor a victim.
 */
struct UnitCombatRound {
    ATTACKROUNDINFO m_round;
    uint32_t m_held = 0; // functions that read the round in place right now: the box stays while there is one
};
