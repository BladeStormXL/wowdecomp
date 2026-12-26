#include "game/entities/players/Players.h"
#include <cmath>
#include <cstdint>
#include <ctime>
#include <windows.h>
#include "engine/base/CDataStore.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/console/ConsoleVar.h"
#include "engine/math/cmath.h"
#include "engine/platform/TimeManager.h"
#include "engine/storm/storm.h"
#include "engine/ui/script/FrameScript.h"
#include "game/app/Client.h"
#include "game/app/DebugFeatures.h"
#include "game/app/LoadingScreen.h"
#include "game/data/cache/CreatureStats.h"
#include "game/data/cache/DBCacheInstances.h"
#include "game/data/cache/ItemStats.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/ChrRacesRec.h"
#include "game/data/records/FactionTemplateRec.h"
#include "game/data/records/LockRec.h"
#include "game/data/records/MapRec.h"
#include "game/data/records/SpellRec.h"
#include "game/data/records/SpellVisualKitRec.h"
#include "game/data/records/SpellVisualRec.h"
#include "game/data/records/VehicleSeatRec.h"
#include "game/entities/appearance/CharacterComponent.h"
#include "game/entities/appearance/Types.h"
#include "game/entities/game-objects/GameObjects.h"
#include "game/entities/items/VisibleItem_C.h"
#include "game/entities/manager/CClientObjCreate.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerBehaviour.h"
#include "game/entities/players/PlayerCombat.h"
#include "game/entities/players/PlayerDeath.h"
#include "game/entities/players/PlayerFieldChanges.h"
#include "game/entities/players/PlayerGroup.h"
#include "game/entities/players/PlayerGuild.h"
#include "game/entities/players/PlayerItems.h"
#include "game/entities/players/PlayerLook.h"
#include "game/entities/players/PlayerMessages.h"
#include "game/entities/players/PlayerSkills.h"
#include "game/entities/players/PlayerSpells.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/players/PlayerTalk.h"
#include "game/entities/players/PlayerTravel.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAnimation.h"
#include "game/entities/units/UnitAppearance.h"
#include "game/entities/units/UnitAuras.h"
#include "game/entities/units/UnitFieldChanges.h"
#include "game/entities/units/UnitLook.h"
#include "game/entities/units/UnitMotion.h"
#include "game/entities/units/UnitMoves.h"
#include "game/entities/units/UnitNames.h"
#include "game/entities/units/UnitReactions.h"
#include "game/entities/units/UnitSpellRules.h"
#include "game/entities/units/UnitTracking.h"
#include "game/entities/units/UnitWeapons.h"
#include "game/entities/units/Units.h"
#include "game/entities/vehicles/UnitVehicles.h"
#include "game/entities/vehicles/Vehicle_C.h"
#include "game/network/Types.h"
#include "game/network/client-services/ClientServices.h"
#include "game/network/connection/WDataStore.h"
#include "game/sound/PlayerSound_C.h"
#include "game/sound/SoundInterface2.h"
#include "game/spells/SpellEnums.h"
#include "game/spells/Spell_C.h"
#include "game/ui/abilities/ClassTrainerFrame.h"
#include "game/ui/abilities/SpellBookFrame.h"
#include "game/ui/abilities/TalentInfo.h"
#include "game/ui/action-bars/ActionBarFrame.h"
#include "game/ui/chat/ChatFrame.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/ScriptEvents.h"
#include "game/ui/framework/Types.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/ui/group/PartyFrame.h"
#include "game/ui/group/RaidInfo.h"
#include "game/ui/guild/PetitionInfo.h"
#include "game/ui/input/InputControl.h"
#include "game/ui/pvp/BattlefieldInfo.h"
#include "game/ui/pvp/CommentatorFrame.h"
#include "game/ui/support/Tutorial.h"
#include "game/ui/tooltips/Tooltip.h"
#include "game/ui/world-overlay/PlayerName.h"
#include "game/world/World.h"
#include "game/world/camera/Camera.h"
#include "game/world/time/FrameTime.h"

uint32_t Players::s_displayId;

static int32_t s_playerRenderDisabled;

uint32_t Players::s_pendingMovie;

static const int32_t s_trivialLevelDifference[20] = {
    4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8
};

void Players::Initialize() {
    Players::s_lastVendorListReceived = WOWGUID();
    Players::s_giftWrapItem = WOWGUID();
    Players::s_bindPointSet = 0;
    Players::s_visibleAuraEffectDisplay = 0;
    Players::s_visibleAuraEffectFlags = 0;
    Players::s_lastUpdatePVPGroup = WOWGUID();
    Players::s_lastUpdatePVPSequence = 0;
    Players::s_lastUpdatePVPTime = 0;
    Players::s_lastUpdateGroup = WOWGUID();
    Players::s_lastUpdateSequence = 0;
    Players::s_lastUpdateTime = 0;
    Players::InitWeaponSkills();
    Players::s_attackSwingError = 0;
    Players::s_attackSwingErrorTime = FrameTime::s_curTimeMs;

    for (uint32_t offset = offsetof(CGPlayerData, playerVisibleItems); offset <= offsetof(CGPlayerData, playerVisibleItems) + sizeof(CGPlayerData::playerVisibleItems) - sizeof(VisibleItem_C); offset += sizeof(VisibleItem_C)) {
        ClntObjMgrSetTypeMirrorHandler(ID_PLAYER, offset, sizeof(VisibleItem_C), Players::OnUpdateInventoryComponent, nullptr, HANDLER_PRIORITY_HIGH, 0);
    }

    ClntObjMgrSetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitFieldCharm), 2 * sizeof(WOWGUID), Players::PetChangeHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, playerGuildid), sizeof(uint32_t), Players::GuildIDUpdateHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, playerGuildrank), sizeof(uint32_t), Players::GuildRankUpdateHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, playerDuelTeam), sizeof(uint32_t), Players::DuelTeamUpdateHandler, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, playerFlags), sizeof(uint32_t), Players::OnUpdatePlayerFlags, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, playerGuildTimestamp), sizeof(uint32_t), Players::OnUpdateGuildTimeStamp, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, pvpMedal), sizeof(uint8_t), Players::OnUpdatePVPTitle, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, inebriation), sizeof(uint8_t), Players::OnUpdateInebriation, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, playerChosenTitle), sizeof(uint32_t), Players::OnUpdatePVPTitle, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, hairColorID), sizeof(uint8_t), Players::OnUpdatePlayerHairColor, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, hairStyleID), sizeof(uint8_t), Players::OnUpdatePlayerHairStyle, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, facialHairStyleID), sizeof(uint8_t), Players::OnUpdatePlayerFacialStyle, nullptr, HANDLER_PRIORITY_NORMAL, 0);
    ClntObjMgrSetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, skinID), sizeof(uint8_t), Players::OnUpdatePlayerSkinID, nullptr, HANDLER_PRIORITY_NORMAL, 0);
}

