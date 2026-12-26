#pragma once

#include <cstdint>
#include <windows.h>
#include "game/entities/units/UnitBehaviour.h"

/** What a player does otherwise than the other units. */
namespace PlayerBase {
    void PreAnimate(CGObject_C& object, CGWorldFrame* worldFrame);
    void ShouldRender(CGObject_C& object, uint32_t flags, int32_t& culled, int32_t& hidden);
    const CGUnitVirtualItem* GetDefendingItem(const CGObject_C& object);
    UNITSTANDSTATE GetClientStandState(const CGObject_C& object);
    bool IsDeadOrGhost(const CGObject_C& object);
    void GetAFKText(const CGObject_C& object, char* buffer, uint32_t size);
    void GetDNDText(const CGObject_C& object, char* buffer, uint32_t size);
    void GetGMText(const CGObject_C& object, char* buffer, uint32_t size);
    void GetDevText(const CGObject_C& object, char* buffer, uint32_t size);
    void Reenable(CGObject_C& object);
    void PostReenable(CGObject_C& object);
    CGBag_C* GetBag(const CGObject_C& object);
    void Disable(CGObject_C& object);
    int32_t GetSpellCastingTime(const CGObject_C& object, const SpellRec* spell);
    int32_t GetSpellRank(const CGObject_C& object, const SpellRec* spell);
    void GetDefenseSkillRank(const CGObject_C& object, int32_t& rank, int32_t& bonus);
    void GetAttackSkillRank(const CGObject_C& object, int32_t hand, int32_t& rank, int32_t& bonus);
    const CGUnitVirtualItem* GetVirtualItem(const CGObject_C& object, VIRTUAL_MONSTER_SLOT slot, bool ignoreDisarm);
    uint32_t GetVirtualItemDisplayID(const CGObject_C& object, VIRTUAL_MONSTER_SLOT slot);
    void OnSpellEffectClear(CGObject_C& object, CEffect* effect);
    int32_t GetVirtualItemDisplayRec(const CGObject_C& object, VIRTUAL_MONSTER_SLOT slot, ItemDisplayInfoRec& rec);
    uint32_t GetImpactType(const CGObject_C& object);
    void PlayUnitSound(CGObject_C& object, UNITSOUNDTYPE soundType, BOOL force);
    void PlayFoleySound(CGObject_C& object);
}

/** The table of a player: that of every unit, then what a player does otherwise. */
extern const UnitBehaviour g_playerBehaviour;
