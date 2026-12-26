#include "game/entities/units/UnitInteraction.h"
#include <cstdint>
#include <new>
#include <windows.h>
#include "engine/base/CDataStore.h"
#include "engine/console/ConsoleVar.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/math/C3Vector.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/CImVector.h"
#include "engine/math/geometry/CAaBox.h"
#include "engine/storm/storm.h"
#include "game/data/cache/CreatureStats.h"
#include "game/data/cache/CreatureStats_C.h"
#include "game/data/db/DBClient.h"
#include "game/data/records/SpellMechanicRec.h"
#include "game/data/records/SpellRec.h"
#include "game/data/records/SpellShapeshiftFormRec.h"
#include "game/entities/effects/Effect_C.h"
#include "game/entities/game-objects/GameObjects.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerCombat.h"
#include "game/entities/players/PlayerLoot.h"
#include "game/entities/players/PlayerQuests.h"
#include "game/entities/players/PlayerSpells.h"
#include "game/entities/players/PlayerStance.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/players/PlayerTalk.h"
#include "game/entities/players/PlayerTravel.h"
#include "game/entities/players/Players.h"
#include "game/entities/units/UnitTracking.h"
#include "game/entities/units/AuraData.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAnimation.h"
#include "game/entities/units/UnitAuras.h"
#include "game/entities/units/UnitBehaviour.h"
#include "game/entities/units/UnitFight.h"
#include "game/entities/units/UnitFrame.h"
#include "game/entities/units/UnitMotion.h"
#include "game/entities/units/UnitMount.h"
#include "game/entities/units/UnitMoves.h"
#include "game/entities/units/UnitReactions.h"
#include "game/entities/units/UnitSound.h"
#include "game/entities/units/UnitSpellRules.h"
#include "game/entities/units/UnitState.h"
#include "game/entities/units/Units.h"
#include "game/entities/vehicles/UnitVehicles.h"
#include "game/entities/vehicles/Vehicle_C.h"
#include "game/network/Types.h"
#include "game/sound/SoundInterface2.h"
#include "game/spells/SpellEnums.h"
#include "game/spells/Spell_C.h"
#include "game/ui/abilities/SpellBookFrame.h"
#include "game/ui/action-bars/PetInfo.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/Types.h"
#include "game/ui/group/PartyFrame.h"
#include "game/ui/group/RaidInfo.h"
#include "game/ui/input/Cursor.h"
#include "game/ui/map/MinimapFrame.h"
#include "game/world/World.h"
#include "game/world/shadows/ProjectTex.h"
#include "game/world/time/FrameTime.h"

void UnitBase::RefreshInteractIcon(CGObject_C& object) {
    Unit unit = Unit::Of(object);

    Player player = ClntObjMgrGetActivePlayerObj();

    if (!player) {
        return;
    }

    if (Units::UnitReaction(unit, player) < UNIT_REACTION_NEUTRAL) {
        unit->m_questStatus = QUEST_GIVER_STATUS::QUEST_GIVER_NONE;
        unit->m_interactIconType = CGObject_C::INTERACT_ICON_NONE;
        unit->RemoveInteractIcon();
        return;
    }

    if (unit->IsQuestGiver()) {
        Players::UpdateQuestStatus(player, unit.Object());
    } else {
        unit->m_questStatus = QUEST_GIVER_STATUS::QUEST_GIVER_NONE;
    }

    if (unit.Fields().unitNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_FLIGHT_MASTER) {
        Players::UpdateTaxiStatus(player, unit);
    } else {
        unit->m_interactIconType = CGObject_C::INTERACT_ICON_NONE;
    }

    if (!unit->IsQuestGiver() && !(unit.Fields().unitNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_FLIGHT_MASTER)) {
        unit->RemoveInteractIcon();
    }
}

void Units::ClearLockedTarget(Unit unit) {
    if (unit->m_obj->m_guid != CGGameUI::m_lockedTarget) {
        return;
    }

    Player player = ClntObjMgrGetActivePlayerObj();

    if (player && player.State().m_fight.m_combat.m_attacking.m_guid) {
        Players::SetCombatMode(player);
    }

    Spell_C_CancelAutoRepeat(true);

    if (!(unit.Fields().unitDynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_DEAD)) {
        CGGameUI::Target(WOWGUID{ 0 });
        return;
    }

    WOWGUID guid = unit->m_obj->m_guid;

    if (!CGGameUI::IsRaidMemberOrPet(guid)) {
        CGGameUI::Target(WOWGUID{ 0 });
    }
}

BOOL UnitBase::CanHighlight(const CGObject_C& object) {
    Unit unit = Unit::Of(object);

    CGUnitData* data = &unit.Fields();

    if (data->unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_UNINTERACTIBLE) {
        if (data->unitFieldCreatedby != ClntObjMgrGetActivePlayer()) {
            return FALSE;
        }

        if (unit->m_obj->m_guid != CGPetInfo::GetPet(0)) {
            return FALSE;
        }
    }

    return TRUE;
}

