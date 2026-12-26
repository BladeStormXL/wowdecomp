#include "game/entities/units/UnitSpellRules.h"
#include <cstdint>
#include <windows.h>
#include "engine/base/CDataStore.h"
#include "engine/math/cmath.h"
#include "engine/storm/storm.h"
#include "engine/ui/script/FrameScript.h"
#include "game/data/cache/CreatureStats.h"
#include "game/data/cache/DBCacheInstances.h"
#include "game/data/cache/ItemStats.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/AreaGroupRec.h"
#include "game/data/records/AreaTableRec.h"
#include "game/data/records/CreatureFamilyRec.h"
#include "game/data/records/MapRec.h"
#include "game/data/records/SkillLineAbilityRec.h"
#include "game/data/records/SkillRaceClassInfoRec.h"
#include "game/data/records/SpellCastTimesRec.h"
#include "game/data/records/SpellRec.h"
#include "game/data/records/SpellShapeshiftFormRec.h"
#include "game/entities/effects/Missile_C.h"
#include "game/entities/items/Items.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/units/AuraData.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAnimation.h"
#include "game/entities/units/UnitAppearance.h"
#include "game/entities/units/UnitAuras.h"
#include "game/entities/units/UnitBehaviour.h"
#include "game/entities/units/UnitInteraction.h"
#include "game/entities/units/UnitMount.h"
#include "game/entities/units/UnitMoves.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/Units.h"
#include "game/network/Types.h"
#include "game/spells/SpellEnums.h"
#include "game/spells/SpellTable.h"
#include "game/spells/Spell_C.h"
#include "game/spells/Types.h"
#include "game/ui/abilities/SpellBookFrame.h"
#include "game/ui/action-bars/PetInfo.h"
#include "game/ui/character/ReputationInfo.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/Types.h"
#include "game/world/time/GameTime.h"

uint32_t Units::s_spellInterruptTrackingMask = 1;

void Units::SetCastSchoolImmunities(Unit unit, int32_t immunities) {
    unit.State().m_spells.m_castSchoolImmunities = immunities;
}

void Units::SetCastImmunities(Unit unit, int32_t immunities) {
    unit.State().m_spells.m_castImmunities = immunities;
}

int32_t UnitBase::GetSpellRank(const CGObject_C& object, const SpellRec* spell) {
    Unit unit = Unit::Of(object);

    STORM_ASSERT(!unit->IsA(TYPE_PLAYER));

    int32_t rank = SPELL_RANK_POINTS_PER_LEVEL * unit.Fields().unitFieldLevel;

    if (spell->m_maxLevel > 0 && rank >= SPELL_RANK_POINTS_PER_LEVEL * spell->m_maxLevel) {
        rank = SPELL_RANK_POINTS_PER_LEVEL * spell->m_maxLevel;
    }

    if (rank < 0) {
        return 0;
    }

    return rank;
}

int32_t UnitBase::GetSpellCastingTime(const CGObject_C& object, const SpellRec* spell) {
    Unit unit = Unit::Of(object);

    if (!spell) {
        return 0;
    }

    SpellCastTimesRec* castTime = g_spellCastTimesDB.GetRecord(spell->m_castingTimeIndex);

    if (!castTime) {
        return 0;
    }

    int32_t time = castTime->m_base + castTime->m_perLevel * static_cast<int32_t>(static_cast<uint32_t>(Units::GetSpellRank(unit, spell)) / SPELL_RANK_POINTS_PER_LEVEL - spell->m_baseLevel);

    if (time < castTime->m_minimum) {
        time = castTime->m_minimum;
    }

    if (!(spell->m_attributes & (SPELL_ATTR0::SPELL_ATTR0_IS_ABILITY | SPELL_ATTR0::SPELL_ATTR0_IS_TRADESKILL)) && !(spell->m_attributesExC & SPELL_ATTR3::SPELL_ATTR3_IGNORE_CASTER_MODIFIERS) && time > 0) {
        const CGUnitData* fields = &unit.Fields();

        if (fnotequal(fields->unitModCastSpeed, 1.0f)) {
            time = static_cast<int32_t>(time * fields->unitModCastSpeed);
        }
    }

    if (spell->m_attributes & SPELL_ATTR0::SPELL_ATTR0_USES_RANGED_SLOT) {
        time = 0x7FFFFFFF;
    }

    return time <= 0 ? 0 : time;
}

uint32_t Units::GetShapeshiftForm(Unit unit) {
    if (unit.State().m_appearance->m_shapeshiftSuppressed) {
        return 0;
    }

    return unit.Fields().shapeshiftForm;
}

bool Units::IsShapeShifted(Unit unit) {
    if (unit.State().m_appearance->m_shapeshiftSuppressed) {
        return false;
    }

    uint32_t form = unit.Fields().shapeshiftForm;

    if (!form) {
        return false;
    }

    const SpellShapeshiftFormRec* shape = g_spellShapeshiftFormDB.GetRecord(form);
    STORM_ASSERT(shape);
    return !(shape->m_flags & SPELL_SHAPESHIFT_FORM_FLAG_STANCE);
}

void Units::PreemptivelyCancelShapeshift(Unit unit) {
    if (!(unit->m_obj->m_type & TYPE_PLAYER)) {
        return;
    }

    uint32_t form = unit.State().m_appearance->m_shapeshiftSuppressed ? 0 : unit.Fields().shapeshiftForm;
    SpellShapeshiftFormRec* shapeshift = g_spellShapeshiftFormDB.GetRecord(form);

    if (shapeshift) {
        CGUnitData* other = &unit.Fields();

        for (uint32_t i = 0; i < NUM_SHAPESHIFT_DISPLAY_IDS; i++) {
            if (other->unitFieldDisplayid == shapeshift->m_creatureDisplayID[i]) {
                unit.State().m_appearance->m_displayId = other->unitFieldNativedisplayid;
                unit->UpdateDisplayInfo(0);
                break;
            }
        }
    }

    unit.State().m_appearance->m_shapeshiftSuppressed = 1;
    FrameScript_SignalEvent(SCRIPT_EVENT_UPDATE_SHAPESHIFT_FORM, nullptr);
}

