#pragma once

#include <cstdint>
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "engine/storm/stpl.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitEffects.h"
#include "game/entities/units/UnitState.h"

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

/** What a unit shows of a spell: the bars, the channel, the kits of the visual. */
namespace Units {
    extern const UnitCast s_noCast;
    void SaveChainSpellLocation(Unit unit, const C3Vector* location);
    void SetCastingSpell(Unit unit, uint8_t castCount, int32_t spellId);
    void SetCastingAutoRepeat(Unit unit, bool enable);
    void SetCastingAnim(Unit unit, bool enable);
    void PlayAnimationOfVisual(Unit unit, uint32_t animId, bool keep);
    void ClearPrecastMissileModel(Unit unit, uint8_t castCount);
    void CreateFishingLineEffect(Unit unit);
    void SaveChainSpellTargets(Unit unit, const TSStackArray<WOWGUID>& targets);
    DelayedSpellVisualKit* DelaySpellVisualKit(Unit unit, int32_t spellId, int32_t kitId, SPELL_VISUAL_KIT_TYPE kitType, const C3Vector* position, WOWGUID targetGuid, BOOL playAnim, BOOL harmful, int32_t lightningAttachment, DelayedSpellVisualKit::ACTIVATION_TYPE activationType, int32_t activationTime);
    void OnChannelObjectChanged(Unit unit, WOWGUID oldObject, int32_t oldSpell);
    void OnChannelSpellChanged(Unit unit, int32_t oldSpell);
    void UpdateDelayedSpellVisualKits(Unit unit);
    void UpdateChannelEffects(Unit unit);
    void SetUICastingSpell(Unit unit, int32_t spellId, const WOWGUID& target, int32_t castTime);
    void SetUIChannelSpell(Unit unit, int32_t spellId, int32_t duration);
    void ClearCastingSpell(Unit unit, int32_t spellId, bool clearChannel, bool fullClear);
    void AttachPrecastMissileModel(Unit unit, const SpellVisualRec* visual, uint8_t castCount);
    void SpellInterrupted(Unit unit, uint8_t castCount, int32_t spellId);
    void ResetUICastingSpell(Unit unit);

    /** The cast and the channel the unit shows; all zero while it shows neither. Not to be kept across a call that may end them. */
    inline const UnitCast& Cast(Unit unit) {
        return unit.State().m_cast ? *unit.State().m_cast : s_noCast;
    }
    UnitCast& MakeCast(Unit unit);
    void ReleaseCastIfIdle(Unit unit);
    void HandleSpellEventSound(Unit unit);
    int32_t GetPrecastStartAnim(Unit unit);
    void UpdateSpellCastBars(Unit unit, uint32_t time);
    void OnChannelUpdate(Unit unit, int32_t remaining);
    void ClearUIChannel(Unit unit);
    void RemoveChannelEffects(Unit unit, int32_t spellId);
    void DelayCast(Unit unit, int32_t delay);
    void SetUICastingDirect(Unit unit, int32_t spellId, const WOWGUID& target, uint32_t start, uint32_t end);
    void SetUIChannelDirect(Unit unit, int32_t spellId, uint32_t start, uint32_t end);
    void UpdateChainTargets(Unit unit, const TSStackArray<WOWGUID>& targets, int32_t spellId);
}