int32_t UnitBase::GetSelectionHighlightColor(const CGObject_C& object, CImVector* color) {
    Unit unit = Unit::Of(object);

    if (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_ATTACK_TARGET_HIGHLIGHT) {
        *color = *reinterpret_cast<const CImVector*>(Units::s_attackTargetColor);
    } else {
        WOWGUID guid = unit->m_obj->m_guid;
        CGGameUI::GetSelectionHighlightColor(guid, color, 1);
    }

    return 1;
}

uint64_t Units::GetComboPointTarget(Unit unit) {
    if (Units::IsActivePlayer(unit)) {
        return Player::From(unit).State().m_looting.m_lootTarget.m_guid;
    }

    return 0;
}

bool Units::CanAutoStand(Unit unit) {
    return Units::IsActivePlayer(unit) && g_autoStandCVar->m_intValue;
}

bool Units::CanAutoInteract(Unit unit) {
    return unit.Fields().unitFieldHealth > 0 && unit->m_obj->m_guid == Units::s_activeMover && g_cvAutoInteract->m_intValue;
}

BOOL Units::IsLowPrioritySelection(Unit unit, uint32_t time) {
    if (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_UNINTERACTIBLE) {
        return TRUE;
    }

    if (unit->m_obj->m_type != HEIR_TYPE_UNIT || unit.Fields().unitFieldHealth > 0) {
        return FALSE;
    }

    if (Units::CanBeLooted(unit, time) && Players::CanLoot(ClntObjMgrGetActivePlayerObj(), unit.Object())) {
        return FALSE;
    }

    if ((unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_SKINNABLE) && CGSpellBook::GetSkinningSpell(unit.Object())) {
        return FALSE;
    }

    return TRUE;
}

int32_t Units::GetCursorOverride(Unit unit, int32_t unable) {
    int32_t mode = unit->GetQuestGiverCursor(unable);

    if (mode) {
        return mode;
    }

    const CreatureStats_C* stats = unit.State().m_stats;

    if (!stats || !stats->m_iconName || !*stats->m_iconName) {
        return NO_CURSOR;
    }

    char name[40];

    if (unable) {
        SStrPrintf(name, sizeof(name), "Unable%s", stats->m_iconName);
    } else {
        SStrCopy(name, stats->m_iconName, sizeof(name));
    }

    mode = CursorGetModeFromName(name);
    return mode ? mode : NUM_CURSOR_MODES;
}

bool Units::CanAutoUnshift(Unit unit) {
    if (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_ON_TAXI) {
        return false;
    }

    if (unit->m_obj->m_guid != ClntObjMgrGetActivePlayer() || !g_autoUnshiftCVar->m_intValue) {
        return false;
    }

    if ((unit.State().m_movement->m_flags & MOVEMENTFLAG_FLYING) && !g_autoDismountFlyingCVar->m_intValue) {
        return false;
    }

    SpellShapeshiftFormRec* form = g_spellShapeshiftFormDB.GetRecord(Units::GetShapeshiftForm(unit));
    return !form || !(form->m_flags & SPELL_SHAPESHIFT_FORM_FLAG_NO_AUTO_UNSHIFT);
}

bool Units::CanBeSpellClickedByLocalPlayer(Unit unit, Player player) {
    if (!(unit->m_obj->m_type & TYPE_PLAYER)) {
        return false;
    }

    if (!unit.State().m_vehicle || !unit.State().m_vehicle->m_vehicleRec || !unit.State().m_vehicle->m_freeSeatMask) {
        return false;
    }

    if (player->GetTransportGUID() == unit->m_obj->m_guid.m_guid) {
        return false;
    }

    WOWGUID guid = unit->m_obj->m_guid;

    if (CGPartyInfo::IsPlayerOrPetInParty(guid)) {
        return true;
    }

    WOWGUID raidGuid = unit->m_obj->m_guid;
    return CGRaidInfo::IsPlayerOrPetInRaid(raidGuid) != 0;
}

bool Units::CanInteractNow(Unit unit, Unit other) {
    CGUnitData* data = &unit.Fields();

    if ((data->unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_ON_TAXI) || data->unitFieldCharmedby || data->unitFieldHealth <= 0) {
        return false;
    }

    if (Units::IsShapeShifted(unit)) {
        SpellShapeshiftFormRec* form = g_spellShapeshiftFormDB.GetRecord(Units::GetShapeshiftForm(unit));

        if (!(form && (form->m_flags & SPELL_SHAPESHIFT_FORM_FLAG_CAN_INTERACT)) && !Units::CanAutoUnshift(unit)) {
            return false;
        }
    }

    CGUnitData* target = &other.Fields();

    if (target->unitFieldHealth <= 0 && !Units::CanInteractWhileDead(other)) {
        return false;
    }

    if (target->unitFieldCharmedby && !(other.State().m_vehicle && other.State().m_vehicle->m_vehicleRec)) {
        return false;
    }

    const CreatureStats_C* stats = other.State().m_stats;

    if (Units::IsInCombat(other) && !(stats && (stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_ALLOW_INTERACTION_WHILE_IN_COMBAT)) && !(unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_ALLOW_ENEMY_INTERACTION)) {
        return false;
    }

    if ((target->unitNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_SPELL_CLICK) && !Units::IsInPartyOrRaid(other)) {
        return false;
    }

    return Players::CanInteract(Player::From(unit), other);
}

