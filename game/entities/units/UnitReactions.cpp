#include "game/entities/units/UnitReactions.h"
#include <cstdint>
#include <windows.h>
#include "engine/storm/storm.h"
#include "game/data/Types.h"
#include "game/data/cache/CreatureStats.h"
#include "game/data/cache/CreatureStats_C.h"
#include "game/data/db/DBClient.h"
#include "game/data/records/ChrRacesRec.h"
#include "game/data/records/FactionRec.h"
#include "game/data/records/FactionTemplateRec.h"
#include "game/data/records/SpellRec.h"
#include "game/data/records/SpellShapeshiftFormRec.h"
#include "game/data/records/SummonPropertiesRec.h"
#include "game/data/records/VehicleRec.h"
#include "game/data/records/VehicleSeatRec.h"
#include "game/entities/corpses/Corpses.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player_C.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAppearance.h"
#include "game/entities/units/UnitMount.h"
#include "game/entities/units/UnitMoves.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/Units.h"
#include "game/entities/vehicles/UnitVehicles.h"
#include "game/entities/vehicles/Vehicle_C.h"
#include "game/spells/SpellEnums.h"
#include "game/ui/character/ReputationInfo.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/group/PartyFrame.h"
#include "game/ui/group/RaidInfo.h"
#include "game/ui/pvp/BattlefieldInfo.h"
#include "game/ui/pvp/DuelInfo.h"

UNIT_REACTION Units::UnitReaction(int32_t factionTemplate, Unit unit) {
    FactionTemplateRec* faction = g_factionTemplateDB.GetRecord(factionTemplate);
    CGUnitData* data = &unit.Fields();
    FactionTemplateRec* other = g_factionTemplateDB.GetRecord(data->unitFieldFactiontemplate);

    if (!faction || !other) {
        return UNIT_REACTION_NEUTRAL;
    }

    if (data->unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) {
        Unit controller = Units::GetControllingPlayer(unit);

        if (controller && Units::IsActivePlayer(controller)) {
            if ((faction->m_flags & FACTION_TEMPLATE_FLAG_ATTACK_PVP_ACTIVE_PLAYERS) && (static_cast<CGPlayer_C*>(controller.Object())->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_CONTESTED_PVP)) {
                return UNIT_REACTION_HOSTILE;
            }

            UNIT_REACTION forcedReaction;

            if (CGReputationInfo::GetForcedReaction(faction->m_faction, &forcedReaction)) {
                return forcedReaction;
            }

            if (!(unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_IGNORE_REPUTATION)) {
                int32_t factionId = faction->m_faction;

                if (Units::FactionHasReputation(factionId)) {
                    return CGReputationInfo::GetFactionStandingReaction(factionId);
                }
            }
        }
    }

    return FactionTemplateReaction(faction, other);
}