bool Units::IsCancelShapeshiftAtFlightMaster(Unit unit) {
    if (unit.State().m_appearance->m_shapeshiftSuppressed) {
        return false;
    }

    uint32_t form = unit.Fields().shapeshiftForm;

    if (!form) {
        return false;
    }

    const SpellShapeshiftFormRec* shape = g_spellShapeshiftFormDB.GetRecord(form);
    STORM_ASSERT(shape);
    int32_t flags = shape->m_flags;
    return !(flags & SPELL_SHAPESHIFT_FORM_FLAG_STANCE) || (flags & SPELL_SHAPESHIFT_FORM_FLAG_CANCEL_STANCE_AT_FLIGHT_MASTER);
}

bool Units::IsSpellAllowedInArena(const SpellRec* spell) {
    MapRec* map = g_mapDB.GetRecord(CGGameUI::m_iCurrentMapID);

    if (map && map->m_instanceType == MAP_INSTANCE_TYPE::MAP_INSTANCE_TYPE_ARENA_BATTLEFIELD) {
        SPELL_ATTR4 attributes = spell->m_attributesExD;

        if (!(attributes & SPELL_ATTR4::SPELL_ATTR4_IGNORE_DEFAULT_ARENA_RESTRICTIONS) && (spell->m_recoveryTime > 900000 || spell->m_categoryRecoveryTime > 900000 || (attributes & SPELL_ATTR4::SPELL_ATTR4_NOT_USABLE_IN_ARENA))) {
            return false;
        }
    }

    return true;
}

bool Units::IsAreaInAreaGroup(int32_t areaId, int32_t areaGroupId, int32_t* checked) {
    if (checked) {
        *checked = 0;
    }

    AreaTableRec* area = g_areaTableDB.GetRecord(areaId);

    if (!area) {
        return false;
    }

    while (areaGroupId) {
        AreaGroupRec* group = g_areaGroupDB.GetRecord(areaGroupId);

        if (!group) {
            return false;
        }

        for (uint32_t i = 0; i < NUM_AREA_GROUP_AREAS; i++) {
            if (!group->m_areaID[i]) {
                break;
            }

            if (checked) {
                (*checked)++;
            }

            if (area->m_ID == group->m_areaID[i] || area->m_parentAreaID == group->m_areaID[i]) {
                return true;
            }
        }

        areaGroupId = group->m_nextAreaID;
    }

    return false;
}

bool Units::IsCastNotInterruptible(Unit unit) {
    if (!(unit.State().m_clientFlags2 & UNIT_CLIENT_FLAGS2::UNIT_CLIENT_FLAG2_CAST_NOT_INTERRUPTIBLE)) {
        return false;
    }

    bool isPlayer = (unit->m_obj->m_type & TYPE_PLAYER) != 0;
    uint32_t interruptSpecial = isPlayer ? 0 : CGSpellBook::m_interruptSpecialSchoolMask;
    uint32_t silenceSpecial = isPlayer ? 0 : CGSpellBook::m_silenceSpecialSchoolMask;

    return CGSpellBook::m_interruptSchoolMask || interruptSpecial || CGSpellBook::m_silenceSchoolMask || silenceSpecial;
}