void UnitBase::OnRightClick(CGObject_C& object) {
    Unit unit = Unit::Of(object);

    Player player = ClntObjMgrGetActivePlayerObj();

    if (!player || (player.Fields().unitFieldHealth <= 0 && !Players::GetPossessedUnit(player))) {
        return;
    }

    if (!(player.State().m_combatMode.m_combatModeFlags & COMBAT_MODE_FLAGS::COMBAT_MODE_FAR_SIGHT) || player->GetTransportGUID() == Players::GetFarSightGuid(player)) {
        bool vehicleAllows = Players::VehicleAllowsInteraction(player);

        if (vehicleAllows) {
            CGUnitData* data = &unit.Fields();

            if (data->unitFieldHealth <= 0 && !(data->unitDynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_DEAD) && Units::IsActiveMover(player)) {
                if (Units::CanBeLooted(unit, FrameTime::s_curTimeMs)) {
                    if ((Units::GetClientStandState(player) != UNIT_STANDING)) {
                        if (!Units::CanAutoStand(player)) {
                            CGGameUI::DisplayError(ERR_LOOT_NOTSTANDING);
                            return;
                        }

                        Players::ChangeStandState(player, UNIT_STANDING);
                    }

                    Players::SetAutoLoot(player, CGGameUI::IsAutoLooting());
                    Players::LootUnit(player, unit, Units::CanAutoInteract(player));
                    return;
                }

                if (!(data->unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_SKINNABLE) || !CGSpellBook::GetSkinningSpell(unit.Object())) {
                    return;
                }

                if (unit->m_obj->m_type & TYPE_PLAYER) {
                    if (!Units::CanAssist(player, unit, false)) {
                        Players::HandleSkinning(player, unit.Object(), Units::CanAutoInteract(player), true);
                    }

                    return;
                }

                STORM_ASSERT(g_spellDB.RecordExists(CGSpellBook::GetSkinningSpell(unit.Object())));

                SpellRec spell;
                int32_t minPoints = 0;
                int32_t maxPoints;
                g_spellDB.GetRecord(CGSpellBook::GetSkinningSpell(unit.Object()), &spell);

                for (uint32_t i = 0; i < NUM_SPELL_EFFECTS; i++) {
                    if (spell.m_effect[i] == SPELL_EFFECT_SKINNING) {
                        Spell_C_GetMinMaxPoints(&spell, i, &minPoints, &maxPoints, 0, 0, 0, 0);
                        break;
                    }
                }

                int32_t level = static_cast<int32_t>(unit.Fields().unitFieldLevel);
                int32_t required;

                if (level <= 10) {
                    required = 1;
                } else if (level < 20) {
                    required = (level * 5 - 50) * 2;
                } else {
                    required = level * 5;
                }

                if (minPoints < required) {
                    CGGameUI::DisplayError(ERR_USE_LOCKED_WITH_SPELL_KNOWN_SI, spell.m_name_lang, required);
                    return;
                }

                Players::HandleSkinning(player, unit.Object(), Units::CanAutoInteract(player), true);
                return;
            }

            if (Players::CanInteract(player, unit)) {
                Players::HandleOnRightClick(player, unit, Units::CanAutoInteract(player));
                return;
            }
        }

        WOWGUID target = unit->m_obj->m_guid;

        if (!Units::CanAttackNow(player, unit) || !Units::VerifyAttackIconPressed(player, &target, 1, 0, false, true)) {
            if (vehicleAllows) {
                Units::HandleNPCFeedback(unit);
            }

            return;
        }

        target = unit->m_obj->m_guid;
        Players::CombatModeEnter(player, target, 0, Units::CanAutoInteract(player));
        Unit mover = Unit::Find(Units::s_activeMover);

        if (mover && mover->m_obj->m_guid == player->m_obj->m_guid && !Units::IsInVehicle(mover)) {
            Units::CTMAttackUnit(mover, unit);
        }
    }

    Unit possessed = Players::GetPossessedUnit(player);

    if (unit.Fields().unitFieldHealth > 0 && possessed && Units::CanAttackNow(possessed, unit)) {
        CGPetInfo::PetAttackTarget(unit->m_obj->m_guid, 1);
    }
}

