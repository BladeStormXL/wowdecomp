#pragma once

#include <cstdint>
#include <windows.h>
#include "game/data/cache/CreatureStats.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"

class Corpse;
class FactionTemplateRec;
class PetPersonalityRec;
class SummonPropertiesRec;

UNIT_REACTION FactionTemplateReaction(const FactionTemplateRec* faction, const FactionTemplateRec* other);

/** How two units stand to each other: friend or foe, who may attack, help or speak to whom, who plays with whom. */
namespace Units {
    bool FactionHasReputation(int32_t factionId);
    const WOWGUID* GetOwnerGUID(Unit unit);
    bool HasCreator(Unit unit);
    bool HasSummoner(Unit unit);
    bool IsPossessedBy(Unit unit, const WOWGUID& guid);
    bool IsCharmed(Unit unit);
    bool IsGuildMaster(Unit unit);
    uint32_t GetCreatureFamily(Unit unit);
    bool IsBossMob(Unit unit);
    bool IsLinkAll(Unit unit);
    bool IsTreatAsRaidUnit(Unit unit);
    bool CanAidPlayers(Unit unit);
    CREATURE_CLASSIFICATION GetCreatureClassification(Unit unit);
    Unit GetControllingPlayer(Unit unit);
    uint64_t GetCreatorGuid(Unit unit);
    bool CanGainXP(Unit unit);
    BOOL IsPVPLeader(Unit unit);
    int32_t GetCreatureType(Unit unit);
    PetPersonalityRec* GetPetPersonality(Unit unit);
    BOOL IsControlledByViewer(Unit unit);
    bool CanAttack(Unit unit, Unit other);
    uint32_t GetHappinessIndex(Unit unit);
    bool IsPetBarUsed(Unit unit);
    UNIT_REACTION UnitReaction(Unit unit, Corpse corpse);
    SummonPropertiesRec* GetSummonProperties(Unit unit);
    BOOL IsInPartyOrRaid(Unit unit);
    bool CanAssist(Unit unit, Corpse corpse);
    bool IsNotHostileTo(Unit unit, Unit other);
    bool CanAssist(Unit unit, Unit other, bool ignoreFlags);
    bool CanAttackNow(Unit unit, Unit other);
    bool CanCooperate(Unit unit, Unit other);
    bool IsInMyPartyOrRaid(Unit unit, Unit other);
    bool IsInMyParty(Unit unit, Unit other);
    UNIT_REACTION UnitReaction(int32_t factionTemplate, Unit unit);
    bool IsFriendly(Unit unit, Unit other);
    bool IsHatedTowards(Unit unit, Unit other);
    UNIT_REACTION UnitReaction(Unit unit, Unit other);
    float GetPlayerDiscount(Unit unit, Unit other);
    bool IsDuelingWith(Unit unit, Unit other);
    BOOL IsHostileCritter(Unit unit);
    BOOL IsArenaOpponent(const WOWGUID& guid);
}
