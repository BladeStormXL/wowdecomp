#pragma once

#include <cstdint>
#include "game/sound/SoundInterface2.h"

/**
 * The sounds a unit holds a handle on: its voice when spoken to, its voice as a creature that reacts, the voice of its
 * emotes and the sound its kind makes in a loop. A unit has no such box while it holds no sound. A handle is known by
 * its address to the sound it plays, so the box stays where it is while one of its handles is busy.
 */
struct UnitSound {
    SI2SoundHandle m_npcInteract; // greeting, farewell and the answer to repeated clicks
    SI2SoundHandle m_npc;         // the reaction of a creature: aggro, orders to a pet, death
    SI2SoundHandle m_ai;
    SI2SoundHandle m_reaction;    // the voice of an emote
    SI2SoundHandle m_loop;        // the loop of its kind of creature
    uint32_t m_reactionPriority = 0; // the reaction m_npc plays: only a higher one replaces it while it plays

    static bool IsFree(const SI2SoundHandle& handle) {
        return !handle.m_sound.HasSound() && !handle.m_advancedId;
    }

    /** No handle holds a sound, at play or loading, nor an advanced sound that would play through it again. */
    bool IsSilent() const {
        return IsFree(this->m_npcInteract) && IsFree(this->m_npc) && IsFree(this->m_ai) && IsFree(this->m_reaction) && IsFree(this->m_loop);
    }
};
