#pragma once

#include <cstdint>
#include "engine/storm/stpl.h"
#include "game/entities/objects/Object_C.h"

class CEffect;
class CMissile;

struct DelayedSpellVisualKit {
    enum ACTIVATION_TYPE : int32_t {
        WAIT_FOR_BEAM = 0,
        SCHEDULED = 1,
    };

    enum TIMING : int32_t {
        BEAM_WAIT_TIMEOUT_MS = 10000,
    };

    enum DELAY_FLAGS : uint32_t {
        HAS_POSITION = 0x1,
        PLAY_ANIM = 0x2,
        HARMFUL = 0x4,
        IN_USE = 0x8,
        PLAY_ANIM_OR_HARMFUL = 0x6,
    };

    int32_t m_spellId;
    int32_t m_kitId;
    SPELL_VISUAL_KIT_TYPE m_kitType;
    C3Vector m_position;
    WOWGUID m_targetGuid;
    int32_t m_lightningAttachment;
    uint32_t m_flags;
    ACTIVATION_TYPE m_activationType;
    int32_t m_activationTime; // Scheduled playback time or beam-wait expiry.
};

/**
 * The effects and the missiles a unit holds, and the spell visuals it plays later. A unit has no such box while it
 * holds none of them. An effect and a missile know the address of the head of their list, here: the box stays where it
 * is while one list has something, and it goes only between two functions of the unit, never from inside an effect.
 */
struct UnitEffects {
    CEffect* m_fishingLineEffect = nullptr;
    CEffect* m_auraEffects = nullptr;
    CMissile* unk_0988 = nullptr;
    CEffect* m_procEffects = nullptr;
    CMissile* m_missileList = nullptr;     // those it has still to fire, the next one first
    CMissile* m_pendingMissiles = nullptr; // those stuck in it, the first to go first
    CEffect* m_mountTransitionEffect = nullptr;
    TSGrowableArray<DelayedSpellVisualKit> m_delayedSpellVisualKits;

    bool HoldsNone() const {
        return !this->m_fishingLineEffect && !this->m_auraEffects && !this->unk_0988 && !this->m_procEffects && !this->m_missileList && !this->m_pendingMissiles && !this->m_mountTransitionEffect
            && !this->m_delayedSpellVisualKits.m_count;
    }
};
