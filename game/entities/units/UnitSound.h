#pragma once

#include <cstdint>
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitBehaviour.h"
#include "game/sound/SoundInterface2.h"

class CreatureSoundDataRec;
struct ATTACKROUNDINFO;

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

int32_t CreatureSoundDataGetFidgetSound(const CreatureSoundDataRec* rec, uint32_t index);
float CreatureSoundDataGetFidgetDelayMin(const CreatureSoundDataRec* rec);
float CreatureSoundDataGetFidgetDelayMax(const CreatureSoundDataRec* rec);

namespace Units {
    extern WOWGUID s_lastNPCSoundGUID;

    inline void PlayUnitSound(Unit unit, UNITSOUNDTYPE soundType, BOOL force) {
        unit.Behaviour().m_playUnitSound(*unit, soundType, force);
    }

    inline void PlayFoleySound(Unit unit) {
        unit.Behaviour().m_playFoleySound(*unit);
    }
    void KillCreatureLoopSound(Unit unit);
    bool GetWeaponSwingType(Unit unit, bool offhand, WEAPONSWING_SOUNDTYPES* swingType);
    void PlayStandSound(Unit unit);
    int32_t GetNewNPCSoundCount(Unit unit, int32_t count, int32_t* soundKitId, int32_t* soundIndex);
    void PlayEmoteStateSound(Unit unit, const C3Vector* position);
    SI2_SOUND_GROUP GetUnitSoundKitIndex(Unit unit, UNITSOUNDTYPE soundType);
    void PlaySplashSound(Unit unit, const C3Vector* position);
    void PlayAISound(Unit unit, int32_t soundKitId);
    void PlayDismountSound(Unit unit);
    void SetImpactKitEffect(Unit unit, bool offhand, const ATTACKROUNDINFO* info, const C3Vector* position);
    void PlayNPCSound(Unit unit, bool greeting);
    void PlayDeathThud(Unit unit);
    void CheckLoopSound(Unit unit);
    C3Vector GetAttachmentPosition(Unit unit, uint32_t attachId, const C3Vector* offset);
    void OnAiReaction(Unit unit, int32_t reaction);
    void PlayTextEmoteSound(Unit unit, uint32_t emote, uint32_t emoteNum);

    /** The sounds it holds, made when it is about to play one through a handle. */
    UnitSound& MakeSound(Unit unit);

    /** Frees the box of its sounds once no handle holds one. Called after each use and once a frame it is drawn. */
    void ReleaseSoundIfSilent(Unit unit);
    void PlayEmoteSound(Unit unit, int32_t soundKitId, bool checkCVars, int32_t fileIndex);
    void PlayFidgetSound(Unit unit, uint32_t fidgetNumber);
    void HandlePlayStandSound(Unit unit, uint32_t eventId, int32_t unused3);
    void HandleFootfallAnimEvent(Unit unit, const C3Vector& position);
    extern int32_t s_lastNPCSoundCount;
}