void Players::Shutdown() {
    Players::s_guildUpdateTimestamps.Clear();
    Players::s_initialSpells.Clear();
    Players::s_itemSwaps.Clear();
    Players::s_weaponSkills.Clear();
    Players::s_lastBinderGuid = WOWGUID();
    Players::s_tabardSavePending = 0;

    if (Players::s_inspectData) {
        delete Players::s_inspectData;
        Players::s_inspectData = nullptr;
    }

    for (uint32_t offset = offsetof(CGPlayerData, playerVisibleItems); offset <= offsetof(CGPlayerData, playerVisibleItems) + sizeof(CGPlayerData::playerVisibleItems) - sizeof(VisibleItem_C); offset += sizeof(VisibleItem_C)) {
        ClntObjMgrUnsetTypeMirrorHandler(ID_PLAYER, offset, Players::OnUpdateInventoryComponent, nullptr);
    }

    ClntObjMgrUnsetTypeMirrorHandler(ID_UNIT, offsetof(CGUnitData, unitFieldCharm), Players::PetChangeHandler, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, playerGuildid), Players::GuildIDUpdateHandler, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, playerGuildrank), Players::GuildRankUpdateHandler, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, playerDuelTeam), Players::DuelTeamUpdateHandler, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, playerFlags), Players::OnUpdatePlayerFlags, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, playerGuildTimestamp), Players::OnUpdateGuildTimeStamp, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, pvpMedal), Players::OnUpdatePVPTitle, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, inebriation), Players::OnUpdateInebriation, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, playerChosenTitle), Players::OnUpdatePVPTitle, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, hairColorID), Players::OnUpdatePlayerHairColor, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, hairStyleID), Players::OnUpdatePlayerHairStyle, nullptr);
    ClntObjMgrUnsetTypeMirrorHandler(ID_PLAYER, offsetof(CGPlayerData, facialHairStyleID), Players::OnUpdatePlayerFacialStyle, nullptr);
}

void PlayerClientInitialize() {
    Players::PlayerInitializeMessageHandlers();
#ifdef WOWDECOMP_DEBUG_FEATURES
    UnitDebugRegisterConsoleCommands();
#endif

    for (uint32_t i = 0; i < ITEM_CLASS::NUM_ITEM_CLASSES; i++) {
        Players::s_playerProficiencies[i] = ITEM_PROFICIENCY_NO_MASK;
    }

    Players::s_resurrectOfferer = WOWGUID{ 0 };
    Players::s_resurrectOfferSickness = 0;
    Players::s_resurrectOfferUseTimer = 0;
    s_playerRenderDisabled = 1;
    PlayerInitializeSounds();
    AreaTriggersInitialize(ClntObjMgrGetMapID());
}

void PlayerBase::PreAnimate(CGObject_C& object, CGWorldFrame* worldFrame) {
    Player player = Player::Of(object);

    STORM_ASSERT_FATAL(worldFrame);

    UnitBase::PreAnimate(object, worldFrame);

    uint32_t time = FrameTime::s_curTimeMs;

    if (Units::IsActivePlayer(player) && player.State().m_fight.m_combat.m_attacking.m_guid && static_cast<int32_t>(time - Players::s_attackSwingErrorTime) >= 0) {
        if (Players::s_attackSwingError == 1) {
            Players::s_attackSwingErrorTime = time + 4000;
            CGGameUI::DisplayError(ERR_BADATTACKPOS);
        } else if (Players::s_attackSwingError == 2) {
            Players::s_attackSwingErrorTime = time + 4000;
            CGGameUI::DisplayError(ERR_BADATTACKFACING);
        }
    }
}

void PlayerBase::ShouldRender(CGObject_C& object, uint32_t flags, int32_t& culled, int32_t& hidden) {
    Player player = Player::Of(object);

    UnitBase::ShouldRender(object, flags, culled, hidden);

    if (Players::IsCommentatorUberOrInArena(player) || ((player.State().m_clientFlags & UNIT_CLIENT_FLAGS::UNIT_CLIENT_FLAG_COMPONENT_INITIALIZATION_PENDING) && player.State().m_items.m_pendingItemCacheCount)) {
        hidden = 1;
    } else if (!s_playerRenderDisabled && Units::IsActivePlayer(player)) {
        hidden = 1;
    }
}

bool Players::VehicleAllowsInteraction(Player player) {
    if (!Units::HasVehicleTransport(player)) {
        return true;
    }

    Unit transport = Unit::Find(player.State().m_movement->GetTransportGUID());

    if (!transport) {
        return true;
    }

    if (!transport.State().m_vehicle) {
        return false;
    }

    VehicleSeatRec* seat = transport.State().m_vehicle->GetVehicleSeatRec(static_cast<uint8_t>(player.State().m_movement->m_transportSeat));
    return seat && (seat->m_flags & VEHICLE_SEAT_FLAGS::VEHICLE_SEAT_FLAG_ALLOWS_INTERACTION);
}

bool Players::CanInteract(Unit player, Unit unit) {
    const Player own = Player::From(player);
    const bool isPlayer = static_cast<bool>(own);

    if (isPlayer && (own.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_GHOST) && (!unit.State().m_stats || !(unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_VISIBLE_TO_GHOSTS))) {
        return false;
    }

    CGUnitData* data = &unit.Fields();
    uint32_t npcFlags = data->unitNpcFlags;

    if ((npcFlags & UNIT_NPC_FLAGS::UNIT_NPC_FLAG_GOSSIP) && isPlayer && !(unit->m_obj->m_type & TYPE_PLAYER) && unit.State().m_stats && (unit.State().m_stats->m_typeFlags & CREATURE_TYPE_FLAGS::CREATURE_TYPE_FLAG_GOSSIP_ONLY_WITH_CREATOR) && data->unitFieldCreatedby != player->m_obj->m_guid) {
        return false;
    }

    return !(data->unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_UNINTERACTIBLE) && npcFlags && ((Units::UnitReaction(unit, player) >= UNIT_REACTION_NEUTRAL && Units::UnitReaction(player, unit) >= UNIT_REACTION_NEUTRAL) || (unit.Fields().unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_ALLOW_ENEMY_INTERACTION));
}

uint64_t Players::GetFarSightGuid(Player player) {
    if (player->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return 0;
    }

    return player.PlayerData().m_playerFarsight.m_guid;
}

void Players::SetFarSightFocus(Player player, CGObject_C* object) {
    Players::ToggleFarSight(player, object);
}