bool Units::ProcessCastNotInterruptible(Unit unit, const SpellRec* spell) {
    unit.State().m_clientFlags2 &= ~UNIT_CLIENT_FLAGS2::UNIT_CLIENT_FLAG2_CAST_NOT_INTERRUPTIBLE;

    if (spell->m_attributesExG & SPELL_ATTR7::SPELL_ATTR7_NO_UI_NOT_INTERRUPTIBLE) {
        return false;
    }

    if (ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__) && spell->m_preventionType == SPELL_PREVENTION_TYPE_SILENCE) {
        bool isPlayer = (unit->m_obj->m_type & TYPE_PLAYER) != 0;
        uint32_t interrupt = CGSpellBook::m_interruptSchoolMask;
        uint32_t silence = CGSpellBook::m_silenceSchoolMask;
        uint32_t interruptSpecial = isPlayer ? 0 : CGSpellBook::m_interruptSpecialSchoolMask;
        uint32_t silenceSpecial = !isPlayer ? CGSpellBook::m_silenceSpecialSchoolMask : 0;

        if (!interrupt && !interruptSpecial && !silence && !silenceSpecial) {
            return true;
        }

        uint32_t immunities = unit.State().m_spells.m_castImmunities;
        uint32_t schoolImmunities = unit.State().m_spells.m_castSchoolImmunities;

        if (immunities & (1 << SPELL_MECHANIC_INTERRUPT)) {
            interrupt = 0;
            interruptSpecial = 0;
        } else if (schoolImmunities) {
            interrupt &= ~schoolImmunities;
            interruptSpecial &= ~schoolImmunities;
        }

        if (immunities & (1 << SPELL_MECHANIC_SILENCE)) {
            silence = 0;
            silenceSpecial = 0;
        } else if (schoolImmunities) {
            silence &= ~schoolImmunities;
            silenceSpecial &= ~schoolImmunities;
        }

        if (interrupt || interruptSpecial || silence || silenceSpecial) {
            if (Units::HasAuraEffect(unit, SPELL_AURA_SCHOOL_IMMUNITY) || Units::HasAuraEffect(unit, SPELL_AURA_MECHANIC_IMMUNITY) || Units::HasAuraEffect(unit, SPELL_AURA_EFFECT_IMMUNITY) || Units::HasAuraEffect(unit, SPELL_AURA_STATE_IMMUNITY)) {
                SpellRec auraSpell;

                for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
                    if (!interrupt && !interruptSpecial && !silence && !silenceSpecial) {
                        break;
                    }

                    AuraData* aura = Units::GetAura(unit, i);

                    if (!g_spellDB.GetRecord(aura->m_spellId, &auraSpell)) {
                        continue;
                    }

                    for (uint32_t j = 0; j < NUM_SPELL_EFFECTS; j++) {
                        switch (auraSpell.m_effectAura[j]) {
                            case SPELL_AURA_EFFECT_IMMUNITY:
                                if (auraSpell.m_effectMiscValue[j] == SPELL_EFFECT_INTERRUPT_CAST) {
                                    interrupt = 0;
                                    interruptSpecial = 0;
                                }

                                break;

                            case SPELL_AURA_STATE_IMMUNITY:
                                if (auraSpell.m_effectMiscValue[j] == SPELL_AURA_MOD_SILENCE) {
                                    silence = 0;
                                    silenceSpecial = 0;
                                }

                                break;

                            case SPELL_AURA_SCHOOL_IMMUNITY: {
                                uint32_t mask = auraSpell.m_effectMiscValue[j];

                                if (mask & interrupt) {
                                    interrupt &= ~mask;
                                }

                                if (mask & interruptSpecial) {
                                    interruptSpecial &= ~mask;
                                }

                                if (mask & silence) {
                                    silence &= ~mask;
                                }

                                if (mask & silenceSpecial) {
                                    silenceSpecial &= ~mask;
                                }

                                break;
                            }

                            case SPELL_AURA_MECHANIC_IMMUNITY:
                                if (auraSpell.m_effectMiscValue[j] == SPELL_MECHANIC_SILENCE) {
                                    silence = 0;
                                    silenceSpecial = 0;
                                } else if (auraSpell.m_effectMiscValue[j] == SPELL_MECHANIC_INTERRUPT) {
                                    interrupt = 0;
                                    interruptSpecial = 0;
                                }

                                break;

                            default:
                                break;
                        }
                    }
                }
            }

            if (interrupt || interruptSpecial || silence || silenceSpecial) {
                return false;
            }
        }
    }

    unit.State().m_clientFlags2 |= UNIT_CLIENT_FLAGS2::UNIT_CLIENT_FLAG2_CAST_NOT_INTERRUPTIBLE;
    return true;
}

bool Units::IgnoresAuraState(Unit unit, const SpellRec* spell) {
    Unit other = unit;

    while (other.Fields().unitFieldCreatedby) {
        Unit creator = Unit::Find(other.Fields().unitFieldCreatedby);

        if (!creator) {
            break;
        }

        other = creator;
    }

    return Units::AffectedByAura(other, SPELL_AURA_ABILITY_IGNORE_AURASTATE, spell);
}

bool Units::CheckStealthRules(Unit unit, const SpellRec* spell, int32_t* reason) {
    if (!(spell->m_attributes & SPELL_ATTR0::SPELL_ATTR0_ONLY_STEALTHED) || (unit.Fields().visFlags & UNIT_VIS_FLAG_CREEP) || Units::AffectedByAura(unit, SPELL_AURA_MOD_IGNORE_SHAPESHIFT, spell)) {
        return true;
    }

    *reason = 95;
    return false;
}

SkillLineAbilityRec* Units::LookupAbility(Unit unit, int32_t spellId) {
    if (!unit.State().m_stats) {
        return SpellTableLookupAbility(unit.Fields().raceID, unit.Fields().classId, spellId);
    }

    SkillLineAbilityRec* ability = nullptr;
    CreatureFamilyRec* family = g_creatureFamilyDB.GetRecord(unit.State().m_stats->m_family);

    if (family) {
        for (uint32_t i = 0; i < NUM_CREATURE_FAMILY_SKILL_LINES; i++) {
            ability = SpellTableLookupPetAbility(family->m_skillLine[i], spellId);

            if (ability) {
                break;
            }
        }
    }

    return ability;
}

bool Units::IsSpellKnown(Unit unit, int32_t spellId) {
    if (Units::IsActivePlayer(unit)) {
        if (static_cast<uint32_t>(spellId) <= static_cast<uint32_t>(g_spellDB.GetMaxID())) {
            return s_knownSpellBits.IsSet(spellId);
        }
    } else if (unit->m_obj->m_guid == CGPetInfo::GetPet(0)) {
        return HasPetSpell(spellId);
    }

    return false;
}

bool Units::IsSpellSuperceded(Unit unit, int32_t spellId) {
    SkillLineAbilityRec* ability = Units::LookupAbility(unit, spellId);

    if (!ability) {
        return false;
    }

    while (ability->m_supercededBySpell > 0) {
        if (Units::IsSpellKnown(unit, ability->m_supercededBySpell)) {
            return true;
        }

        ability = Units::LookupAbility(unit, ability->m_supercededBySpell);

        if (!ability) {
            return false;
        }
    }

    return false;
}

uint8_t Units::GetActivePlayerFieldBytes0(Unit unit) {
    if (unit->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return CGPlayerLocalData::LOCAL_FLAG_NONE;
    }

    return Player::From(unit).PlayerData().m_playerLocalFlags;
}

bool Units::GetSpellRequiredLevel(Unit unit, int32_t spellId, int32_t* level) {
    SpellRec spell;

    if (!g_spellDB.GetRecord(spellId, &spell)) {
        return false;
    }

    SkillLineAbilityRec* ability = Units::LookupAbility(unit, spellId);

    if (!ability) {
        return false;
    }

    const SkillRaceClassInfoRec* info = SpellTableLookupInfo(unit.Fields().raceID, unit.Fields().classId, ability->m_skillLine);

    if (info) {
        int32_t required = info->m_minLevel;

        if (spell.m_spellLevel > required) {
            required = spell.m_spellLevel;
        }

        *level = required;
        return true;
    }

    *level = spell.m_spellLevel;
    return true;
}

