#include "game/entities/players/PlayerStance.h"
#include <cstdint>
#include <windows.h>
#include "engine/base/CDataStore.h"
#include "engine/console/IConsole.h"
#include "engine/math/C3Vector.h"
#include "engine/platform/TimeManager.h"
#include "engine/storm/storm.h"
#include "game/app/Client.h"
#include "game/data/db2/Animations.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/DanceMovesRec.h"
#include "game/data/records/EmotesTextRec.h"
#include "game/data/records/SpellRec.h"
#include "game/data/records/SpellVisualKitRec.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/objects/Object_C.h"
#include "game/entities/objects/Types.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerBehaviour.h"
#include "game/entities/players/PlayerCombat.h"
#include "game/entities/players/PlayerSpells.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/units/Types.h"
#include "game/entities/units/Unit.h"
#include "game/entities/units/UnitAnimation.h"
#include "game/entities/units/UnitFight.h"
#include "game/entities/units/UnitInteraction.h"
#include "game/entities/units/UnitMotion.h"
#include "game/entities/units/UnitMount.h"
#include "game/entities/units/UnitMoves.h"
#include "game/entities/units/UnitNames.h"
#include "game/entities/units/UnitWeapons.h"
#include "game/entities/units/Units.h"
#include "game/network/Types.h"
#include "game/network/client-services/ClientServices.h"
#include "game/network/connection/WDataStore.h"
#include "game/sound/SoundInterface2.h"
#include "game/spells/SpellEnums.h"
#include "game/ui/character/BarberShop.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/Types.h"
#include "game/ui/group/PartyFrame.h"
#include "game/ui/input/InputControl.h"

void Players::ChangeStandState(Player player, UNITSTANDSTATE standState) {
    STORM_ASSERT_FATAL(standState < UNIT_NUMSTANDSTATES);

    if (player->m_obj->m_guid != ClntObjMgrGetActivePlayer()) {
        return;
    }

    if (Units::IsMounted(player)) {
        return;
    }

    CGUnitData* unit = &player.Fields();

    if ((unit->unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_ON_TAXI) || unit->unitFieldHealth <= 0 || (unit->unitFieldFlags2 & UNIT_FLAGS2::UNIT_FLAG2_FEIGN_DEATH) || Units::IsInVehicle(player) || (player.State().m_animation.m_animFlags & UNIT_ANIM_FLAGS::UNIT_ANIM_FLAG_CASTING) || player.State().m_spells.m_castSpellId || !Units::IsLocalClientControlled(player)) {
        return;
    }

    if (player.Fields().unitChannelSpell) {
        SpellRec spellRec;
        g_spellDB.GetRecord(player.Fields().unitChannelSpell, &spellRec);

        if (!(spellRec.m_attributes & SPELL_ATTR0::SPELL_ATTR0_ALLOW_WHILE_SITTING)) {
            return;
        }
    }

    uint32_t moveFlags = player.State().m_movement->m_flags;

    if ((moveFlags & MOVEMENTFLAG_TURN_MASK) && (standState == UNIT_SLEEPING || standState == UNIT_SITTING)) {
        return;
    }

    if ((standState != UNIT_STANDING) && (moveFlags & MOVEMENTFLAG_LOCOMOTION_MASK)) {
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_STAND_STATE_CHANGE));
    msg.Put(static_cast<uint32_t>(standState));
    msg.Finalize();
    ClientServices::Send2(&msg);
    Units::UpdateClientStandState(player, standState);
}

void Players::SetClientStandState(Player player, UNITSTANDSTATE standState) {
    STORM_ASSERT_FATAL(player->m_obj->m_guid == ClntObjMgrGetActivePlayer());

    if (player.State().m_clientStandState == standState) {
        return;
    }

    player.State().m_clientStandState = standState;

    if ((standState == UNIT_STANDING)) {
        CGInputControl::GetActive()->UpdatePlayer(OsGetAsyncTimeMs(), 1);
    } else {
        if (Units::IsLooting(player)) {
            CGGameUI::CloseLoot(true, true, false);
        }

        if (Units::IsInMelee(player)) {
            Players::SetCombatMode(player);
        }

        if (standState >= UNIT_FIRSTCHAIRSIT && standState <= UNIT_LASTCHAIRSIT) {
            return;
        }
    }

    if (CGBarberShop::IsEnabled()) {
        CGBarberShop::DisableBarberShop();
    }
}