uint32_t Players::GetCoinage(Player player) {
    if (player->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return 0;
    }

    return player.PlayerData().m_playerFieldCoinage;
}

uint32_t Players::GetCurrentXP(Player player) {
    if (player->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return 0;
    }

    return player.PlayerData().m_playerXp;
}

int32_t Player_C_TogglePlayerRender() {
    s_playerRenderDisabled = s_playerRenderDisabled == 0;

    return s_playerRenderDisabled;
}

uint32_t Players::GetPendingMovie() {
    return Players::s_pendingMovie;
}

int32_t Players::GetPlayedTime(Player player) {
    if (player.State().m_played.m_playedTime < 0) {
        return 0;
    }

    return player.State().m_played.m_playedTime + static_cast<int32_t>(time(nullptr)) - player.State().m_played.m_playedTimeBase;
}

void Players::SetPlayedTime(Player player, int32_t playedTime) {
    player.State().m_played.m_playedTime = playedTime;
    player.State().m_played.m_playedTimeBase = static_cast<uint32_t>(time(nullptr));
}

uint32_t Players::GetDefaultLanguage(Player player) {
    ChrRacesRec* rec = g_chrRacesDB.GetRecord(player.Fields().raceID);

    return rec ? rec->m_BaseLanguage : 0;
}

int32_t Players::GetPVPFactionIndex(Player player) {
    ChrRacesRec* raceRec = g_chrRacesDB.GetRecord(player.Fields().raceID);

    if (!raceRec) {
        return -1;
    }

    FactionTemplateRec* factionRec = g_factionTemplateDB.GetRecord(raceRec->m_factionID);

    if (!factionRec) {
        return -1;
    }

    if (factionRec->m_factionGroup & FACTION_GROUP_MASK_HORDE) {
        return 0;
    }

    return (factionRec->m_factionGroup & FACTION_GROUP_MASK_ALLIANCE) ? 1 : -1;
}

uint32_t Players::GetCreatureTracking(Player player) {
    if (player->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return 0;
    }

    return player.PlayerData().m_playerTrackCreatures;
}

void PlayerBase::GetAFKText(const CGObject_C& object, char* buffer, uint32_t size) {
    Player player = Player::Of(object);

    if ((Units::IsActivePlayer(player) && CGChat::m_afk) || (player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_AFK)) {
        const char* text = FrameScript_GetText("CHAT_FLAG_AFK", -1, GENDER_NOT_APPLICABLE);

        if (text && *text) {
            SStrPack(buffer, text, size);
        }
    }
}

void PlayerBase::GetDNDText(const CGObject_C& object, char* buffer, uint32_t size) {
    Player player = Player::Of(object);

    if (player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_DND) {
        const char* text = FrameScript_GetText("CHAT_FLAG_DND", -1, GENDER_NOT_APPLICABLE);

        if (text && *text) {
            SStrPack(buffer, text, size);
        }
    }
}

void PlayerBase::GetGMText(const CGObject_C& object, char* buffer, uint32_t size) {
    Player player = Player::Of(object);

    uint32_t flags = player.PlayerData().playerFlags;

    if ((flags & PLAYER_FLAGS::PLAYER_FLAG_GM) && !(flags & PLAYER_FLAGS::PLAYER_FLAG_DEVELOPER)) {
        const char* text = FrameScript_GetText("CHAT_FLAG_GM", -1, GENDER_NOT_APPLICABLE);

        if (text && *text) {
            SStrPack(buffer, text, size);
        }
    }
}

void PlayerBase::GetDevText(const CGObject_C& object, char* buffer, uint32_t size) {
    Player player = Player::Of(object);

    if (player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_DEVELOPER) {
        SStrPack(buffer, "<Dev>", size);
    }
}

bool Players::UnitIsTrivial(Unit unit) {
    Player player = ClntObjMgrGetActivePlayerObj();

    if (!player || !unit || ((unit->m_obj->m_type >> 4) & 1)) {
        return false;
    }

    int32_t level = player.Fields().unitFieldLevel;
    int32_t difference = level - unit.Fields().unitFieldLevel;

    if (difference <= 0) {
        return false;
    }

    if (static_cast<uint32_t>(level / 5) >= sizeof(s_trivialLevelDifference) / sizeof(s_trivialLevelDifference[0])) {
        return difference > 8;
    }

    return difference > s_trivialLevelDifference[level / 5];
}

BOOL Players::IsCommentatorUberOrInArena(Player player) {
    MapRec* map = g_mapDB.GetRecord(CGGameUI::m_iCurrentMapID);
    uint32_t flags = player.PlayerData().playerFlags;

    return (flags & PLAYER_FLAGS::PLAYER_FLAG_COMMENTATOR)
        && ((flags & PLAYER_FLAGS::PLAYER_FLAG_COMMENTATOR_UBER) || (map
        && map->m_instanceType == MAP_INSTANCE_TYPE::MAP_INSTANCE_TYPE_ARENA_BATTLEFIELD));
}

int32_t Player_C_SetPlayerRenderDisabled(int32_t disabled) {
    int32_t previous = s_playerRenderDisabled;
    s_playerRenderDisabled = disabled;

    return previous;
}

bool Players::CanTrackUnit(Player player, Unit unit) {
    if (Units::IsDeadOrGhost(player)) {
        return false;
    }

    uint8_t flags = unit.Fields().visFlags;

    if (flags & UNIT_VIS_FLAG_UNTRACKABLE) {
        return false;
    }

    if ((unit.Fields().unitDynamicFlags & UNIT_DYNAMIC_FLAGS::UNIT_DYNFLAG_TRACK_UNIT) || ((flags & UNIT_VIS_FLAG_CREEP) && (player.PlayerData().m_playerLocalFlags & CGPlayerLocalData::LOCAL_FLAG_TRACK_STEALTHED))) {
        return true;
    }

    int32_t creatureType = Units::GetCreatureType(unit);

    return creatureType && (Players::GetCreatureTracking(player) & (1 << (creatureType - 1)));
}

void Players::ClearAFK(BOOL force) {
    if (!CGChat::m_afk || (!force && !g_autoClearAFKCVar->m_intValue)) {
        return;
    }

    CGChat::m_afk = 0;
    CGChat::AddChatMessage(FrameScript_GetText("CLEARED_AFK", -1, GENDER_NOT_APPLICABLE), CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_MESSAGECHAT));
    msg.Put(static_cast<uint32_t>(23));
    msg.Put(static_cast<uint32_t>(0));
    msg.PutString("");
    msg.Finalize();
    ClientServices::Send2(&msg);
}