bool Units::IsInFlyableZone(Unit unit, int32_t checkContinent) {
    return IsInFlyableArea() && (!(unit->m_obj->m_type & TYPE_PLAYER) || !checkContinent || CGGameUI::m_iCurrentMapID != MAP_NORTHREND || HasSpell(SPELL_ID_COLD_WEATHER_FLYING));
}

bool Units::CheckAndReportSpellInhibitFlags(Unit unit, PendingSpellCast* cast, const SpellRec* spell, Item item) {
    if (!spell) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return false;
    }

    MapRec* map = g_mapDB.GetRecord(CGGameUI::m_iCurrentMapID);

    if (map) {
        if (!Units::IsSpellAllowedInArena(spell)) {
            Spell_C_SpellFailed(cast, spell, SPELL_FAILED_NOT_IN_ARENA, -1, -1, false);
            return false;
        }

        if (map->m_instanceType != MAP_INSTANCE_TYPE::MAP_INSTANCE_TYPE_ARENA_BATTLEFIELD && (spell->m_attributesExF & SPELL_ATTR6::SPELL_ATTR6_ONLY_IN_ARENA)) {
            Spell_C_SpellFailed(cast, spell, SPELL_FAILED_ONLY_IN_ARENA, -1, -1, false);
            return false;
        }
    }

    if (item) {
        if (Spell_C_GetItemCooldown(item, nullptr, nullptr, nullptr)) {
            Spell_C_SpellFailed(cast, spell, SPELL_FAILED_ITEM_NOT_READY, -1, -1, false);
            return false;
        }
    } else {
        bool player = Units::IsActivePlayer(unit);

        if (Spell_C_GetSpellCooldown(spell->m_ID, !player, nullptr, nullptr, nullptr)) {
            Spell_C_SpellFailed(cast, spell, SPELL_FAILED_NOT_READY, -1, -1, false);
            return false;
        }

        if (!Spell_C_HaveSpellPower(unit, spell)) {
            Spell_C_SpellFailed(cast, spell, SPELL_FAILED_NO_POWER, -1, -1, false);
            return false;
        }
    }

    for (uint32_t i = 0; i < sizeof(spell->m_effect) / sizeof(spell->m_effect[0]); i++) {
        int32_t effect = spell->m_effect[i];

        if (effect == SPELL_EFFECT_LEARN_SPELL) {
            int32_t learn = spell->m_effectTriggerSpell[i];

            if (!learn) {
                WOWGUID none = { 0 };
                ItemStats_C* stats = g_itemDBCache.GetRecord(item.Entry(), none, nullptr, nullptr, false);

                if (stats) {
                    for (uint32_t j = 0; j < NUM_ITEM_SPELLS; j++) {
                        if (stats->m_spellTrigger[j] == ITEM_SPELL_TRIGGER::ITEM_SPELL_TRIGGER_LEARN_SPELL) {
                            learn = stats->m_spellId[j];
                            break;
                        }
                    }
                }
            }

            if (Units::IsSpellKnown(unit, learn) || Units::IsSpellSuperceded(unit, learn)) {
                SpellRec known;

                if (g_spellDB.GetRecord(learn, &known)) {
                    CGGameUI::DisplayError(ERR_SPELL_ALREADY_KNOWN_S, known.m_name_lang);
                } else {
                    CGGameUI::DisplayError(ERR_SPELL_ALREADY_KNOWN_S, "UNKNOWN");
                }

                return false;
            }
        }

        if (effect == SPELL_EFFECT_SUMMON_PET || effect == SPELL_EFFECT_TAMECREATURE || spell->m_effectAura[i] == SPELL_AURA_MOD_CHARM || spell->m_effectAura[i] == SPELL_AURA_MOD_POSSESS) {
            const WOWGUID* controlled = &unit.Fields().unitFieldCharm;

            if (!*controlled) {
                controlled = &unit.Fields().unitFieldSummon;
            }

            if (*controlled && !(spell->m_attributesEx & SPELL_ATTR1::SPELL_ATTR1_DISMISS_PET_FIRST)) {
                Spell_C_SpellFailed(cast, spell, unit.Fields().unitFieldCharm ? SPELL_FAILED_ALREADY_HAVE_CHARM : SPELL_FAILED_ALREADY_HAVE_SUMMON, -1, -1, false);
                return false;
            }
        }

        if (spell->m_implicitTargetA[i] == SPELL_IMPLICIT_TARGET::TARGET_UNIT_PET || spell->m_implicitTargetB[i] == SPELL_IMPLICIT_TARGET::TARGET_UNIT_PET) {
            const WOWGUID* controlled = &unit.Fields().unitFieldCharm;

            if (!*controlled) {
                controlled = &unit.Fields().unitFieldSummon;
            }

            if (!*controlled) {
                Spell_C_SpellFailed(cast, spell, SPELL_FAILED_NO_PET, -1, -1, false);
                return false;
            }

            if (effect == SPELL_EFFECT_LEARN_SPELL) {
                const WOWGUID* pet = &unit.Fields().unitFieldCharm;

                if (!*pet) {
                    pet = &unit.Fields().unitFieldSummon;
                }

                Unit petUnit = Unit::Find(*pet);

                if (petUnit) {
                    int32_t learn = spell->m_effectTriggerSpell[i];
                    int32_t level;

                    if (!Units::GetSpellRequiredLevel(petUnit, learn, &level)) {
                        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_SPELL_UNAVAILABLE, -1, -1, false);
                        return false;
                    }

                    if (Units::IsSpellKnown(petUnit, learn) || Units::IsSpellSuperceded(petUnit, learn)) {
                        CGGameUI::DisplayError(ERR_PET_SPELL_ALREADY_KNOWN_S, spell->m_name_lang);
                        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_DONT_REPORT, -1, -1, false);
                        return false;
                    }
                }
            }
        }
    }

    int32_t reason;

    if (unit.Fields().unitFieldHealth > 0) {
        if ((unit->m_obj->m_type & TYPE_PLAYER) && (Player::From(unit).PlayerData().m_playerLocalFlags & CGPlayerLocalData::LOCAL_FLAG_UNKNOWN_2)) {
            Spell_C_SpellFailed(cast, spell, SPELL_FAILED_SPELL_IN_PROGRESS, -1, -1, false);
            return false;
        }

        if (unit.Fields().unitFieldCharmedby && unit.Fields().unitFieldCharmedby != ClntObjMgrGetActivePlayer() && !Spell_C_CancelsCharm(unit, spell, &reason)) {
            if (reason) {
                Spell_C_SpellFailed(cast, spell, SPELL_FAILED_PREVENTED_BY_MECHANIC, reason, -1, false);
            } else {
                Spell_C_SpellFailed(cast, spell, SPELL_FAILED_CHARMED, -1, -1, false);
            }

            return false;
        }

        if ((unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_STUNNED) && !(spell->m_attributesExE & SPELL_ATTR5::SPELL_ATTR5_ALLOW_WHILE_STUNNED) && !(spell->m_attributesExG & SPELL_ATTR7::SPELL_ATTR7_NO_CLIENT_FAIL_WHILE_STUNNED_FLEEING_CONFUSED) && !Spell_C_CancelsStun(unit, spell, &reason)) {
            if (reason) {
                Spell_C_SpellFailed(cast, spell, SPELL_FAILED_PREVENTED_BY_MECHANIC, reason, -1, false);
            } else {
                Spell_C_SpellFailed(cast, spell, SPELL_FAILED_STUNNED, -1, -1, false);
            }

            return false;
        }

        if (spell->m_preventionType == SPELL_PREVENTION_TYPE_SILENCE && (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_SILENCED) && !Spell_C_CancelsSilence(unit, spell, &reason)) {
            if (reason) {
                Spell_C_SpellFailed(cast, spell, SPELL_FAILED_PREVENTED_BY_MECHANIC, reason, -1, false);
            } else {
                Spell_C_SpellFailed(cast, spell, SPELL_FAILED_SILENCED, -1, -1, false);
            }

            return false;
        }

        if (spell->m_preventionType == SPELL_PREVENTION_TYPE_PACIFY && (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_PACIFIED) && !Spell_C_CancelsPacify(unit, spell, &reason)) {
            if (reason) {
                Spell_C_SpellFailed(cast, spell, SPELL_FAILED_PREVENTED_BY_MECHANIC, reason, -1, false);
            } else {
                Spell_C_SpellFailed(cast, spell, SPELL_FAILED_PACIFIED, -1, -1, false);
            }

            return false;
        }

        if ((unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_FLEEING) && !(spell->m_attributesExE & SPELL_ATTR5::SPELL_ATTR5_ALLOW_WHILE_FLEEING) && !(spell->m_attributesExG & SPELL_ATTR7::SPELL_ATTR7_NO_CLIENT_FAIL_WHILE_STUNNED_FLEEING_CONFUSED) && !Spell_C_CancelsFear(unit, spell, &reason)) {
            if (reason) {
                Spell_C_SpellFailed(cast, spell, SPELL_FAILED_PREVENTED_BY_MECHANIC, reason, -1, false);
            } else {
                Spell_C_SpellFailed(cast, spell, SPELL_FAILED_FLEEING, -1, -1, false);
            }

            return false;
        }

        if ((unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_CONFUSED) && !(spell->m_attributesExE & SPELL_ATTR5::SPELL_ATTR5_ALLOW_WHILE_CONFUSED) && !(spell->m_attributesExG & SPELL_ATTR7::SPELL_ATTR7_NO_CLIENT_FAIL_WHILE_STUNNED_FLEEING_CONFUSED) && !Spell_C_CancelsConfuse(unit, spell, &reason)) {
            if (reason) {
                Spell_C_SpellFailed(cast, spell, SPELL_FAILED_PREVENTED_BY_MECHANIC, reason, -1, false);
            } else {
                Spell_C_SpellFailed(cast, spell, SPELL_FAILED_CONFUSED, -1, -1, false);
            }

            return false;
        }
    }

    int32_t auraInterrupt = spell->m_auraInterruptFlags;

    if (((auraInterrupt & SpellRec::AuraInterruptFlags::AURA_REQUIRE_UNSHEATHED) && !unit.State().m_appearance->m_sheatheState) || ((spell->m_attributesEx & (SPELL_ATTR1::SPELL_ATTR1_IS_CHANNELLED | SPELL_ATTR1::SPELL_ATTR1_IS_SELF_CHANNELLED)) && (spell->m_channelInterruptFlags & SpellRec::ChannelInterruptFlags::CHANNEL_REQUIRE_UNSHEATHED) && !unit.State().m_appearance->m_sheatheState)) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_NOT_UNSHEATHED, -1, -1, false);
        return false;
    }

    if (((auraInterrupt & SpellRec::AuraInterruptFlags::AURA_REQUIRE_MOUNTED) && (Units::Mount(unit).m_displayId <= 0 || (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_DISMOUNT_PENDING))) || ((spell->m_attributesEx & (SPELL_ATTR1::SPELL_ATTR1_IS_CHANNELLED | SPELL_ATTR1::SPELL_ATTR1_IS_SELF_CHANNELLED)) && (spell->m_channelInterruptFlags & SpellRec::ChannelInterruptFlags::CHANNEL_REQUIRE_MOUNTED) && !Units::IsMounted(unit))) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_ONLY_MOUNTED, -1, -1, false);
        return false;
    }

    if (!(spell->m_attributes & SPELL_ATTR0::SPELL_ATTR0_ALLOW_WHILE_MOUNTED) && Units::IsMounted(unit) && !Units::MountedCombatAllowed(unit) && !Units::CanAutoDismount(unit)) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_NOT_MOUNTED, -1, -1, false);
        return false;
    }

    if (!(spell->m_attributes & SPELL_ATTR0::SPELL_ATTR0_ALLOW_WHILE_SITTING) && (Units::GetClientStandState(unit) != UNIT_STANDING) && !Units::CanAutoStand(unit)) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_NOT_STANDING, -1, -1, false);
        return false;
    }

    if ((spell->m_attributes & SPELL_ATTR0::SPELL_ATTR0_DAYTIME_ONLY) && !g_clientGameTime.IsDaytime()) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_ONLY_DAYTIME, -1, -1, false);
        return false;
    }

    if ((spell->m_attributes & SPELL_ATTR0::SPELL_ATTR0_NIGHT_ONLY) && g_clientGameTime.IsDaytime()) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_ONLY_NIGHTTIME, -1, -1, false);
        return false;
    }

    auraInterrupt = spell->m_auraInterruptFlags;
    int32_t channeled = spell->m_attributesEx & (SPELL_ATTR1::SPELL_ATTR1_IS_CHANNELLED | SPELL_ATTR1::SPELL_ATTR1_IS_SELF_CHANNELLED);

    if (((auraInterrupt & SpellRec::AuraInterruptFlags::AURA_REQUIRE_SWIMMING) && !(unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_SWIMMING)) || (channeled && (spell->m_channelInterruptFlags & SpellRec::ChannelInterruptFlags::CHANNEL_REQUIRE_SWIMMING) && !(unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_SWIMMING))) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_ONLY_UNDERWATER, -1, -1, false);
        return false;
    }

    if (((auraInterrupt & SpellRec::AuraInterruptFlags::AURA_REQUIRE_NOT_SWIMMING) && (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_SWIMMING)) || (channeled && (spell->m_channelInterruptFlags & SpellRec::ChannelInterruptFlags::CHANNEL_REQUIRE_NOT_SWIMMING) && (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_SWIMMING))) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_ONLY_ABOVEWATER, -1, -1, false);
        return false;
    }

    if ((channeled && (spell->m_channelInterruptFlags & SpellRec::ChannelInterruptFlags::CHANNEL_MOVEMENT_OR_TURN_MASK) && (unit.State().m_movement->m_flags & MOVEMENTFLAG_MOVING_MASK) && !(spell->m_targets & SPELL_TARGET_TYPE::TARGET_FLAG_LOCATION_MASK)) || ((spell->m_interruptFlags & SpellRec::InterruptFlags::INTERRUPT_ON_MOVEMENT) && (unit.State().m_movement->m_flags & MOVEMENTFLAG_MOVING_MASK) && !(spell->m_targets & SPELL_TARGET_TYPE::TARGET_FLAG_LOCATION_MASK) && !(spell->m_attributesExB & SPELL_ATTR2::SPELL_ATTR2_AUTO_REPEAT) && (SpellRec::GetCastTime(spell, unit.Fields().unitFieldPetnumber != 0, 0, 0) || (spell->m_auraInterruptFlags & SpellRec::AuraInterruptFlags::AURA_MOVEMENT_GATE_MASK)))) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_MOVING, -1, -1, false);
        return false;
    }

    if (!Units::CheckShapeshiftRules(unit, spell, &reason) && (reason == 94 || !Units::CanAutoUnshift(unit))) {
        Spell_C_SpellFailed(cast, spell, reason, -1, -1, false);
        return false;
    }

    if (!Units::CheckStealthRules(unit, spell, &reason)) {
        Spell_C_SpellFailed(cast, spell, reason, -1, -1, false);
        return false;
    }

    if ((spell->m_attributes & SPELL_ATTR0::SPELL_ATTR0_NOT_IN_COMBAT_ONLY_PEACEFUL) && (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_IN_COMBAT) && !Units::IgnoresAuraState(unit, spell)) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_AFFECTING_COMBAT, -1, -1, false);
        return false;
    }

    if (spell->m_casterAuraState && !Units::HasAuraState(unit, spell->m_casterAuraState) && !Units::IgnoresAuraState(unit, spell)) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_CASTER_AURASTATE, -1, -1, false);
        return false;
    }

    if (spell->m_excludeCasterAuraState && Units::HasAuraState(unit, spell->m_excludeCasterAuraState) && !Units::IgnoresAuraState(unit, spell)) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_CASTER_AURASTATE, -1, -1, false);
        return false;
    }

    int32_t casterAura = QuestTextParser::Spell_C_SpellGetSpellIDForDifficulty(spell->m_casterAuraSpell);

    if (casterAura && !Units::HasAuraBySpellId(unit, casterAura) && !Units::IgnoresAuraState(unit, spell)) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_CASTER_AURASTATE, -1, -1, false);
        return false;
    }

    int32_t excludeCasterAura = QuestTextParser::Spell_C_SpellGetSpellIDForDifficulty(spell->m_excludeCasterAuraSpell);

    if (excludeCasterAura && Units::HasAuraBySpellId(unit, excludeCasterAura) && !Units::IgnoresAuraState(unit, spell)) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_CASTER_AURASTATE, -1, -1, false);
        return false;
    }

    if (spell->m_minFactionID && GetRepListRepValue(spell->m_minFactionID) < CGReputationInfo::m_reactionThresholds[spell->m_minReputation]) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_REPUTATION, -1, -1, false);
        return false;
    }

    if (spell->m_requiredAreasID > 0) {
        AreaTableRec* area = CGGameUI::GetCurrentSubzoneRec();

        if (!area) {
            Spell_C_SpellFailed(cast, spell, SPELL_FAILED_INCORRECT_AREA, -1, -1, false);
            return false;
        }

        int32_t group = spell->m_requiredAreasID;
        int32_t checked;

        if (!Units::IsAreaInAreaGroup(area->m_ID, group, &checked)) {
            if (checked == 1) {
                AreaGroupRec* groupRec = g_areaGroupDB.GetRecord(group);

                if (groupRec) {
                    Spell_C_SpellFailed(cast, spell, SPELL_FAILED_REQUIRES_AREA, groupRec->m_areaID[0], -1, false);
                    return false;
                }
            }

            Spell_C_SpellFailed(cast, spell, SPELL_FAILED_INCORRECT_AREA, -1, -1, false);
            return false;
        }
    }

    if (spell->m_attributes & (SPELL_ATTR0::SPELL_ATTR0_ONLY_INDOORS | SPELL_ATTR0::SPELL_ATTR0_ONLY_OUTDOORS)) {
        if (Units::IsOutdoors(unit)) {
            if (spell->m_attributes & SPELL_ATTR0::SPELL_ATTR0_ONLY_INDOORS) {
                Spell_C_SpellFailed(cast, spell, SPELL_FAILED_ONLY_INDOORS, -1, -1, false);
                return false;
            }
        } else if (spell->m_attributes & SPELL_ATTR0::SPELL_ATTR0_ONLY_OUTDOORS) {
            Spell_C_SpellFailed(cast, spell, SpellRec::HasAura(spell, SPELL_AURA_MOUNTED) ? SPELL_FAILED_NO_MOUNTS_ALLOWED : SPELL_FAILED_ONLY_OUTDOORS, -1, -1, false);
            return false;
        }
    }

    if ((spell->m_attributesExD & SPELL_ATTR4::SPELL_ATTR4_ONLY_FLYING_AREAS) && !Units::IsInFlyableZone(unit, !(spell->m_attributesExG & SPELL_ATTR7::SPELL_ATTR7_IGNORES_COLD_WEATHER_FLYING_REQUIREMENT))) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_NOT_HERE, -1, -1, false);
        return false;
    }

    int32_t mapId = CGGameUI::m_iCurrentMapID;
    MapRec* current;

    if ((spell->m_attributesExC & SPELL_ATTR3::SPELL_ATTR3_ONLY_BATTLEGROUNDS)
        && (current = g_mapDB.GetRecord(mapId)) != nullptr
        && current->m_instanceType != MAP_INSTANCE_TYPE::MAP_INSTANCE_TYPE_PVP_BATTLEFIELD) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_ONLY_BATTLEGROUNDS, -1, -1, false);
        return false;
    }

    if ((spell->m_attributesExF & SPELL_ATTR6::SPELL_ATTR6_NOT_IN_RAID_INSTANCES)
        && (current = g_mapDB.GetRecord(mapId)) != nullptr
        && current->m_instanceType == MAP_INSTANCE_TYPE::MAP_INSTANCE_TYPE_RAID_DUNGEON) {
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_NOT_IN_RAID_INSTANCE, -1, -1, false);
        return false;
    }

    if ((spell->m_attributesExB & SPELL_ATTR2::SPELL_ATTR2_NO_ACTIVE_PETS) && (unit->m_obj->m_type & TYPE_PLAYER) && (Units::GetActivePlayerFieldBytes0(unit) & CGPlayerLocalData::LOCAL_FLAG_ACTIVE_PET)) {
        Spell_C_PetTameFailure(PET_TAME_FAILURE::PET_TAME_TOO_MANY);
        Spell_C_SpellFailed(cast, spell, SPELL_FAILED_DONT_REPORT, -1, -1, false);
        return false;
    }

    return true;
}