UNITSTANDSTATE PlayerBase::GetClientStandState(const CGObject_C& object) {
    Player player = Player::Of(object);

    if (Units::IsActivePlayer(player)) {
        return player.State().m_clientStandState;
    }

    return static_cast<UNITSTANDSTATE>(player.Fields().standState);
}

int32_t Packet_SMSG_EMOTE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t emote;
    WOWGUID guid;
    msg->Get(emote);
    msg->Get(guid.m_guid);
    Unit unit = Unit::Find(guid);

    if (unit && unit.Fields().standState != UNIT_SLEEPING && !(unit.State().m_movement->m_flags & MOVEMENTFLAG_SWIMMING)) {
        Units::PlayEmoteAnimation(unit, emote);
    }

    return 1;
}

static uint32_t s_textEmoteStandStates = 0x10B;

void Players::SendTextEmote(Player player, const EmotesTextRec* emote, WOWGUID target) {
    if (!emote || (player.Fields().unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_POSSESSED)) {
        return;
    }

    const EmoteRow* rec = Emotes::Find(emote->m_emoteID);

    if (!rec) {
        return;
    }

    int32_t standUp;

    if (!Units::CanPlayEmote(player, *rec, 1, &standUp)) {
        return;
    }

    if (standUp && Units::IsClientControlled(player)) {
        CGGameUI::DisplayError(ERR_NOEMOTEWHILERUNNING);
        return;
    }

    if (Units::GetClientStandState(player) == UNIT_SLEEPING && Emotes::ProcedureOf(*rec) != EMOTESPECPROC_STANDSTATEHANDLER) {
        return;
    }

    if (target == player->m_obj->m_guid) {
        target = WOWGUID();
    }

    Units::SetSheatheState(player, WEAPONMODE_SHEATHEDMODE, TRUE, FALSE);

    if (Emotes::ProcedureOf(*rec) == EMOTESPECPROC_STANDSTATEHANDLER && ((1 << rec->specProcParam) & s_textEmoteStandStates)) {
        Players::ChangeStandState(player, static_cast<UNITSTANDSTATE>(rec->specProcParam));
    } else if ((Emotes::AnimationOf(*rec) || rec->visualKitId) && Units::CanPlayEmoteAnim(player)) {
        if (Emotes::AnimationOf(*rec)) {
            Units::PlayBaseAnimation(player, Emotes::AnimationOf(*rec), ANIM_PLAY_FLAGS::PLAY_NONE);
        }

        Units::ShowEmoteKitOnce(player, *rec);
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_SEND_TEXT_EMOTE));
    msg.Put(static_cast<uint32_t>(emote->m_ID));
    uint32_t sound;

    if (player.Fields().unitFieldNativedisplayid == player.Fields().unitFieldDisplayid) {
        sound = SI2::GetTextEmoteSoundIndex(emote->m_ID, player.Fields().raceID, player.Fields().sex);
    } else {
        uint32_t sex = Units::GetDisplaySex(player);
        uint32_t race = Units::GetDisplayRace(player);
        sound = SI2::GetTextEmoteSoundIndex(emote->m_ID, race, sex);
    }

    msg.Put(sound);
    msg.Put(target.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void Players::StopDance(Player player) {
    PlayerDance* dance = player.State().m_dancing.m_dance;

    if (dance) {
        delete[] dance->m_moves;
        dance->m_moves = nullptr;
        delete dance;
    }

    player.State().m_dancing.m_dance = nullptr;
}

void Players::Dance(Player player) {
    PlayerDance* dance = player.State().m_dancing.m_dance;

    if (!dance) {
        return;
    }

    int32_t index = player.State().m_dancing.m_danceMoveIndex;

    if (index >= 0 && index < dance->m_count) {
        DanceMovesRec* move = g_danceMovesDB.GetRecord(dance->m_moves[index]);

        if (move) {
            Players::PlayDanceMove(player, move);
        } else {
            char text[512];
            SStrPrintf(text, sizeof(text), "ERROR! danceMovesDB does not have record id %d", dance->m_moves[index]);
            ConsoleWrite(text, ERROR_COLOR);
        }

        return;
    }

    delete[] dance->m_moves;
    dance->m_moves = nullptr;
    delete dance;
    player.State().m_dancing.m_dance = nullptr;

    WDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_STOP_DANCE));
    msg.Put(static_cast<uint8_t>(0));
    msg.Finalize();
    ClientServices::Send2(&msg);
    Units::UpdateBaseAnimation(player, ANIM_PLAY_FLAGS::PLAY_NONE, ANIM_SELECTION_FLAGS::ALL);
}

