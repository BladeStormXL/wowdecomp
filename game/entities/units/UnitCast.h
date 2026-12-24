#pragma once

#include <cstdint>
#include "game/entities/objects/WGUID.h"

/**
 * The cast and the channel a unit shows: what the cast bars and the script functions read. A unit has no such box while
 * it shows neither. Times are those of the frame clock, in milliseconds.
 */
struct UnitCast {
    uint32_t m_castingSpellId = 0;
    WOWGUID m_castingObject = { 0 }; // the object the cast is aimed at; a game object gives the cast bar the text of its lock
    uint32_t m_castStartTime = 0;
    uint32_t m_castEndTime = 0;
    uint32_t m_channelSpellId = 0;
    uint32_t m_channelStartTime = 0;
    uint32_t m_channelEndTime = 0;
};