bool Units::CheckShapeshiftRules(Unit unit, const SpellRec* spell, int32_t* reason) {
    int32_t form = unit.State().m_appearance->m_shapeshiftSuppressed ? 0 : unit.Fields().shapeshiftForm;

    if (SpellRec::NotUsableInShapeshiftForm(spell, form - 1)) {
        if (!Units::AffectedByAura(unit, SPELL_AURA_MOD_IGNORE_SHAPESHIFT, spell)) {
            *reason = 68;
            return false;
        }

        return true;
    }

    form = unit.State().m_appearance->m_shapeshiftSuppressed ? 0 : unit.Fields().shapeshiftForm;

    if (SpellRec::UsableInShapeshift(spell, form - 1)) {
        return true;
    }

    if (Units::IsShapeShifted(unit)) {
        if (spell->m_attributes & SPELL_ATTR0::SPELL_ATTR0_NOT_SHAPESHIFTED) {
            if (!Units::AffectedByAura(unit, SPELL_AURA_MOD_IGNORE_SHAPESHIFT, spell)) {
                *reason = 68;
                return false;
            }

            return true;
        }

        form = unit.State().m_appearance->m_shapeshiftSuppressed ? 0 : unit.Fields().shapeshiftForm;
        SpellShapeshiftFormRec* shapeshift = g_spellShapeshiftFormDB.GetRecord(form);

        if (shapeshift && (shapeshift->m_flags & SPELL_SHAPESHIFT_FORM_FLAG_RESTRICT_SPELLS_TO_FORM)) {
            if (!Units::AffectedByAura(unit, SPELL_AURA_MOD_IGNORE_SHAPESHIFT, spell)) {
                *reason = 68;
                return false;
            }

            return true;
        }
    } else if (spell->m_attributesExB & SPELL_ATTR2::SPELL_ATTR2_ALLOW_WHILE_NOT_SHAPESHIFTED_CASTER_FORM) {
        return true;
    }

    if ((spell->m_shapeshiftMask[0] || spell->m_shapeshiftMask[1]) && !Units::AffectedByAura(unit, SPELL_AURA_MOD_IGNORE_SHAPESHIFT, spell)) {
        *reason = 94;
        return false;
    }

    return true;
}