BOOL Units::IsControllable(Unit unit) {
    uint32_t flags = unit.Fields().unitFieldFlags;
    return !(flags & UNIT_FLAGS::UNIT_FLAG_STUNNED) && !(flags & UNIT_FLAGS::UNIT_FLAG_FLEEING) && !(flags & UNIT_FLAGS::UNIT_FLAG_CONFUSED);
}

BOOL Units::UnitCanGossip(Unit unit) {
    return unit->IsQuestGiver() && unit->m_questStatus >= QUEST_GIVER_STATUS::QUEST_GIVER_UNKNOWN_2;
}

BOOL UnitBase::CanBeTargetted(const CGObject_C& object) {
    Unit unit = Unit::Of(object);

    return unit->CanHighlight();
}

BOOL UnitBase::IsHighlightSuppressed(const CGObject_C& object) {
    Unit unit = Unit::Of(object);

    return (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_HIGHLIGHT_SUPPRESSED) != 0;
}

bool Units::IsForceGossip(Unit unit) {
    if (unit.State().m_stats) {
        return (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_FORCE_GOSSIP) != 0;
    }

    return false;
}

bool Units::CanInteractWhileDead(Unit unit) {
    return unit.State().m_stats && (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_INTERACT_WHILE_DEAD);
}

uint32_t Units::GetSkinningType(Unit unit) {
    if (!unit.State().m_stats) {
        return SKINNING_TYPE_LEATHER;
    }

    if (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_SKIN_WITH_HERBALISM) {
        return SKINNING_TYPE_HERB;
    }

    if (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_SKIN_WITH_MINING) {
        return SKINNING_TYPE_ROCK;
    }

    if (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_SKIN_WITH_ENGINEERING) {
        return SKINNING_TYPE_BOLTS;
    }

    return SKINNING_TYPE_LEATHER;
}

void Units::GetCursorFile(Unit unit, int32_t unable, char* buffer, uint32_t size) {
    STORM_ASSERT(unit.State().m_stats);

    if (unable) {
        SStrPrintf(buffer, size, "Interface\\Cursor\\Unable%s.blp", unit.State().m_stats->m_iconName);
    } else {
        SStrPrintf(buffer, size, "Interface\\Cursor\\%s.blp", unit.State().m_stats->m_iconName);
    }
}

uint64_t Units::GetLooter(Unit unit) {
    return unit.State().m_loot.m_looter.m_guid;
}

uint64_t Units::GetMasterLooter(Unit unit) {
    return unit.State().m_loot.m_masterLooter.m_guid;
}

bool Units::DoNotLogDeath(Unit unit) {
    if (unit->m_obj->m_type & TYPE_PLAYER) {
        return false;
    }

    if (unit.State().m_stats) {
        return (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_NO_DEATH_MESSAGE) != 0;
    }

    return true;
}

BOOL UnitBase::IsQuestGiver(const CGObject_C& object) {
    Unit unit = Unit::Of(object);

    return (unit.Fields().unitNpcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_QUEST_GIVER) != 0;
}

void UnitBase::UpdateInteractIcon(CGObject_C& object) {
    Unit unit = Unit::Of(object);

    if (unit.Fields().unitFieldHealth > 0 || Units::CanInteractWhileDead(unit)) {
        ObjectBase::UpdateInteractIcon(object);
    }
}

void UnitBase::UpdateInteractIconAttach(CGObject_C& object) {
    Unit unit = Unit::Of(object);

    if (!unit->m_interactIcon || !unit->m_worldModel || !unit->m_worldModel->IsLoaded(0, 0)) {
        return;
    }

    if (unit->m_interactIcon->m_attachParent) {
        unit->m_interactIcon->DetachFromParent();
    }

    uint32_t attachment;

    if (Units::Mount(unit).m_model && unit->m_worldModel->HasAttachment(MODEL_ATTACHMENT_ID::ATTACH_PLAYERNAMEMOUNTED)) {
        attachment = MODEL_ATTACHMENT_ID::ATTACH_PLAYERNAMEMOUNTED;
    } else {
        if (!unit->m_worldModel->HasAttachment(MODEL_ATTACHMENT_ID::ATTACH_PLAYERNAME)) {
            return;
        }

        attachment = MODEL_ATTACHMENT_ID::ATTACH_PLAYERNAME;
    }

    unit->m_interactIcon->AttachToParent(unit->m_worldModel, attachment, nullptr, 0);
    unit->UpdateInteractIconScale();
    unit->ObjectNameVisibilityChanged();
}

void UnitBase::UpdateInteractIconScale(CGObject_C& object) {
    Unit unit = Unit::Of(object);

    if (!Units::Mount(unit).m_model || Units::Mount(unit).m_model->IsLoaded(0, 0)) {
        ObjectBase::UpdateInteractIconScale(object);
    }
}

BOOL Units::CanBeLooted(Unit unit, uint32_t time) {
    CGUnitData* other = &unit.Fields();
    return other->unitFieldHealth <= 0 && (!unit.State().m_loot.m_lootableTime || static_cast<int32_t>(time - unit.State().m_loot.m_lootableTime) >= 0) && (other->unitDynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_LOOTABLE);
}

