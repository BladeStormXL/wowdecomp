#pragma once

#include <cstdint>
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "engine/math/CImVector.h"
#include "engine/storm/stpl.h"
#include "game/data/records/SpellVisualKitRec.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/UnitTint.h"

class CEffect;
class CMissile;
class SpellRec;
struct CVar;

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

void WeaponTrailsInitialize();

// Units::CreateRipple trigger. Nonzero values restart the ripple timer; 201 is sent when the
// unit crosses 40% of its collision height in liquid. The meaning of the value itself is unknown.
enum RIPPLE_TRIGGER : uint32_t {
    RIPPLE_TRIGGER_UPDATE = 0,
    RIPPLE_TRIGGER_UNKNOWN_201 = 201,
};

/** The effects a unit carries, and those its moves leave behind: ripples, prints, bubbles. */
namespace Units {
    extern const UnitEffects s_noEffects;
    extern CVar* s_showFootPrintParticles;
    void UnRootEffects(Unit unit);
    void UpdateObjectEffectAnimationStates(Unit unit);
    BOOL HasAttachmentForEffect(Unit unit, uint32_t id, int32_t raw);
    C3Vector GetAttachmentPositionForEffect(Unit unit, uint32_t id, const C3Vector& offset, int32_t raw);
    bool GetFlashColor(Unit unit, uint32_t time, CImVector& color);
    UnitTint& MakeTint(Unit unit);
    void ReleaseTint(Unit unit);
    void ReleaseEffectsBySpell(Unit unit, int32_t spellId);
    void UpdateBreathState(Unit unit, uint32_t time);
    void UpdateModelTint(Unit unit, uint32_t time);
    void CreateRipple(Unit unit, uint32_t trigger);
    void CreateOrDestroyObjectEffectManager(Unit unit);
    void UpdateObjectEffectMovementStates(Unit unit);

    /** The effects and the missiles it holds; a box that holds none when the unit has no box. To read only. */
    inline const UnitEffects& Effects(Unit unit) {
        return unit.State().m_effects ? *unit.State().m_effects : s_noEffects;
    }

    /** The same to write in, made when it is not there: an effect or a missile is about to be linked to it. */
    UnitEffects& MakeEffects(Unit unit);

    /** Frees the box once it holds nothing. Never while a function walks one of its lists. */
    void ReleaseEffectsIfNone(Unit unit);
    void CreateProceduralEffect(Unit unit, const SpellRec* spell, const SpellVisualRec* visual, const SpellVisualKitRec* kit, int32_t expireTime, uint32_t flags, WOWGUID guid);
    void GetFootprintInfo(Unit unit, int32_t* textureId, float* size);
    void FootstepAnimEventHit(Unit unit, const C3Vector* position, int32_t left);
    extern const uint32_t s_effectAttachmentIds[16];
}