// Starts as the table of every unit: a player says only what it does otherwise.
constinit const UnitBehaviour g_playerBehaviour = [] {
    UnitBehaviour behaviour;
    behaviour.m_preAnimate = &PlayerBase::PreAnimate;
    behaviour.m_shouldRender = &PlayerBase::ShouldRender;
    behaviour.m_getDefendingItem = &PlayerBase::GetDefendingItem;
    behaviour.m_getClientStandState = &PlayerBase::GetClientStandState;
    behaviour.m_isDeadOrGhost = &PlayerBase::IsDeadOrGhost;
    behaviour.m_getAFKText = &PlayerBase::GetAFKText;
    behaviour.m_getDNDText = &PlayerBase::GetDNDText;
    behaviour.m_getGMText = &PlayerBase::GetGMText;
    behaviour.m_getDevText = &PlayerBase::GetDevText;
    behaviour.m_reenable = &PlayerBase::Reenable;
    behaviour.m_postReenable = &PlayerBase::PostReenable;
    behaviour.m_getBag = &PlayerBase::GetBag;
    behaviour.m_disable = &PlayerBase::Disable;
    behaviour.m_getSpellCastingTime = &PlayerBase::GetSpellCastingTime;
    behaviour.m_getSpellRank = &PlayerBase::GetSpellRank;
    behaviour.m_getDefenseSkillRank = &PlayerBase::GetDefenseSkillRank;
    behaviour.m_getAttackSkillRank = &PlayerBase::GetAttackSkillRank;
    behaviour.m_getVirtualItem = &PlayerBase::GetVirtualItem;
    behaviour.m_getVirtualItemDisplayID = &PlayerBase::GetVirtualItemDisplayID;
    behaviour.m_onSpellEffectClear = &PlayerBase::OnSpellEffectClear;
    behaviour.m_getVirtualItemDisplayRec = &PlayerBase::GetVirtualItemDisplayRec;
    behaviour.m_getImpactType = &PlayerBase::GetImpactType;
    behaviour.m_playUnitSound = &PlayerBase::PlayUnitSound;
    behaviour.m_playFoleySound = &PlayerBase::PlayFoleySound;
    return behaviour;
}();

void Players::Born(CGObject_C* object, const CClientObjCreate& create) {
    PlayerState* state = new PlayerState();
    Units::Born(object, create, state);
    Player player = Player::Of(*object);
    player->m_behaviour = &g_playerBehaviour;
    bool activePlayer = Units::IsActivePlayer(player);
    state->m_items.m_bag.m_guid = player->m_obj->m_guid;
    state->m_items.m_bag.m_hasBank = 1;
    state->m_items.m_bag.m_numSlots = activePlayer ? PLAYER_INVENTORY_SLOTS : 0;
    state->m_items.m_bag.m_slots = player.PlayerData().m_playerFieldInvSlotHead;

    if (!player.Fields().unitFieldDisplayid) {
        Units::GetUnitName(player, nullptr, 1);
    }

    if (Units::IsActivePlayer(player)) {
        if (player.Fields().unitFieldHealth <= 0) {
            Units::RequestRepopOnLanding(player);
        }

        CGWorldFrame::UpdateScreenEffect();
    }

    state->m_combatMode.m_combatModeTime = FrameTime::s_curTimeMs - 500;

    if (create.updateFlags & OBJECT_UPDATE_FLAGS::UPDATEFLAG_SELF) {
        Spell_C_SeedMissileTrajectorySequence(player->m_obj->m_guid.GetLow());
    }

    if (Units::IsActivePlayer(player)) {
        CDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_REQUEST_PLAYED_TIME));
        msg.Put(static_cast<uint8_t>(0));
        msg.Finalize();
        ClientServices::Send2(&msg);
    }
}

void Players::PostInit(Player player, uint32_t time, const CClientObjCreate& create, bool reenable) {
    // The own character starts as the server says too, and leads from then on.
    player.State().m_clientStandState = static_cast<UNITSTANDSTATE>(player.Fields().standState);
    Units::PostInit(player, time, create, reenable);
    Units::GetUnitName(player, nullptr, 1);
    Players::OnGuildChanged(player, 0);
    CGChat::UpdateGuildStatus();
    player->Animate(0.0f);
    Units::UpdateAmmoModel(player, Players::GetEquippedItemDisplayId(player), Units::AUTO_AMMO_INVENTORY_TYPE);
    CGPartyInfo::EnableMember(player, 1);
    CGRaidInfo::EnableMember(player, 1);

    if (CGBattlefieldInfo::m_instanceType == MAP_INSTANCE_TYPE::MAP_INSTANCE_TYPE_ARENA_BATTLEFIELD && player.PlayerData().arenaFaction != CGBattlefieldInfo::m_arenaFaction) {
        WOWGUID guid = player->m_obj->m_guid;
        CGBattlefieldInfo::AddArenaOpponent(guid);

        int32_t index;
        guid = player->m_obj->m_guid;

        if (CGBattlefieldInfo::GetArenaOpponentIndex(guid, &index)) {
            CGBattlefieldInfo::m_arenaOpponentSeen[index] = 1;
        }
    }

    if (Units::IsActivePlayer(player)) {
        Players::PostInitActivePlayer(player);
    } else {
        Players::UpdatePartyMemberState(player);
    }

    Units::UpdatePetReaction(player);
    Units::OnMoveUpdate(player, time, 1, 1);
}

void PlayerBase::Reenable(CGObject_C& object) {
    Player player = Player::Of(object);

    player.State().m_clientStandState = Units::GetClientStandState(player);
    UnitBase::Reenable(object);
    player.State().m_items.m_pendingItemCacheCount = 0;

    if (Units::IsActivePlayer(player)) {
        Players::SetActiveMirrorHandlers(player);
        CGGameUI::EnterWorld();
    }
}

void PlayerBase::PostReenable(CGObject_C& object) {
    Player player = Player::Of(object);

    UnitBase::PostReenable(object);
    CGPartyInfo::EnableMember(player, 1);
    CGRaidInfo::EnableMember(player, 1);

    if (CGBattlefieldInfo::m_instanceType == MAP_INSTANCE_TYPE::MAP_INSTANCE_TYPE_ARENA_BATTLEFIELD && player.PlayerData().arenaFaction != CGBattlefieldInfo::m_arenaFaction) {
        WOWGUID guid = player->m_obj->m_guid;
        CGBattlefieldInfo::AddArenaOpponent(guid);

        int32_t index;
        WOWGUID guid2 = player->m_obj->m_guid;

        if (CGBattlefieldInfo::GetArenaOpponentIndex(guid2, &index)) {
            CGBattlefieldInfo::m_arenaOpponentSeen[index] = 1;
        }
    }

    Players::UpdatePartyMemberState(player);
    Units::UpdatePetReaction(player);
}