void Units::CancelShapeshift(Unit unit) {
    if (unit->m_obj->m_guid != ClntObjMgrGetActivePlayer() || unit.State().m_appearance->m_shapeshiftSuppressed) {
        return;
    }

    if (!unit.Fields().shapeshiftForm) {
        return;
    }

    SpellRec spell;

    for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
        AuraData* aura = Units::GetAura(unit, i);

        if (!(aura->m_flags & AURA_FLAG_CANCELABLE) || !g_spellDB.GetRecord(Units::GetAura(unit, i)->m_spellId, &spell)) {
            continue;
        }

        for (uint32_t j = 0; j < NUM_SPELL_EFFECTS; j++) {
            if (spell.m_effectAura[j] == SPELL_AURA_MOD_SHAPESHIFT && spell.m_effectMiscValue[j] == static_cast<int32_t>(Units::GetShapeshiftForm(unit))) {
                Spell_C_CancelAura(&spell, unit, -1);
            }
        }
    }
}

BOOL Packet_SMSG_PRE_RESURRECT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    SmartGUID guid;
    *msg >> guid;
    CMissile::ClearInFlightMissilesWithTarget(guid);
    return TRUE;
}

BOOL Packet_SMSG_CANCEL_AUTO_REPEAT(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    STORM_ASSERT(msgId == SMSG_CANCEL_AUTO_REPEAT);

    SmartGUID guid;
    *msg >> guid;
    Unit unit = Unit::Find(guid);

    if (unit) {
        if (Units::IsActivePlayer(unit)) {
            Spell_C_CancelAutoRepeat(false);
        }

        unit.State().m_animation.m_animFlags &= ~UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING_AUTO_REPEAT;
        Units::CancelRangedMode(unit);
    }

    return TRUE;
}