UNIT_REACTION Units::UnitReaction(Unit unit, Unit other) {
    if (other == unit) {
        return UNIT_REACTION_FRIENDLY;
    }

    CGUnitData* data = &unit.Fields();

    if ((data->unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) && (other.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED)) {
        Unit controller = Units::GetControllingPlayer(unit);
        Unit otherController = Units::GetControllingPlayer(other);

        if (controller && otherController) {
            CGPlayerLocalData* player = &static_cast<CGPlayer_C*>(controller.Object())->PlayerData();

            if (player->playerDuelTeam) {
                CGPlayerLocalData* otherPlayer = &static_cast<CGPlayer_C*>(otherController.Object())->PlayerData();

                if (otherPlayer->playerDuelTeam && player->playerDuelArbiter == otherPlayer->playerDuelArbiter) {
                    return player->playerDuelTeam != otherPlayer->playerDuelTeam ? UNIT_REACTION_HOSTILE : UNIT_REACTION_FRIENDLY;
                }
            }

            if (controller == otherController) {
                return UNIT_REACTION_FRIENDLY;
            }

            if (Units::IsActivePlayer(controller)) {
                WOWGUID guid = otherController->m_obj->m_guid;

                if (CGGameUI::IsInParty(guid)) {
                    return Units::UnitReaction(unit.Fields().unitFieldFactiontemplate, other);
                }

                guid = otherController->m_obj->m_guid;

                if (CGGameUI::IsPartyMember(guid)) {
                    return Units::UnitReaction(unit.Fields().unitFieldFactiontemplate, other);
                }
            }

            if (Units::IsActivePlayer(otherController)) {
                WOWGUID guid = controller->m_obj->m_guid;

                if (CGGameUI::IsInParty(guid)) {
                    return Units::UnitReaction(unit.Fields().unitFieldFactiontemplate, other);
                }

                guid = controller->m_obj->m_guid;

                if (CGGameUI::IsPartyMember(guid)) {
                    return Units::UnitReaction(unit.Fields().unitFieldFactiontemplate, other);
                }
            }
        } else if (Units::IsActivePlayer(unit) && !otherController) {
            if (Units::IsDuelingWith(unit, other)) {
                return UNIT_REACTION_HOSTILE;
            }
        } else if (Units::IsActivePlayer(other) && !controller) {
            if (Units::IsDuelingWith(other, unit)) {
                return UNIT_REACTION_HOSTILE;
            }
        }

        data = &unit.Fields();

        if ((data->pvpFlags & UNIT_PVP_FLAG_FFA) && (other.Fields().pvpFlags & UNIT_PVP_FLAG_FFA)) {
            return UNIT_REACTION_HOSTILE;
        }
    }

    if (data->unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) {
        Unit controller = Units::GetControllingPlayer(unit);

        if (controller && Units::IsActivePlayer(controller)) {
            FactionTemplateRec* faction = g_factionTemplateDB.GetRecord(other.Fields().unitFieldFactiontemplate);

            if (faction) {
                UNIT_REACTION reaction;

                if (CGReputationInfo::GetForcedReaction(faction->m_faction, &reaction)) {
                    return reaction;
                }

                if (!(controller.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_IGNORE_REPUTATION) && Units::FactionHasReputation(faction->m_faction)) {
                    if ((faction->m_flags & FACTION_TEMPLATE_FLAG_ATTACK_PVP_ACTIVE_PLAYERS) && (static_cast<CGPlayer_C*>(controller.Object())->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_CONTESTED_PVP)) {
                        return UNIT_REACTION_HOSTILE;
                    }

                    return CGReputationInfo::IsAtWar(faction->m_faction) ? UNIT_REACTION_HOSTILE : UNIT_REACTION_FRIENDLY;
                }
            }
        }
    }

    UNIT_REACTION reaction = Units::UnitReaction(unit.Fields().unitFieldFactiontemplate, other);

    if (reaction >= UNIT_REACTION_EXALTED) {
        return UNIT_REACTION_EXALTED;
    }

    return reaction;
}

float Units::GetPlayerDiscount(Unit unit, Unit other) {
    FactionTemplateRec* factionTemplate = g_factionTemplateDB.GetRecord(unit.Fields().unitFieldFactiontemplate);

    if (!factionTemplate) {
        return 0.0f;
    }

    FactionRec* faction = g_factionDB.GetRecord(factionTemplate->m_faction);

    if (!faction || faction->m_reputationIndex < 0) {
        return 0.0f;
    }

    switch (Units::UnitReaction(unit, other)) {
        case UNIT_REACTION_FRIENDLY:
            return 0.05f;

        case UNIT_REACTION_HONORED:
            return 0.1f;

        case UNIT_REACTION_REVERED:
            return 0.15f;

        case UNIT_REACTION_EXALTED:
            return 0.2f;

        default:
            return 0.0f;
    }
}

bool Units::IsFriendly(Unit unit, Unit other) {
    return Units::UnitReaction(unit, other) >= UNIT_REACTION_FRIENDLY || Units::IsTreatAsRaidUnit(unit);
}