BOOL Units::MaybeDeferTeleport(const WOWGUID* transport) {
    return *transport && !ClntObjMgrObjectPtr(*transport, TYPE_OBJECT, __FILE__, __LINE__);
}

BOOL Units::IsLooting(Unit unit) {
    if (Units::IsActivePlayer(unit)) {
        const WOWGUID& target = Player::From(unit).State().m_looting.m_lootTarget;
        return static_cast<bool>(target);
    }

    return (unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_LOOTING) != 0;
}

bool Units::ShouldKneelForLoot(Unit unit) {
    if (unit->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return !(unit.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_DONT_PLAY_LOOT_ANIM);
    }

    const WOWGUID& lootTarget = Player::From(unit).State().m_looting.m_lootTarget;
    CGObject_C* target = ClntObjMgrObjectPtr(lootTarget, TYPE_OBJECT, __FILE__, __LINE__);

    if (!target) {
        return false;
    }

    if ((target->m_obj->m_type & TYPE_GAMEOBJECT) && GameObject::From(target).Fields().m_typeID == TYPE_FISHINGNODE) {
        return false;
    }

    if ((target->m_obj->m_type & TYPE_UNIT) && Unit::From(target).Fields().unitFieldHealth > 0) {
        return false;
    }

    return !(target->m_obj->m_type & TYPE_ITEM);
}

void Units::HandleNPCFeedback(Unit unit) {
    if (unit->m_obj->m_type & TYPE_PLAYER) {
        return;
    }

    if ((unit.State().m_sound && SI2::IsPlaying(&unit.State().m_sound->m_npcInteract)) || Units::IsDeadOrAttachmentDying(unit) || Units::GetClientStandState(unit) == UNIT_SLEEPING) {
        return;
    }

    Unit mover = Unit::Find(Units::s_activeMover);

    if (!mover || !Units::IsNotHostileTo(unit, mover) || !Units::IsNotHostileTo(mover, unit)) {
        return;
    }

    Player player = ClntObjMgrGetActivePlayerObj();

    if (!player || Units::IsDeadOrGhost(player)) {
        return;
    }

    if (unit->m_obj->m_guid != Units::s_lastNPCSoundGUID) {
        Units::s_lastNPCSoundCount = 0;
    }

    Units::s_lastNPCSoundGUID = unit->m_obj->m_guid;

    int32_t soundKitId;
    int32_t fileIndex;
    int32_t count = Units::GetNewNPCSoundCount(unit, Units::s_lastNPCSoundCount, &soundKitId, &fileIndex);

    if (count == -1) {
        return;
    }

    C3Vector position = unit->GetPosition();
    SE2SoundKitProperties properties;
    properties.ResetToDefaults();
    properties.m_fileIndex = fileIndex;
    UnitSound& sound = Units::MakeSound(unit);
    SI2::PlaySoundKit(soundKitId, &position, &sound.m_npcInteract, &properties, 0, nullptr, 1, 0);

    if (SI2::IsPlaying(&sound.m_npcInteract)) {
        Units::s_lastNPCSoundCount = count;
    }

    Units::ReleaseSoundIfSilent(unit);
}

