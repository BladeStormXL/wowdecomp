#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// SpellMissile.dbc flags; separate from CMissile's runtime flags.
// UNKNOWN means the 3.3.5 meaning is unresolved, not that the bit is unused.
// Collision names describe CMissileCollision::ComputeUnitRank:
// attackability is tested against the active mover, not necessarily the caster.
enum SPELL_MISSILE_FLAGS : int32_t {
    SPELL_MISSILE_FLAG_TRAJECTORY = 0x1,
    SPELL_MISSILE_FLAG_UNKNOWN_1 = 0x2,
    SPELL_MISSILE_FLAG_COLLIDE_WITH_ATTACKABLE_PLAYERS = 0x4,
    SPELL_MISSILE_FLAG_COLLIDE_WITH_NON_ATTACKABLE_PLAYERS = 0x8,
    SPELL_MISSILE_FLAG_COLLIDE_WITH_ATTACKABLE_CREATURES = 0x10,
    SPELL_MISSILE_FLAG_COLLIDE_WITH_NON_ATTACKABLE_CREATURES = 0x20,

    SPELL_MISSILE_FLAG_PLAYER_COLLISION_MASK = SPELL_MISSILE_FLAG_COLLIDE_WITH_ATTACKABLE_PLAYERS
        | SPELL_MISSILE_FLAG_COLLIDE_WITH_NON_ATTACKABLE_PLAYERS,
    SPELL_MISSILE_FLAG_CREATURE_COLLISION_MASK = SPELL_MISSILE_FLAG_COLLIDE_WITH_ATTACKABLE_CREATURES
        | SPELL_MISSILE_FLAG_COLLIDE_WITH_NON_ATTACKABLE_CREATURES,
    SPELL_MISSILE_FLAG_UNIT_COLLISION_MASK = SPELL_MISSILE_FLAG_PLAYER_COLLISION_MASK
        | SPELL_MISSILE_FLAG_CREATURE_COLLISION_MASK,
};

class SpellMissileRec {
    public:
    int32_t m_id;
    SPELL_MISSILE_FLAGS m_flags;
    float m_defaultPitchMin;
    float m_defaultPitchMax;
    float m_defaultSpeedMin;
    float m_defaultSpeedMax;
    float m_randomizeFacingMin;
    float m_randomizeFacingMax;
    float m_randomizePitchMin;
    float m_randomizePitchMax;
    float m_randomizeSpeedMin;
    float m_randomizeSpeedMax;
    float m_gravity;
    float m_maxDuration;
    float m_collisionRadius;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SpellMissile.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SpellMissileRec::m_id),
            &SpellMissileRec::m_flags,
            &SpellMissileRec::m_defaultPitchMin,
            &SpellMissileRec::m_defaultPitchMax,
            &SpellMissileRec::m_defaultSpeedMin,
            &SpellMissileRec::m_defaultSpeedMax,
            &SpellMissileRec::m_randomizeFacingMin,
            &SpellMissileRec::m_randomizeFacingMax,
            &SpellMissileRec::m_randomizePitchMin,
            &SpellMissileRec::m_randomizePitchMax,
            &SpellMissileRec::m_randomizeSpeedMin,
            &SpellMissileRec::m_randomizeSpeedMax,
            &SpellMissileRec::m_gravity,
            &SpellMissileRec::m_maxDuration,
            &SpellMissileRec::m_collisionRadius);
    }
};