static float ClampPitch(float pitch) {
    if (pitch > HALF_PI) {
        return HALF_PI;
    }

    if (pitch < -HALF_PI) {
        return -HALF_PI;
    }

    return pitch;
}

static float GetDrunkTurnOffset(uint32_t time, float drunkness) {
    if (drunkness == 0.0f) {
        return 0.0f;
    }

    float phase = time * DEG_TO_RAD * drunkness;
    return (cosf(0.154f * phase) + cosf(phase * 0.195f) + cosf(phase * 0.093f)) * 0.333333f * (drunkness * 0.01308997f);
}

void Players::UpdateActiveMoverDisplay(Player player, uint32_t time) {
    float offset = 0.0f;
    float drunkness = Players::GetDrunknessTurnValue(player);

    if (drunkness > 0.0f) {
        offset = GetDrunkTurnOffset(time, drunkness);
    }

    if (Units::IsAutoTracking(player)) {
        Units::HandleTracking(player, drunkness, offset);
        return;
    }

    if (drunkness <= 0.0f || !(player.State().m_movement->m_flags & MOVEMENTFLAG_HORIZONTAL_MOVE_MASK)) {
        return;
    }

    if (!CGInputControl::GetActive()->CanTurn(player)) {
        return;
    }

    if (!(player.State().m_movement->m_flags & MOVEMENTFLAG_TURN_MASK) || CGInputControl::GetActive()->CameraCanTurnPlayer()) {
        Units::OnSetRawFacingLocal(player, time, CMath::normalizeangle0to2pi_(player->GetRawFacing() + offset));
    }

    if ((player.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING_OR_FLYING_MASK) || (player.State().m_movement->m_moveFlags2 & MOVEFLAG2_ALWAYS_ALLOW_PITCHING)) {
        if (CGInputControl::GetActive()->CameraCanTurnPlayer() || !(player.State().m_movement->m_flags & MOVEMENTFLAG_PITCH_MASK)) {
            Units::OnSetPitchLocal(player, time, ClampPitch(Units::GetPitch(player) + offset * 4.0f));
        }
    }
}

void Players::PostInitActivePlayer(Player player) {
    player.State().m_movement->m_flags |= MOVEMENTFLAG_ONTRANSPORT;
    Players::SetActiveMirrorHandlers(player);
    SI2::InitVocalErrorSounds(player.Fields().raceID, player.PlayerData().sex);
    CGSpellBook::ClearSpells();

    for (uint32_t i = 0; i < Players::s_initialSpells.Count(); i++) {
        Players::AddKnownSpell(player, Players::s_initialSpells[i].m_spellId, static_cast<int16_t>(Players::s_initialSpells[i].m_slot), 0, 1);
    }

    CGSpellBook::UpdateSpells(1, 0, 1);
    CGSpellBook::UpdateCompanions();
    CGClassTrainer::RefreshList();

    if (!ClntObjMgrGetPlayerType()) {
        for (uint32_t i = 0; i < sizeof(Players::s_actionButtons) / sizeof(Players::s_actionButtons[0]); i++) {
            if ((Players::s_actionButtons[i] & 0xF0000000) || Units::IsSpellKnown(player, Players::s_actionButtons[i])) {
                CGActionBar::SetAction(i, Players::s_actionButtons[i], 0, 1);
            }
        }

        FrameScript_SignalEvent(SCRIPT_EVENT_ACTIONBAR_SLOT_CHANGED, "%d", 0);
    }

    if (Units::IsShapeShifted(player)) {
        CGSpellBook::UpdateUsable();
        CGSpellBook::UpdateSelection();
        CGActionBar::UpdateShapeShiftBar();
        CGActionBar::UpdateBonusBar();
        FrameScript_SignalEvent(SCRIPT_EVENT_UPDATE_SHAPESHIFT_FORM, nullptr);
    }

    uint8_t auraVision = AURA_VISION_FLAG_ALL;
    CGWorldFrame::UpdateScreenEffect();
    ClntObjMgrEnumVisibleObjects(Players::AuraVisionUpdateHandler, &auraVision);
    CGWorldFrame::GetActiveCamera()->SetTelescope(0);

    if (!ClntObjMgrGetPlayerType()) {
        Units::SetLocalClientControl(player, true);

        WOWGUID farsight = Units::IsActivePlayer(player) ? player.PlayerData().m_playerFarsight : WOWGUID();
        WOWGUID charm = player.Fields().unitFieldCharm;
        Unit charmed = nullptr;
        WOWGUID controlled;

        if (charm) {
            charmed = Unit::Find(charm);
        }

        if (charmed && (charmed.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_POSSESSED) && farsight == charm) {
            Units::SetLocalClientControl(charmed, true);
            controlled = charm;
        } else {
            controlled = player->m_obj->m_guid;
        }

        CGGameUI::InitClientControlState(controlled);

        if (controlled != player->m_obj->m_guid) {
            Players::ToggleFarSight(player, charmed.Object());
        }

        CGGameUI::EnterWorld();
        CGGameUI::UpdateActivePlayer();
    }

    ClientServices::Connection()->CharacterSetInGame(1);

    if (Players::s_pendingMovie) {
        CGGameUI::StartCinematic(Players::s_pendingMovie);
        Players::s_pendingMovie = 0;
    } else if (player->GetTransportGUID()) {
        LoadingScreenSetTransparent(true);
    } else {
        LoadingScreenDisable();
    }

    Spell_C_SetPlayerClass(player.Fields().classId);
    Players::CountEquippedGems(player);

    if (player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_PVP_DESIRED) {
        player.State().m_pvpCooldownTimestamp = 0;
    } else if (!(player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_PVP_TIMER_ACTIVE)) {
        player.State().m_pvpCooldownTimestamp = FrameTime::s_curTimeMs + 300000;
    }

    ClntObjMgrEnumVisibleObjects(Players::TrackingMaskUpdateProc, nullptr);
    CGCommentator::PostInit(player);

    if (SFile::IsStreamingMode() && player->GetTransportGUID()) {
        LoadingScreenDisable();
        World::Preload(player->GetPosition(), 1);
    }
}

Unit Players::GetPossessedUnit(Player player) {
    if (!(player.State().m_combatMode.m_combatModeFlags & COMBAT_MODE_FLAGS::COMBAT_MODE_FAR_SIGHT)) {
        return nullptr;
    }

    WOWGUID farsight;

    if (Units::IsActivePlayer(player)) {
        farsight = player.PlayerData().m_playerFarsight;
    }

    Unit unit = Unit::Find(farsight);

    if (!unit) {
        return nullptr;
    }

    WOWGUID guid = player->m_obj->m_guid;

    if (!Units::IsPossessedBy(unit, guid)) {
        return nullptr;
    }

    return unit;
}