bool Units::IsHatedTowards(Unit unit, Unit other) {
    return Units::UnitReaction(unit, other) <= UNIT_REACTION_HOSTILE;
}

bool Units::CanAttack(Unit unit, Unit otherUnit) {
    if ((unit->m_obj->m_type & TYPE_PLAYER) && (static_cast<const CGPlayer_C*>(unit.Object())->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_COMMENTATOR)) {
        return false;
    }

    if ((otherUnit->m_obj->m_type & TYPE_PLAYER) && (static_cast<const CGPlayer_C*>(otherUnit.Object())->PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_GHOST)) {
        if (!unit.State().m_stats || !(unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_VISIBLE_TO_GHOSTS)) {
            return false;
        }
    }

    uint32_t targetFlags = otherUnit.Fields().unitFieldFlags;

    if ((targetFlags & UNIT_FLAGS::UNIT_FLAG_SPAWNING) || (targetFlags & UNIT_FLAGS::UNIT_FLAG_ON_TAXI) || (targetFlags & UNIT_FLAGS::UNIT_FLAG_NON_ATTACKABLE_1) || (targetFlags & UNIT_FLAGS::UNIT_FLAG_NON_ATTACKABLE_2) || (targetFlags & UNIT_FLAGS::UNIT_FLAG_UNINTERACTIBLE)) {
        return false;
    }

    uint32_t flags = unit.Fields().unitFieldFlags;

    if ((flags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) && (otherUnit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_IMMUNE_TO_PC)) {
        return false;
    }

    if (!(flags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) && (otherUnit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_IMMUNE_TO_NPC)) {
        return false;
    }

    if ((otherUnit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) && (flags & UNIT_FLAGS::UNIT_FLAG_IMMUNE_TO_PC)) {
        return false;
    }

    if (!(otherUnit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) && (flags & UNIT_FLAGS::UNIT_FLAG_IMMUNE_TO_NPC)) {
        return false;
    }

    Unit self = unit;
    Unit other = otherUnit;

    if ((unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_RESTRICT_VEHICLE_ATTACKS) || (otherUnit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_RESTRICT_VEHICLE_ATTACKS)) {
        const VehicleRec* vehicleRec = unit.State().m_vehicle ? unit.State().m_vehicle->m_vehicleRec : nullptr;
        const VehicleRec* otherVehicleRec = otherUnit.State().m_vehicle ? otherUnit.State().m_vehicle->m_vehicleRec : nullptr;

        if (vehicleRec && (vehicleRec->m_flags & VehicleRec::FLAGS::PREVENT_ATTACKS_WITH_PASSENGERS) && Units::FindRootVehicle(other, self) == self) {
            return false;
        }

        if (otherVehicleRec && (otherVehicleRec->m_flags & VehicleRec::FLAGS::PREVENT_ATTACKS_WITH_PASSENGERS) && Units::FindRootVehicle(self, other) == other) {
            return false;
        }
    }

    CGUnitData* data = &unit.Fields();

    if (!(data->unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) && !(otherUnit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED)) {
        return Units::IsHatedTowards(unit, otherUnit) || Units::IsHatedTowards(otherUnit, unit);
    }

    if ((data->unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) && (otherUnit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED)) {
        bool result = false;

        if (!Units::IsFriendly(unit, otherUnit)) {
            Unit controller = Units::GetControllingPlayer(self);
            Unit otherController = Units::GetControllingPlayer(other);

            if (controller && otherController) {
                CGPlayer_C* player1 = static_cast<CGPlayer_C*>(controller.Object());
                CGPlayer_C* player2 = static_cast<CGPlayer_C*>(otherController.Object());

                if (player1->GetDuelTeam() && player2->GetDuelTeam() && player1->PlayerData().playerDuelArbiter == player2->PlayerData().playerDuelArbiter) {
                    STORM_ASSERT(player1->GetDuelTeam() != player2->GetDuelTeam());
                    result = true;
                } else {
                    uint8_t otherPvp = otherUnit.Fields().pvpFlags;

                    if (otherPvp & UNIT_PVP_FLAG_PVP) {
                        if (!(unit.Fields().pvpFlags & UNIT_PVP_FLAG_SANCTUARY)) {
                            result = !(otherPvp & UNIT_PVP_FLAG_SANCTUARY);
                        }
                    } else {
                        uint8_t pvp = unit.Fields().pvpFlags;

                        if ((pvp & UNIT_PVP_FLAG_FFA) && (otherPvp & UNIT_PVP_FLAG_FFA)) {
                            result = true;
                        } else if (((pvp & UNIT_PVP_FLAG_UNKNOWN_1) || (otherPvp & UNIT_PVP_FLAG_UNKNOWN_1)) && !(pvp & UNIT_PVP_FLAG_SANCTUARY)) {
                            result = !(otherPvp & UNIT_PVP_FLAG_SANCTUARY);
                        }
                    }
                }
            } else if (!(unit.Fields().pvpFlags & UNIT_PVP_FLAG_SANCTUARY)) {
                result = !(otherUnit.Fields().pvpFlags & UNIT_PVP_FLAG_SANCTUARY);
            }
        }

        return result;
    }

    if ((data->unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) && (otherUnit.Fields().pvpFlags & UNIT_PVP_FLAG_SANCTUARY)) {
        return false;
    }

    if ((otherUnit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) && (data->pvpFlags & UNIT_PVP_FLAG_SANCTUARY)) {
        return false;
    }

    return !Units::IsFriendly(unit, otherUnit);
}