int32_t Units::VerifyAttackIconPressed(Unit unit, WOWGUID* target, BOOL useGiven, int32_t checkRange, bool autoTarget, bool showErrors) {
    if (Units::IsDeadOrGhost(unit)) {
        Player player;

        if (unit->m_obj->m_guid != ClntObjMgrGetActivePlayer() || !(player = ClntObjMgrGetActivePlayerObj()) || !Players::GetPossessedUnit(player)) {
            if (showErrors) {
                CGGameUI::DisplayError(ERR_ATTACK_DEAD);
            }

            return 0;
        }
    } else {
        if ((unit->m_obj->m_type & TYPE_PLAYER) && (Player::From(unit).PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_DISABLE_ATTACKS)) {
            if (showErrors) {
                CGGameUI::DisplayError(ERR_CLIENT_LOCKED_OUT);
            }

            return 0;
        }

        int32_t mechanic;

        if (unit.Fields().unitFieldCharmedby && unit.Fields().unitFieldCharmedby != ClntObjMgrGetActivePlayer()) {
            Spell_C_CancelsCharm(unit, nullptr, &mechanic);

            if (!showErrors) {
                return 0;
            }

            if (!mechanic) {
                CGGameUI::DisplayError(ERR_ATTACK_CHARMED);
                return 0;
            }
        } else {
            uint32_t flags = unit.Fields().unitFieldFlags;

            if (flags & UNIT_FLAGS::UNIT_FLAG_STUNNED) {
                Spell_C_CancelsStun(unit, nullptr, &mechanic);

                if (!showErrors) {
                    return 0;
                }

                if (!mechanic) {
                    CGGameUI::DisplayError(ERR_ATTACK_STUNNED);
                    return 0;
                }
            } else if (flags & UNIT_FLAGS::UNIT_FLAG_PACIFIED) {
                Spell_C_CancelsPacify(unit, nullptr, &mechanic);

                if (!showErrors) {
                    return 0;
                }

                if (!mechanic) {
                    CGGameUI::DisplayError(ERR_ATTACK_PACIFIED);
                    return 0;
                }
            } else if (flags & UNIT_FLAGS::UNIT_FLAG_FLEEING) {
                Spell_C_CancelsFear(unit, nullptr, &mechanic);

                if (!showErrors) {
                    return 0;
                }

                if (!mechanic) {
                    CGGameUI::DisplayError(ERR_ATTACK_FLEEING);
                    return 0;
                }
            } else if (flags & UNIT_FLAGS::UNIT_FLAG_CONFUSED) {
                Spell_C_CancelsConfuse(unit, nullptr, &mechanic);

                if (!showErrors) {
                    return 0;
                }

                if (!mechanic) {
                    CGGameUI::DisplayError(ERR_ATTACK_CONFUSED);
                    return 0;
                }
            } else {
                mechanic = -1;
            }
        }

        if (mechanic != -1) {
            SpellMechanicRec* mechanicRec = g_spellMechanicDB.GetRecord(mechanic);
            CGGameUI::DisplayError(ERR_ATTACK_PREVENTED_BY_MECHANIC_S, mechanicRec ? mechanicRec->m_stateName : "UNKNOWN");
            return 0;
        }

        if (unit.Fields().unitChannelSpell) {
            SpellRec spell;

            if (g_spellDB.GetRecord(unit.Fields().unitChannelSpell, &spell)) {
                if ((spell.m_attributesEx & SPELL_ATTR1::SPELL_ATTR1_IS_PICKPOCKET) && showErrors) {
                    CGGameUI::DisplayError(ERR_ATTACK_CHANNEL);
                }

                return 0;
            }
        }

        if (Units::IsMounted(unit) && !Units::MountedCombatAllowed(unit) && !Units::CanAutoDismount(unit)) {
            if (showErrors) {
                CGGameUI::DisplayError(ERR_ATTACK_MOUNTED);
            }

            return 0;
        }
    }

    if (!useGiven) {
        bool haveTarget = true;

        if (!*target) {
            *target = CGGameUI::m_lockedTarget;
            haveTarget = static_cast<bool>(*target);
        }

        if (haveTarget) {
            Unit other = Unit::Find(*target);

            if (other && Units::IsFriendly(unit, other)) {
                *target = WOWGUID();
            } else if (*target) {
                CGGameUI::Target(*target);
                *target = CGGameUI::m_lockedTarget;
                goto checkTarget;
            }
        }

        if (autoTarget) {
            TargetNearestEnemy(0, UNIT_TARGET_ENEMY);
        }

        *target = CGGameUI::m_lockedTarget;
    }

checkTarget:
    if (!*target) {
        if (showErrors) {
            CGGameUI::DisplayError(ERR_NO_ATTACK_TARGET);
        }

        return 0;
    }

    if (Units::IsActivePlayer(unit)) {
        CGGameUI::Target(*target);
    }

    Unit other = Unit::Find(*target);

    if (!other) {
        return 0;
    }

    if (Units::IsMounted(unit) && !Units::MountedCombatAllowed(unit) && checkRange) {
        float minRange;
        float maxRange;
        int32_t spellId;

        if (Units::IsActivePlayer(unit) && (spellId = GetModalNextSpell())) {
            Spell_C::GetSpellRange(unit, spellId, &minRange, &maxRange, other.Object());
        } else {
            maxRange = Units::GetMeleeRange(unit, other);
        }

        if (maxRange * maxRange < Units::GetDistanceToPos(unit, other->GetPosition())) {
            if (showErrors) {
                CGGameUI::DisplayError(ERR_OUT_OF_RANGE);
            }

            return 0;
        }
    }

    if (Units::CanAttackNow(unit, other)) {
        return 1;
    }

    if (showErrors) {
        CGGameUI::DisplayError(ERR_INVALID_ATTACK_TARGET);
    }

    return 0;
}