void Players::StartDance(Player player, PlayerDance* dance) {
    STORM_ASSERT_FATAL(!player.State().m_dancing.m_dance);

    player.State().m_dancing.m_dance = dance;
    player.State().m_dancing.m_danceMoveIndex = dance->m_start;
    Players::Dance(player);
}

void Players::DanceMoveComplete(Player player) {
    if (Units::IsActivePlayer(player)) {
        WDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_SYNC_DANCE));
        msg.Finalize();
        ClientServices::Send2(&msg);
    }

    player.State().m_dancing.m_danceMoveIndex++;
    Players::Dance(player);
}

static int32_t DanceTimerCallback(const void* data, uint64_t guid, void* param) {
    Player player = Player::Find(WOWGUID{ guid });

    if (player) {
        Players::DanceMoveComplete(player);
    }

    return 1;
}

void Players::PlayDanceMove(Player player, const DanceMovesRec* move) {
    switch (move->m_type) {
        case DANCE_MOVE_ANIMATION:
            Units::PlayBaseAnimation(player, move->m_param, ANIM_PLAY_FLAGS::PLAY_NONE);
            break;

        case DANCE_MOVE_SPELL_VISUAL_KIT: {
            SpellVisualKitRec* kit = g_spellVisualKitDB.GetRecord(move->m_param);

            if (kit) {
                PlaySpellVisuaKitData data(nullptr, kit, SPELL_VISUAL_KIT_CAST);
                player->PlaySpellVisualKit(data);
            }

            break;
        }

        case DANCE_MOVE_SOUND_KIT: {
            C3Vector position = player->GetPosition();
            Player other = ClntObjMgrGetActivePlayerObj();

            if (other && (CGPartyInfo::IsMember(player->m_obj->m_guid) || other.Fields().unitFieldTarget == player->m_obj->m_guid || ClntObjMgrGetActivePlayer() == player->m_obj->m_guid)) {
                SI2::PlaySoundKit(move->m_param, &position, nullptr, nullptr, 0, nullptr, 1, 0);
            }

            Players::DanceMoveComplete(player);
            break;
        }

        case DANCE_MOVE_HOLD:
        case DANCE_MOVE_REPEAT: {
            ClientSetTimer(1000 * move->m_param, DanceTimerCallback, player->m_obj->m_guid.m_guid, nullptr);

            if (move->m_type == DANCE_MOVE_REPEAT) {
                // A repeat plays the move before it again: there must be one, and it must be a move that plays.
                PlayerDance* dance = player.State().m_dancing.m_dance;
                int32_t index = player.State().m_dancing.m_danceMoveIndex;
                DanceMovesRec* previous = dance && index > 0 && index < dance->m_count ? g_danceMovesDB.GetRecord(dance->m_moves[index - 1]) : nullptr;

                if (previous && previous->m_type != DANCE_MOVE_REPEAT && previous->m_type != DANCE_MOVE_HOLD) {
                    Players::PlayDanceMove(player, previous);
                }
            }

            break;
        }

        default:
            break;
    }
}

void Players::DanceMoveAnimComplete(Player player) {
    PlayerDance* dance = player.State().m_dancing.m_dance;

    if (!dance) {
        return;
    }

    int32_t index = player.State().m_dancing.m_danceMoveIndex;
    DanceMovesRec* move = index >= 0 && index < dance->m_count ? g_danceMovesDB.GetRecord(dance->m_moves[index]) : nullptr;
    DanceMovesRec* previous = move && move->m_type == DANCE_MOVE_REPEAT && index > 0 ? g_danceMovesDB.GetRecord(dance->m_moves[index - 1]) : nullptr;

    if (previous && previous->m_type != DANCE_MOVE_REPEAT && previous->m_type != DANCE_MOVE_HOLD) {
        Players::PlayDanceMove(player, previous);
    } else {
        Players::DanceMoveComplete(player);
    }
}