bool Units::IsDuelingWith(Unit unit, Unit other) {
    if (!other || !(other->m_obj->m_type & TYPE_UNIT)) {
        return false;
    }

    bool dueling = false;

    if (!(unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) || !(other.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED)) {
        return dueling;
    }

    Unit controller = (unit->m_obj->m_type & TYPE_PLAYER) ? unit : Units::GetControllingPlayer(unit);
    Unit otherController = (other->m_obj->m_type & TYPE_PLAYER) ? other : Units::GetControllingPlayer(other);

    if (controller && otherController) {
        CGPlayerLocalData* player = &static_cast<CGPlayer_C*>(controller.Object())->PlayerData();
        uint32_t team = player->playerDuelTeam;

        if (team) {
            CGPlayerLocalData* otherPlayer = &static_cast<CGPlayer_C*>(otherController.Object())->PlayerData();
            uint32_t otherTeam = otherPlayer->playerDuelTeam;

            if (otherTeam && player->playerDuelArbiter == otherPlayer->playerDuelArbiter && team != otherTeam) {
                dueling = true;
            }
        }

        return dueling;
    }

    if (Units::IsActivePlayer(unit) && !otherController) {
        if (Units::GetOwnerGUID(other)->m_guid && *Units::GetOwnerGUID(other) == CGDuelInfo::m_dueler) {
            dueling = true;
        }
    } else if (Units::IsActivePlayer(other) && !controller) {
        if (Units::GetOwnerGUID(unit)->m_guid && *Units::GetOwnerGUID(unit) == CGDuelInfo::m_dueler) {
            dueling = true;
        }
    }

    return dueling;
}

BOOL Units::IsInPartyOrRaid(Unit unit) {
    if (!(unit.Fields().unitNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_SPELL_CLICK) || (unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_PREVENT_SPELL_CLICK)) {
        return FALSE;
    }

    if (!(unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_RESTRICT_PARTY_INTERACTION)) {
        return TRUE;
    }

    WOWGUID guid = unit->m_obj->m_guid;

    if (CGPartyInfo::IsPlayerOrPetInParty(guid)) {
        return TRUE;
    }

    WOWGUID raidGuid = unit->m_obj->m_guid;
    return CGRaidInfo::IsPlayerOrPetInRaid(raidGuid) ? 1 : 0;
}