int32_t Units::OnAttackIconPressed(Unit unit, WOWGUID target, BOOL useGiven) {
    WOWGUID previousTarget = CGGameUI::m_lockedTarget;
    int32_t targetChanged = 0;

    if (!Units::VerifyAttackIconPressed(unit, &target, useGiven, 1, true, true)) {
        return 0;
    }

    if (previousTarget != target) {
        targetChanged = 1;
    }

    Player player = ClntObjMgrGetActivePlayerObj();
    int32_t controlsPet = 0;

    if (player && player->GetTransportGUID() == CGPetInfo::GetPet(0).m_guid) {
        const WOWGUID& charm = player.Fields().unitFieldCharm ? player.Fields().unitFieldCharm : player.Fields().unitFieldSummon;

        if (charm == CGPetInfo::GetPet(0)) {
            controlsPet = 1;
        }
    }

    BOOL isPlayer = (ClntObjMgrGetActivePlayer() == unit->m_obj->m_guid) || controlsPet;
    BOOL petAttack = (CGPetInfo::GetPet(0) == unit->m_obj->m_guid) || controlsPet;

    if (isPlayer) {
        if (((player.State().m_combatMode.m_combatModeFlags & COMBAT_MODE_FLAGS::COMBAT_MODE_AUTO_COMBAT) || player.State().m_fight.m_combat.m_attacking) && CGGameUI::m_hasControl) {
            Players::SetCombatMode(player);
        } else {
            Players::CombatModeEnter(player, target, targetChanged, 0);
        }

        if (petAttack) {
            Unit pet = Unit::Find(CGPetInfo::GetPet(0));
            Unit victim = Unit::Find(target);

            if (!pet || !victim || !Units::CanAttackNow(pet, victim)) {
                petAttack = 0;
            }
        }

        if (player->m_obj->m_guid == Units::s_activeMover && Units::HasVehicleTransport(player)) {
            Units::CheckVehicleExitOnCast(player);
        }
    }

    if (petAttack) {
        CGPetInfo::PetAttackTarget(target, useGiven);

        if (CGPetInfo::GetPet(0) == Units::s_activeMover) {
            Unit mover = Unit::Find(Units::s_activeMover);

            if (mover && Units::HasVehicleTransport(mover)) {
                Units::CheckVehicleExitOnCast(mover);
            }
        }
    }

    return 1;
}

void Units::ReadLootList(Unit unit, CDataStore* msg) {
    SmartGUID guid;
    *msg >> guid;
    unit.State().m_loot.m_masterLooter = guid;
    *msg >> guid;
    unit.State().m_loot.m_looter = guid;
}

BOOL Packet_SMSG_LOOT_LIST(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    WOWGUID guid;
    msg->Get(guid.m_guid);
    Unit unit = Unit::Find(guid);

    if (unit) {
        Units::ReadLootList(unit, msg);
    } else {
        msg->m_read = msg->m_size;
    }

    return TRUE;
}

void Units::RemoveLootEffect(Unit unit) {
    for (CEffect* effect = unit->m_effectList; effect; effect = effect->m_next) {
        if (effect->m_flags & CEffect::EFFECT_FLAGS::EFFECT_LOOT_ART) {
            effect->MoveToDestroyList();
            return;
        }
    }
}

void Units::ShowLootEffect(Unit unit) {
    if (!(unit.Fields().unitDynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_LOOTABLE)) {
        return;
    }

    for (CEffect* effect = unit->m_effectList; effect; effect = effect->m_next) {
        if (effect->m_flags & CEffect::EFFECT_FLAGS::EFFECT_LOOT_ART) {
            return;
        }
    }

    void* memory = SMemAlloc(sizeof(CEffect), __FILE__, __LINE__, 0);
    CEffect* effect = memory ? new (memory) CEffect() : nullptr;
    effect->AddLootEffect(unit, nullptr);
    effect->Release();
}

bool Units::CanInteract(Unit unit, GameObject gameObject) {
    return (!(unit->m_obj->m_type & TYPE_PLAYER) || !(Player::From(unit).PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_GHOST)) && GameObjects::GetReaction(gameObject, unit) >= UNIT_REACTION_NEUTRAL;
}

bool Units::IsTracked(Unit unit) {
    return CGMinimapFrame::s_trackingInfo && CGMinimapFrame::s_trackingInfo->m_type == TRACKING_TYPE::TRACKING_TYPE_NPC_FLAGS && (unit.Fields().unitNpcFlags & CGMinimapFrame::s_trackingInfo->m_npcFlags);
}

void Units::CancelOpenStable(Unit unit) {
    if (unit->m_obj->m_guid != ClntObjMgrGetActivePlayer() || !Units::HasAuraEffect(unit, SPELL_AURA_OPEN_STABLE)) {
        return;
    }

    SpellRec spell;

    for (uint32_t i = 0; i < Units::GetAuraCount(unit); i++) {
        if (!(Units::GetAura(unit, i)->m_flags & AURA_FLAG_CANCELABLE)) {
            continue;
        }

        if (!g_spellDB.GetRecord(Units::GetAura(unit, i)->m_spellId, &spell)) {
            continue;
        }

        for (uint32_t j = 0; j < NUM_SPELL_EFFECTS; j++) {
            if (spell.m_effectAura[j] == SPELL_AURA_OPEN_STABLE) {
                Spell_C_CancelAura(&spell, unit, -1);
            }
        }
    }
}