int32_t Units::GetAbilitySkillLine(Unit unit, int32_t spellId) {
    SkillLineAbilityRec* ability = Units::LookupAbility(unit, spellId);
    return ability ? ability->m_skillLine : 0;
}

bool Units::CheckSelfResurrect(Unit unit) {
    Player player = ClntObjMgrGetActivePlayerObj();

    if (!player || !Units::HasAuraEffect(unit, SPELL_AURA_PREVENT_RESURRECTION)) {
        return true;
    }

    SpellRec spell;

    if (g_spellDB.GetRecord(player.PlayerData().m_playerSelfResSpell, &spell) && (spell.m_attributesExG & SPELL_ATTR7::SPELL_ATTR7_BYPASS_NO_RESURRECT_AURA)) {
        return true;
    }

    for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
        if (!g_spellDB.GetRecord(unit.State().m_auras->m_data[i].m_spellId, &spell)) {
            continue;
        }

        for (uint32_t effect = 0; effect < NUM_SPELL_EFFECTS; effect++) {
            if (spell.m_effectAura[effect] == SPELL_AURA_PREVENT_RESURRECTION) {
                char buffer[1024];
                GetCustomSpellFailedString(buffer, sizeof(buffer), spell.m_effectMiscValue[effect]);
                return false;
            }
        }
    }

    return true;
}