uint32_t Units::GetCreatureFamily(Unit unit) {
    if (unit.State().m_stats) {
        return unit.State().m_stats->m_family;
    }

    return 0;
}

UNIT_REACTION FactionTemplateReaction(const FactionTemplateRec* faction, const FactionTemplateRec* other) {
    int32_t otherGroup = other->m_factionGroup;

    if (otherGroup & faction->m_enemyGroup) {
        return UNIT_REACTION_HOSTILE;
    }

    for (uint32_t i = 0; i < 4 && faction->m_enemies[i]; i++) {
        if (faction->m_enemies[i] == other->m_faction) {
            return UNIT_REACTION_HOSTILE;
        }
    }

    if (otherGroup & faction->m_friendGroup) {
        return UNIT_REACTION_FRIENDLY;
    }

    for (uint32_t i = 0; i < 4 && faction->m_friend[i]; i++) {
        if (faction->m_friend[i] == other->m_faction) {
            return UNIT_REACTION_FRIENDLY;
        }
    }

    if (faction->m_factionGroup & other->m_friendGroup) {
        return UNIT_REACTION_FRIENDLY;
    }

    for (uint32_t i = 0; i < 4 && other->m_friend[i]; i++) {
        if (other->m_friend[i] == faction->m_faction) {
            return UNIT_REACTION_FRIENDLY;
        }
    }

    return static_cast<UNIT_REACTION>((~(static_cast<uint32_t>(faction->m_flags) >> 12) & 2) | 1);
}

bool Units::IsBossMob(Unit unit) {
    if (unit.State().m_stats) {
        return (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_BOSS_MOB) != 0;
    }

    return false;
}

bool Units::IsLinkAll(Unit unit) {
    if (unit.State().m_stats) {
        return (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_LINK_ALL) != 0;
    }

    return false;
}

bool Units::IsTreatAsRaidUnit(Unit unit) {
    if (unit.State().m_stats) {
        return (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_TREAT_AS_RAID_UNIT) != 0;
    }

    return false;
}

bool Units::CanAidPlayers(Unit unit) {
    if (unit.State().m_stats) {
        return (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_CAN_ASSIST) != 0;
    }

    return false;
}

CREATURE_CLASSIFICATION Units::GetCreatureClassification(Unit unit) {
    if (!unit.State().m_stats || unit.Fields().unitFieldPetnumber) {
        return CREATURE_CLASSIFICATION_NORMAL;
    }

    return unit.State().m_stats->m_rank;
}

bool Units::FactionHasReputation(int32_t factionId) {
    FactionRec* rec = g_factionDB.GetRecord(factionId);
    if (!rec) {
        return false;
    }

    STORM_ASSERT(rec->m_reputationIndex < MAX_REPUTATION_FACTIONS);
    return rec->m_reputationIndex >= 0;
}

Unit Units::GetControllingPlayer(Unit unit) {
    Unit other = unit;
    const WOWGUID* controller = Units::GetOwnerGUID(unit);

    if (*controller) {
        controller = Units::GetOwnerGUID(unit);
        other = Unit::Find(*controller);
    }

    if (!other) {
        return nullptr;
    }

    if (!(other->m_obj->m_type & TYPE_PLAYER)) {
        controller = Units::GetOwnerGUID(other);
        other = Unit::Find(*controller);

        if (!other || !(other->m_obj->m_type & TYPE_PLAYER)) {
            return nullptr;
        }
    }

    return other;
}

uint64_t Units::GetCreatorGuid(Unit unit) {
    CGUnitData* other = &unit.Fields();

    if (other->unitFieldCharmedby || other->unitFieldSummonedby) {
        return 0;
    }

    return other->unitFieldCreatedby.m_guid;
}