void Units::DropTargetOnDeath(Unit unit) {
    if (unit->m_obj->m_guid != CGGameUI::m_lockedTarget) {
        return;
    }

    Player player = ClntObjMgrGetActivePlayerObj();

    if (player && player.State().m_fight.m_combat.m_attacking) {
        Players::SetCombatMode(player);
    }

    Spell_C_CancelAutoRepeat(true);

    if (unit.Fields().unitDynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_DEAD) {
        WOWGUID guid = unit->m_obj->m_guid;

        if (CGGameUI::IsRaidMemberOrPet(guid)) {
            return;
        }
    }

    CGGameUI::Target(WOWGUID());
}

void UnitBase::RenderTargetSelection(const CGObject_C& object) {
    Unit unit = Unit::Of(object);

    if (!CGGameUI::m_visible) {
        return;
    }

    C3Vector position = unit->GetModelPosition();
    float radius = unit.State().m_selectionRadius;
    CAaBox box;
    box.b.x = position.x - radius;
    box.b.y = position.y - radius;
    box.b.z = position.z - radius;
    box.t.x = position.x + radius;
    box.t.y = position.y + radius;
    box.t.z = position.z + radius;

    CImVector color;
    *reinterpret_cast<uint32_t*>(&color) = 0;
    unit->GetSelectionHighlightColor(&color);

    C44Matrix matrix;
    CGObject_C::BuildSelectionRotMatrix(&matrix, &position);
    g_theGxDevicePtr->RsPush();
    int32_t states = CGObject_C::SetCircleRenderStates();

    if (states) {
        ProjectTex::Render2d(box, color, &matrix, 0.5f, WORLD_QUERY_RENDER_MASK, PROJECT_TEX_DOODADS, 0.4f);
    }

    if (unit.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_ATTACK_TARGET_HIGHLIGHT) {
        Player player = ClntObjMgrGetActivePlayerObj();
        uint32_t now = FrameTime::s_curTimeMs;
        uint32_t start = player.State().m_combatMode.m_combatModeTime;
        uint32_t end = start + Players::GetCombatModeFlashDuration();

        if (static_cast<int32_t>(now - start) >= 0 && static_cast<int32_t>(now - end) < 0) {
            float t = static_cast<float>(static_cast<int32_t>(now - start)) / Players::GetCombatModeFlashDuration();
            float shrink = (1.0f - t) * ((1.0f - t) * (1.0f - t));
            float grow = (1.6f * radius + 2.3f - radius) * shrink;
            float fade = 1.0f - shrink;

            if (t > 0.5f) {
                float half = t - 0.5f + t - 0.5f;
                fade = (1.0f - half * half) * fade;
            }

            color.a = static_cast<uint8_t>(fade * color.a);
            C3Vector amount(grow, grow, grow);
            box.Expand(amount);

            if (states) {
                ProjectTex::Render2d(box, color, &matrix, 0.5f, WORLD_QUERY_RENDER_MASK, PROJECT_TEX_DOODADS, 0.4f);
            }
        }
    }

    g_theGxDevicePtr->RsPop();
}

void UnitBase::RenderPetTargetSelection(const CGObject_C& object) {
    Unit unit = Unit::Of(object);

    Player player = ClntObjMgrGetActivePlayerObj();
    const WOWGUID& petGuid = player.Fields().unitFieldCharm ? player.Fields().unitFieldCharm : player.Fields().unitFieldSummon;
    Unit pet = Unit::Find(petGuid);

    if (!pet) {
        return;
    }

    uint32_t elapsed = FrameTime::s_curTimeMs - pet.State().m_fight.m_targetChangeTime;

    if (static_cast<int32_t>(elapsed) < 0 || static_cast<int32_t>(elapsed - 1000) >= 0) {
        return;
    }

    C3Vector position = unit->GetModelPosition();
    float radius = unit.State().m_selectionRadius;
    float t = elapsed * 0.001f;
    CImVector color;
    *reinterpret_cast<uint32_t*>(&color) = 0xFF605FFF;
    float size = radius + (1.0f - t) * ((1.0f - t) * (1.0f - t)) * (radius * 1.5f + 2.3f - radius);

    if (t > 0.75f) {
        float x = (t - 0.75f) * 4.0f;
        color.a = static_cast<uint8_t>((1.0f - x * x) * 255.0f);
    } else if (t < 0.25f) {
        float x = t * 4.0f;
        color.a = static_cast<uint8_t>(x * x * 255.0f);
    }

    C3Vector amount(size, size, size + size);
    CAaBox box;
    box.b = position;
    box.t = position;
    box.Expand(amount);

    C44Matrix matrix;
    CGObject_C::BuildSelectionRotMatrix(&matrix, &position);
    g_theGxDevicePtr->RsPush();

    if (CGObject_C::SetCircleRenderStates()) {
        ProjectTex::Render2d(box, color, &matrix, 0.5f, WORLD_QUERY_RENDER_MASK, PROJECT_TEX_DOODADS, 0.4f);
    }

    g_theGxDevicePtr->RsPop();
}