int32_t Packet_SMSG_TALENTS_INFO(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint8_t pet = 0;
    msg->Get(pet);

    if (pet) {
        CGTalentInfo::UpdatePetTalentData(msg);
    } else {
        CGTalentInfo::UpdateTalentData(msg);
    }

    return 1;
}

BOOL Players::IsXRayVisionActive() {
    Unit player = Unit::From(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (!player) {
        return 0;
    }

    return Units::HasAuraEffect(player, SPELL_AURA_X_RAY);
}

uint32_t Players::GetNextLevelXP(Player player) {
    if (Units::IsActivePlayer(player)) {
        return player.PlayerData().m_playerNextLevelXp;
    }

    return 0;
}

bool Players::CanTrackObject(Player player, GameObject object) {
    if (Units::IsDeadOrGhost(player) || (object.Fields().m_typeID != TYPE_FISHINGHOLE && !GameObjects::CanUse(object))) {
        return false;
    }

    uint32_t trackResources = Units::IsActivePlayer(player) ? player.PlayerData().m_playerTrackResources : 0;
    LockRec* lock = GameObjects::GetLockRec(object);

    if (!lock) {
        return false;
    }

    for (uint32_t i = 0; i < NUM_LOCK_KEYS; i++) {
        if (lock->m_type[i] == LOCK_KEY_SKILL && ((1 << (static_cast<uint8_t>(lock->m_Index[i]) - 1)) & trackResources)) {
            return true;
        }
    }

    return false;
}

static void CrossedInebriationThresholdItemCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    int32_t threshold = static_cast<int32_t>(reinterpret_cast<intptr_t>(param));
    Player player = Player::Find(guid);

    if (!player) {
        return;
    }

    char token[32];
    char buffer[3000];
    WOWGUID none = WOWGUID();
    ItemStats_C* stats;

    if (id && (stats = g_itemDBCache.GetRecord(id, none, nullptr, nullptr, false)) != nullptr) {
        if (player->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
            SStrPrintf(token, sizeof(token), "DRUNK_MESSAGE_ITEM_OTHER%d", threshold + 1);
            const char* link = CGTooltip::GetItemHyperlinkString(id, stats->m_quality, 0, 0, 0);
            SStrPrintf(buffer, sizeof(buffer), FrameScript_GetFormat(token, -1, GENDER_NOT_APPLICABLE), Units::GetUnitName(player, nullptr, 1), link);
            CGChat::AddChatMessage(buffer, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
            return;
        }

        SStrPrintf(token, sizeof(token), "DRUNK_MESSAGE_ITEM_SELF%d", threshold + 1);
        const char* link = CGTooltip::GetItemHyperlinkString(id, stats->m_quality, 0, 0, 0);
        SStrPrintf(buffer, sizeof(buffer), FrameScript_GetFormat(token, -1, GENDER_NOT_APPLICABLE), link);
    } else {
        if (Units::IsActivePlayer(player)) {
            SStrPrintf(token, sizeof(token), "DRUNK_MESSAGE_SELF%d", threshold + 1);
        } else {
            SStrPrintf(token, sizeof(token), "DRUNK_MESSAGE_OTHER%d", threshold + 1);
        }

        SStrPrintf(buffer, sizeof(buffer), FrameScript_GetFormat(token, -1, GENDER_NOT_APPLICABLE), Units::GetUnitName(player, nullptr, 1));
    }

    CGChat::AddChatMessage(buffer, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
}

int32_t Packet_SMSG_CROSSED_INEBRIATION_THRESHOLD(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    WOWGUID guid;
    uint32_t threshold;
    uint32_t itemId;
    msg->Get(guid.m_guid);
    msg->Get(threshold);
    msg->Get(itemId);

    if (!itemId) {
        CrossedInebriationThresholdItemCallback(0, guid, reinterpret_cast<void*>(static_cast<intptr_t>(threshold)), true);
        return 1;
    }

    if (g_itemDBCache.GetRecord(itemId, guid, &CrossedInebriationThresholdItemCallback, reinterpret_cast<void*>(static_cast<intptr_t>(threshold)), false)) {
        CrossedInebriationThresholdItemCallback(itemId, guid, reinterpret_cast<void*>(static_cast<intptr_t>(threshold)), true);
    }

    return 1;
}

int32_t Players::GetCharacterPoints(Player player, int32_t index) {
    if (player->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return 0;
    }

    return player.PlayerData().m_playerCharacterPoints[index];
}

void Players::UpdateXRayVision(const SpellRec* spell) {
    ClntObjMgrEnumVisibleObjects(Players::XRayVisionEffectProc, const_cast<SpellRec*>(spell));
}

void PlayerClientShutdown() {
    Players::PlayerShutdownMessageHandlers();
    PlayerShutdownSounds();

    if (Players::s_areaTriggerTimer) {
        ClientKillTimer(Players::s_areaTriggerTimer, AreaTriggerCheck, "AreaTriggerCheck");
        Players::s_areaTriggerTimer = 0;
    }
}

void Players::TogglePlayerFlag(Player player, uint32_t oldFlags) {
    uint32_t changed = oldFlags ^ player.PlayerData().playerFlags;

    if (changed & PLAYER_FLAGS::PLAYER_FLAG_NAME_TAGS_MASK) {
        PlayerNameTriggerNameRegenerate(player->m_nameDesc);

        if (Units::IsActivePlayer(player)) {
            CGChat::m_afk = player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_AFK;
        }
    }

    if (changed & PLAYER_FLAGS::PLAYER_FLAG_PVP_STATUS_MASK) {
        Players::SetPvpCooldownTimestamp(player, oldFlags);
    }

    if (changed & PLAYER_FLAGS::PLAYER_FLAG_HIDE_EQUIPMENT_MASK) {
        UpdateModelForUI(player->m_obj->m_guid, UI_MODEL_UPDATE_ALL);
    }

    Script_SendUnitSignal(player->m_obj->m_guid, SCRIPT_EVENT_PLAYER_FLAGS_CHANGED);

    if (changed & PLAYER_FLAGS::PLAYER_FLAG_HIDE_HELM) {
        if (player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_HIDE_HELM) {
            Players::HideHelm(player);
        } else {
            Players::ShowHelm(player);
        }
    }

    if (changed & PLAYER_FLAGS::PLAYER_FLAG_HIDE_CLOAK) {
        if (player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_HIDE_CLOAK) {
            Players::HideCloak(player);
        } else {
            Players::ShowCloak(player);
        }
    }

    if (player->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return;
    }

    if (changed & PLAYER_FLAGS::PLAYER_FLAG_GHOST) {
        Players::UpdateGhostStatus(player);
    }

    if (changed & PLAYER_FLAGS::PLAYER_FLAG_RESTING) {
        if (player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_RESTING) {
            CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_RESTING);
            CGTutorial::TriggerTutorial(TUTORIAL::TUTORIAL_HEARTHSTONES);
        }

        FrameScript_SignalEvent(SCRIPT_EVENT_PLAYER_UPDATE_RESTING, nullptr);
    }

    if (changed & PLAYER_FLAGS::PLAYER_FLAG_PVP_DESIRED) {
        const char* text;

        if (player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_PVP_DESIRED) {
            CGGameUI::DisplayError(ERR_PVP_TOGGLE_ON);
            text = FrameScript_GetText("PVP_TOGGLE_ON_VERBOSE", -1, GENDER_NOT_APPLICABLE);
        } else {
            CGGameUI::DisplayError(ERR_PVP_TOGGLE_OFF);
            text = FrameScript_GetText("PVP_TOGGLE_OFF_VERBOSE", -1, GENDER_NOT_APPLICABLE);
        }

        CGChat::AddChatMessage(text, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
    }

    if (changed & PLAYER_FLAGS::PLAYER_FLAG_PLAY_TIME_MASK) {
        FrameScript_SignalEvent(SCRIPT_EVENT_PLAYTIME_CHANGED, nullptr);
    }

    if (changed & PLAYER_FLAGS::PLAYER_FLAG_TAXI_BENCHMARK) {
        if (player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_TAXI_BENCHMARK) {
            FrameScript_SignalEvent(SCRIPT_EVENT_ENABLE_TAXI_BENCHMARK, nullptr);
        } else {
            FrameScript_SignalEvent(SCRIPT_EVENT_DISABLE_TAXI_BENCHMARK, nullptr);
        }
    }

    if (changed & PLAYER_FLAGS::PLAYER_FLAG_SPELL_RESTRICTIONS_MASK) {
        CGSpellBook::UpdateUsable();
    }

    if (changed & PLAYER_FLAGS::PLAYER_FLAG_NO_XP_GAIN) {
        if (player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_NO_XP_GAIN) {
            FrameScript_SignalEvent(SCRIPT_EVENT_DISABLE_XP_GAIN, nullptr);
        } else {
            FrameScript_SignalEvent(SCRIPT_EVENT_ENABLE_XP_GAIN, nullptr);
        }
    }

    if (changed & PLAYER_FLAGS::PLAYER_FLAG_LOW_LEVEL_RAID_ENABLED) {
        if (player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_LOW_LEVEL_RAID_ENABLED) {
            FrameScript_SignalEvent(SCRIPT_EVENT_ENABLE_LOW_LEVEL_RAID, nullptr);
        } else {
            FrameScript_SignalEvent(SCRIPT_EVENT_DISABLE_LOW_LEVEL_RAID, nullptr);
        }
    }
}

void Players::DestructActivePlayer(Player player) {
    STORM_ASSERT_FATAL(player->m_obj->m_guid == ClntObjMgrGetActivePlayer());

    if (ClntObjMgrGetPlayerType() != PLAYER_BOT) {
        if (player.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_IN_COMBAT) {
            CGGameUI::SetRegenEnabled(1);
        }

        CGGameUI::LeaveWorld();
    }

    Players::ExitAutoCombatMode(player);
    Players::s_visibleAuraEffectDisplay = 0;
    Players::s_visibleAuraEffectFlags = 0;
}

void PlayerBase::Disable(CGObject_C& object) {
    Player player = Player::Of(object);

    int32_t guildId = player.PlayerData().playerGuildid;

    if (guildId) {
        WOWGUID none = WOWGUID();

        if (!g_guildInfoCache.GetRecord(guildId, none, nullptr, nullptr, false)) {
            g_guildInfoCache.CancelCallback(player.PlayerData().playerGuildid, PlayerNameGuildCallback, player.Object());
            g_guildInfoCache.CancelCallback(player.PlayerData().playerGuildid, Players::TabardDrawCallback, player.Object());
        }
    }

    if (Units::IsActivePlayer(player)) {
        Players::UnsetActiveMirrorHandlers(player);
        CGGameUI::CancelMirrorTimers();
        CGGameUI::LeaveWorld();
    }

    CGPartyInfo::EnableMember(player, 0);
    CGRaidInfo::EnableMember(player, 0);

    if (player->m_obj->m_guid == CGPetitionInfo::m_petitionItem) {
        CGPetitionInfo::SetPetition(WOWGUID(), 0, WOWGUID());
    }

    UnitBase::Disable(object);
    PlayerDance* dance = player.State().m_dancing.m_dance;

    if (dance) {
        delete[] dance->m_moves;
        dance->m_moves = nullptr;
        delete dance;
    }

    player.State().m_dancing.m_dance = nullptr;

    if (Players::s_inspectData && Players::s_inspectData->m_guid == player->m_obj->m_guid) {
        Players::s_inspectData->m_guid = WOWGUID();
    }
}

void Players::Dying(Player player) {
    player.State().m_knowledge.m_tradeSkillLines.InternalClear(0);
    player.State().m_knowledge.m_proficiencySpells.InternalClear(0);
    player.State().m_items.m_pendingItemExpirations.Clear();

    if (!(player->m_modelFlags & OBJECT_MODEL_FLAGS::OBJECT_MODEL_FLAG_DISABLED)) {
        CGPartyInfo::EnableMember(player, 0);
        CGRaidInfo::EnableMember(player, 0);
    }

    int32_t guildId = player.PlayerData().playerGuildid;

    if (guildId) {
        WOWGUID none = WOWGUID();

        if (!g_guildInfoCache.GetRecord(guildId, none, nullptr, nullptr, false)) {
            g_guildInfoCache.CancelCallback(player.PlayerData().playerGuildid, PlayerNameGuildCallback, player.Object());
            g_guildInfoCache.CancelCallback(player.PlayerData().playerGuildid, Players::TabardDrawCallback, player.Object());
        }
    }

    if (Units::IsActivePlayer(player)) {
        Players::DestructActivePlayer(player);
    }

    PlayerDance* dance = player.State().m_dancing.m_dance;

    if (dance) {
        delete[] dance->m_moves;
        dance->m_moves = nullptr;
        delete dance;
    }

    player.State().m_dancing.m_dance = nullptr;

    // From here on it is a unit like the others.
    player->m_behaviour = &g_unitBehaviour;
    Units::Dying(player);
}

int32_t Players::XRayVisionEffectProc(WOWGUID guid, void* param) {
    Unit unit = Unit::Find(guid);

    if (!unit || !Units::UsesNpcBakedTexture(unit)) {
        return 1;
    }

    CCharacterComponent* component = unit.State().m_appearance->m_characterComponent;

    if (component) {
        component->RemoveItemBySlot(INVSLOT_HEAD);
        component->RemoveItemBySlot(INVSLOT_SHOULDER);
    }

    Units::FreeComponent(unit);
    const SpellRec* spell = static_cast<const SpellRec*>(param);

    if (!spell) {
        SErrDisplayAppFatalMessage("", "", 0);
    }

    const SpellVisualRec* visual = GetSpellVisual(spell);

    if (visual) {
        SpellVisualKitRec* kit = g_spellVisualKitDB.GetRecord(visual->m_targetImpactKit);

        if (kit) {
            PlaySpellVisuaKitData data(spell, kit, SPELL_VISUAL_KIT_TARGET_IMPACT);
            unit->PlaySpellVisualKit(data);
        }
    }

    return 1;
}

void Players::SetAFK(Player player, const char* message) {
    const char* text = message;

    if (!text || !*text) {
        text = FrameScript_GetText("DEFAULT_AFK_MESSAGE", -1, GENDER_NOT_APPLICABLE);
    }

    if (!CGChat::m_afk) {
        if (player.PlayerData().playerFlags & PLAYER_FLAGS::PLAYER_FLAG_DND) {
            CGChat::AddChatMessage(FrameScript_GetText("CLEARED_DND", -1, GENDER_NOT_APPLICABLE), CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
        }

        char buffer[3000];
        SStrPrintf(buffer, sizeof(buffer), FrameScript_GetFormat("MARKED_AFK_MESSAGE", -1, GENDER_NOT_APPLICABLE), text);
        CGChat::AddChatMessage(buffer, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
        CGChat::m_afk = 1;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_MESSAGECHAT));
    msg.Put(static_cast<uint32_t>(23));
    msg.Put(static_cast<uint32_t>(0));
    msg.PutString(text);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

bool Players::ToggleFarSight(Player player, CGObject_C* object) {
    WOWGUID farsight = Units::IsActivePlayer(player) ? player.PlayerData().m_playerFarsight : WOWGUID();
    CGObject_C* target = ClntObjMgrObjectPtr(farsight, TYPE_OBJECT, __FILE__, __LINE__);
    bool hasFarsight = Units::IsActivePlayer(player) && player.PlayerData().m_playerFarsight;

    if (hasFarsight && !target) {
        if (Spell_C_IsTargeting()) {
            Spell_C_StopTargeting();
        }

        CGGameUI::ResetCamera(WOWGUID());
        Units::SetActiveMover(Units::IsLocalClientControlled(player) ? player->m_obj->m_guid.m_guid : 0);
        CGInputControl::GetActive()->UpdatePlayer(FrameTime::s_curTimeMs, 1);
        return false;
    }

    if (target && (object || !(player.State().m_combatMode.m_combatModeFlags & COMBAT_MODE_FLAGS::COMBAT_MODE_FAR_SIGHT))) {
        if (!(player.State().m_combatMode.m_combatModeFlags & COMBAT_MODE_FLAGS::COMBAT_MODE_FAR_SIGHT)) {
            WDataStore msg;
            msg.Put(static_cast<uint32_t>(CMSG_FAR_SIGHT));
            msg.Put(static_cast<uint8_t>(1));
            msg.Finalize();
            ClientServices::Send2(&msg);
            player.State().m_combatMode.m_combatModeFlags |= COMBAT_MODE_FLAGS::COMBAT_MODE_FAR_SIGHT;
        }

        Players::SetCombatMode(player);

        if ((target->m_obj->m_type & TYPE_UNIT) && Units::IsLocalClientControlled(Unit::From(target))) {
            Units::SetActiveMover(target->m_obj->m_guid.m_guid);
            CGWorldFrame::GetActive()->SetCameraTarget(target, 0);
        } else {
            Units::SetActiveMover(Units::IsLocalClientControlled(player) ? player->m_obj->m_guid.m_guid : 0);
            CGInputControl::GetActive()->UpdatePlayer(OsGetAsyncTimeMs(), 1);
            CGWorldFrame::GetActive()->SetCameraTarget(target, 0);
        }

        CGInputControl::GetActive()->UpdatePlayer(FrameTime::s_curTimeMs, 1);
        return true;
    }

    if (player.State().m_combatMode.m_combatModeFlags & COMBAT_MODE_FLAGS::COMBAT_MODE_FAR_SIGHT) {
        player.State().m_combatMode.m_combatModeFlags &= ~COMBAT_MODE_FLAGS::COMBAT_MODE_FAR_SIGHT;
        WDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_FAR_SIGHT));
        msg.Put(static_cast<uint8_t>(0));
        msg.Finalize();
        ClientServices::Send2(&msg);
    }

    if (Spell_C_IsTargeting()) {
        Spell_C_StopTargeting();
    }

    CGGameUI::ResetCamera(WOWGUID());
    Units::SetActiveMover(Units::IsLocalClientControlled(player) ? player->m_obj->m_guid.m_guid : 0);
    CGInputControl::GetActive()->UpdatePlayer(FrameTime::s_curTimeMs, 1);
    return true;
}

void Players::ClearFarSight(Player player) {
    if (!(player.State().m_combatMode.m_combatModeFlags & COMBAT_MODE_FLAGS::COMBAT_MODE_FAR_SIGHT)) {
        return;
    }

    Players::ToggleFarSight(player, nullptr);
    CGCamera* camera = CGWorldFrame::GetActiveCamera();

    if (camera) {
        camera->PickVehicleCamera();
        Units::VehiclePassengerUpdateWorldCameraStateInstantly(player);
    }
}

float Players::GetDrunknessTurnValue(Player player) {
    int32_t drunk = player.PlayerData().inebriation;
    int32_t fakeDrunk = player.PlayerData().playerFakeInebriation;
    int32_t value = drunk > fakeDrunk ? drunk : fakeDrunk;

    if (value >= 100) {
        value = 100;
    }

    return static_cast<uint8_t>(value) * 0.01f;
}

bool Players::IsDrunk(Player player) {
    return player.PlayerData().inebriation || player.PlayerData().playerFakeInebriation;
}

bool Players::HasPvpMedal(Player player, uint32_t medal) {
    return (player.PlayerData().m_playerFieldPvpMedals & (1 << (medal - 1))) != 0;
}

bool Players::HasAuraVision(Player player, uint8_t vision) {
    return (player.PlayerData().m_auraVision & (1 << (vision - 1))) != 0;
}