bool Units::CanGainXP(Unit unit) {
    CGUnitData* other = &unit.Fields();

    if (!other->unitFieldPetnumber) {
        return false;
    }

    Unit owner = Unit::From(ClntObjMgrObjectPtr(other->unitFieldCreatedby, TYPE_PLAYER, __FILE__, __LINE__));
    return owner && owner.Fields().classId == CLASS_HUNTER;
}

BOOL Units::IsPVPLeader(Unit unit) {
    if (!(unit.Fields().pvpFlags & UNIT_PVP_FLAG_PVP)) {
        return FALSE;
    }

    if (!unit.State().m_stats || !unit.State().m_stats->m_racialLeader) {
        return FALSE;
    }

    return TRUE;
}

int32_t Units::GetCreatureType(Unit unit) {
    uint32_t form = unit.State().m_appearance->m_shapeshiftSuppressed ? 0 : unit.Fields().shapeshiftForm;
    SpellShapeshiftFormRec* shapeshift = g_spellShapeshiftFormDB.GetRecord(form);

    if (shapeshift && shapeshift->m_creatureType > 0) {
        return shapeshift->m_creatureType;
    }

    if (unit.State().m_stats) {
        return unit.State().m_stats->m_type;
    }

    ChrRacesRec* race = g_chrRacesDB.GetRecord(unit.Fields().raceID);

    if (!race || race->m_creatureType <= 0) {
        return 0;
    }

    return race->m_creatureType;
}

PetPersonalityRec* Units::GetPetPersonality(Unit unit) {
    CGUnitData* other = &unit.Fields();

    if (!other->unitFieldPetnumber) {
        return nullptr;
    }

    Unit owner = Unit::From(ClntObjMgrObjectPtr(other->unitFieldCreatedby, TYPE_PLAYER, __FILE__, __LINE__));

    if (!owner || owner.Fields().classId != CLASS_HUNTER) {
        return nullptr;
    }

    PetPersonalityRec* prec = g_petPersonalityDB.GetRecord(PET_PERSONALITY_ID_STANDARD);
    STORM_ASSERT(prec);
    return prec;
}

BOOL Units::IsControlledByViewer(Unit unit) {
    return Units::IsActivePlayer(unit) || unit->m_obj->m_guid == Units::s_activeMover || (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_CONTROLLED_BY_VIEWER);
}

uint32_t Units::GetHappinessIndex(Unit unit) {
    PetPersonalityRec* personality = Units::GetPetPersonality(unit);

    if (!personality) {
        return 0;
    }

    uint32_t index = 1;

    while (unit.Fields().unitFieldPower[4] >= static_cast<uint32_t>(personality->m_happinessThreshold[index])) {
        if (++index >= 3) {
            break;
        }
    }

    return index - 1;
}