void Units::CheckApplyPeriodicClientTriggers(Unit unit) {
    SpellRec spell;

    for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
        if (!g_spellDB.GetRecord(unit.State().m_auras->m_data[i].m_spellId, &spell)) {
            continue;
        }

        for (uint32_t effect = 0; effect < NUM_SPELL_EFFECTS; effect++) {
            if (spell.m_effectAura[effect] == SPELL_AURA_PERIODIC_TRIGGER_SPELL_FROM_CLIENT) {
                int32_t period = spell.m_effectAuraPeriod[effect];
                Spell_C_ModifySpellValue(&spell, period, SPELLMOD_ACTIVATION_TIME);
                Spell_C_AddPeriodicClientTrigger(unit->m_obj->m_guid, spell.m_ID, spell.m_effectTriggerSpell[effect], period);
            }
        }
    }
}

BOOL Units::HasAuraState(Unit unit, int32_t state) {
    return (unit.Fields().unitFieldAurastate & (1 << (state - 1))) != 0;
}

int32_t Units::GetSpellCostModifier(Unit unit, int32_t schoolMask) {
    int32_t result = 0;
    bool found = false;

    for (uint32_t i = 0; i < sizeof(unit.Fields().unitFieldPowerCostModifier) / sizeof(unit.Fields().unitFieldPowerCostModifier[0]); i++) {
        if (((1 << i) & schoolMask) && (!found || unit.Fields().unitFieldPowerCostModifier[i] < result)) {
            result = unit.Fields().unitFieldPowerCostModifier[i];
            found = true;
        }
    }

    return result;
}

float Units::GetSpellCostMultiplier(Unit unit, int32_t schoolMask) {
    float result = 0.0f;
    bool found = false;

    for (uint32_t i = 0; i < sizeof(unit.Fields().unitFieldPowerCostMultiplier) / sizeof(unit.Fields().unitFieldPowerCostMultiplier[0]); i++) {
        if (((1 << i) & schoolMask) && (!found || result > unit.Fields().unitFieldPowerCostMultiplier[i])) {
            result = unit.Fields().unitFieldPowerCostMultiplier[i];
            found = true;
        }
    }

    return result + 1.0f;
}