bool Units::IsPetBarUsed(Unit unit) {
    if (unit.State().m_stats && (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_NO_PET_BAR)) {
        return false;
    }

    Unit player = Unit::From(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (!player || player->GetTransportGUID() != unit->m_obj->m_guid.m_guid || !unit.State().m_vehicle) {
        return true;
    }

    VehicleSeatRec* seat = unit.State().m_vehicle->GetVehicleSeatRec(player.State().m_movement->m_transportSeat);
    return !seat || seat->m_vehicleAbilityDisplay != 0;
}

UNIT_REACTION Units::UnitReaction(Unit unit, Corpse corpse) {
    FactionTemplateRec* faction = g_factionTemplateDB.GetRecord(unit.Fields().unitFieldFactiontemplate);
    FactionTemplateRec* other = g_factionTemplateDB.GetRecord(Corpses::GetFactionTemplate(corpse));

    if (faction && other) {
        return FactionTemplateReaction(faction, other);
    }

    return UNIT_REACTION_NEUTRAL;
}

SummonPropertiesRec* Units::GetSummonProperties(Unit unit) {
    SpellRec spell;

    if (g_spellDB.GetRecord(unit.Fields().unitCreatedBySpell, &spell)) {
        for (int32_t i = 0; i < NUM_SPELL_EFFECTS; i++) {
            if (spell.m_effect[i] == SPELL_EFFECT_SUMMON) {
                return g_summonPropertiesDB.GetRecord(spell.m_effectMiscValueB[i]);
            }
        }
    }

    return nullptr;
}

bool Units::CanAssist(Unit unit, Corpse corpse) {
    return Units::UnitReaction(unit, corpse) >= UNIT_REACTION_FRIENDLY;
}

bool Units::IsNotHostileTo(Unit unit, Unit other) {
    return Units::UnitReaction(unit, other) >= UNIT_REACTION_NEUTRAL;
}

bool Units::CanAssist(Unit unit, Unit other, bool ignoreFlags) {
    uint32_t flags = other.Fields().unitFieldFlags;

    if ((flags & UNIT_FLAGS::UNIT_FLAG_UNINTERACTIBLE) || (!ignoreFlags && (((unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) && (flags & UNIT_FLAGS::UNIT_FLAG_IMMUNE_TO_PC)) || (!(unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) && (flags & UNIT_FLAGS::UNIT_FLAG_IMMUNE_TO_NPC))))) {
        return false;
    }

    if (Units::UnitReaction(unit, other) < UNIT_REACTION_FRIENDLY && (!unit.State().m_stats || !(unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_TREAT_AS_RAID_UNIT))) {
        return false;
    }

    if (other.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) {
        CGPlayer_C* mine = static_cast<CGPlayer_C*>(Units::GetControllingPlayer(unit).Object());
        CGPlayer_C* theirs = static_cast<CGPlayer_C*>(Units::GetControllingPlayer(other).Object());

        if (mine && theirs && theirs->PlayerData().playerDuelTeam) {
            if (mine->PlayerData().playerDuelArbiter != theirs->PlayerData().playerDuelArbiter || mine->PlayerData().playerDuelTeam != theirs->PlayerData().playerDuelTeam) {
                return false;
            }
        }

        uint8_t bytes = other.Fields().pvpFlags;

        if ((bytes & UNIT_PVP_FLAG_FFA) && !(unit.Fields().pvpFlags & UNIT_PVP_FLAG_FFA)) {
            return false;
        }

        return !(unit.Fields().pvpFlags & UNIT_PVP_FLAG_SANCTUARY) || (bytes & UNIT_PVP_FLAG_SANCTUARY) || !(bytes & UNIT_PVP_FLAG_PVP);
    }

    if (!(unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED)) {
        return true;
    }

    return ignoreFlags || (other.Fields().pvpFlags & UNIT_PVP_FLAG_PVP) || Units::CanAidPlayers(other) || Units::IsTreatAsRaidUnit(other);
}

bool Units::CanAttackNow(Unit unit, Unit other) {
    if (Units::IsDeadOrGhost(unit)) {
        if (unit->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
            return false;
        }

        CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

        if (!player || !player->GetPossessedUnit()) {
            return false;
        }
    }

    if (Units::IsMounted(unit) && !(unit.State().m_stats && (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_ALLOW_MOUNTED_COMBAT)) && !Units::CanAutoDismount(unit)) {
        return false;
    }

    if (other.Fields().unitFieldHealth <= 0 && !(other.Fields().unitDynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_DEAD)) {
        return false;
    }

    return Units::CanAttack(unit, other);
}

bool Units::CanCooperate(Unit unit, Unit other) {
    if (other == unit) {
        return false;
    }

    if (unit.Fields().unitFieldCharmedby || other.Fields().unitFieldCharmedby) {
        return false;
    }

    FactionTemplateRec* mine = g_factionTemplateDB.GetRecord(unit.Fields().unitFieldFactiontemplate);
    FactionTemplateRec* theirs = g_factionTemplateDB.GetRecord(other.Fields().unitFieldFactiontemplate);

    if (mine && theirs && mine->m_factionGroup != theirs->m_factionGroup) {
        return false;
    }

    return !Units::CanAttack(unit, other);
}

bool Units::IsInMyParty(Unit unit, Unit other) {
    if (other == unit) {
        return true;
    }

    if (other.State().m_stats && (other.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_TREAT_AS_RAID_UNIT)) {
        return true;
    }

    if (!(unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) || !(other.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED)) {
        return false;
    }

    Unit controller = Units::GetControllingPlayer(unit);
    Unit otherController = Units::GetControllingPlayer(other);

    if (!controller || !otherController) {
        return false;
    }

    if (Units::IsActivePlayer(controller)) {
        WOWGUID guid = otherController->m_obj->m_guid;

        if (CGGameUI::IsPartyMember(guid)) {
            return true;
        }
    }

    if (Units::IsActivePlayer(otherController)) {
        WOWGUID guid = controller->m_obj->m_guid;

        if (CGGameUI::IsPartyMember(guid)) {
            return true;
        }
    }

    return false;
}

bool Units::IsInMyPartyOrRaid(Unit unit, Unit other) {
    if (other == unit) {
        return true;
    }

    if (!(unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED) || !(other.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PLAYER_CONTROLLED)) {
        return false;
    }

    Unit controller = Units::GetControllingPlayer(unit);
    Unit otherController = Units::GetControllingPlayer(other);

    if (!controller || !otherController) {
        return false;
    }

    if (Units::IsActivePlayer(controller)) {
        WOWGUID guid = otherController->m_obj->m_guid;

        if (CGGameUI::IsInParty(guid)) {
            return true;
        }
    }

    if (Units::IsActivePlayer(otherController)) {
        WOWGUID guid = controller->m_obj->m_guid;

        if (CGGameUI::IsInParty(guid)) {
            return true;
        }
    }

    return false;
}

BOOL Units::IsArenaOpponent(const WOWGUID& guid) {
    for (int32_t i = 0; i < MAX_ARENA_ENEMIES; i++) {
        if (CGBattlefieldInfo::m_arenaOpponents[i] == guid) {
            return TRUE;
        }
    }

    return FALSE;
}

BOOL Units::IsHostileCritter(Unit unit) {
    if (Units::GetCreatureType(unit) != CREATURE_TYPE_HUMANOID) {
        return FALSE;
    }

    if (Units::IsActivePlayer(unit)) {
        return FALSE;
    }

    if (!(GetVisibleAuraEffectFlags() & AURA_CHANGE_MODEL_HOSTILE_PLAYERS_ONLY)) {
        return TRUE;
    }

    if (unit->m_obj->m_type & TYPE_PLAYER) {
        CGPlayer_C* player = ClntObjMgrGetActivePlayerObj();

        if (!player || Units::IsHatedTowards(player, unit)) {
            return TRUE;
        }
    }

    return FALSE;
}

const WOWGUID* Units::GetOwnerGUID(Unit unit) {
    CGUnitData* other = &unit.Fields();

    if (other->unitFieldCharmedby) {
        return &other->unitFieldCharmedby;
    }

    return &other->unitFieldCreatedby;
}

bool Units::IsPossessedBy(Unit unit, const WOWGUID& guid) {
    return (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_POSSESSED) && *Units::GetOwnerGUID(unit) == guid;
}

bool Units::HasCreator(Unit unit) {
    return unit.Fields().unitFieldCreatedby.m_guid != 0;
}

bool Units::HasSummoner(Unit unit) {
    return unit.Fields().unitFieldSummonedby.m_guid != 0;
}

bool Units::IsGuildMaster(Unit unit) {
    uint32_t npcFlags = unit.Fields().unitNpcFlags;
    return (npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_PETITIONER) && (npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_TABARD_DESIGNER);
}

bool Units::IsCharmed(Unit unit) {
    return unit.Fields().unitFieldCharmedby != WOWGUID();
}
