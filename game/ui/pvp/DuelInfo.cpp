#include "game/ui/pvp/DuelInfo.h"
#include "game/entities/units/UnitNames.h"
#include "engine/ui/script/FrameScript.h"
#include "game/ui/framework/Types.h"
#include "game/network/client-services/ClientServices.h"
#include <cstdint>
#include "engine/base/CDataStore.h"
#include "engine/storm/storm.h"
#include "engine/event/Event.h"
#include "game/app/Client.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/chat/ChatFrame.h"
#include <windows.h>
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/network/Types.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/ui/social/FriendList.h"
#include "engine/ui/script/FrameScript_Object.h"
#include <cfloat>
#include "engine/ui/xml/LoadXML.h"
#include "game/ui/abilities/SpellBookFrame.h"
#include "game/spells/Spell_C.h"

static WOWGUID s_duelArbiter;

WOWGUID CGDuelInfo::m_dueler;

static uint32_t s_countdown;

static uint32_t s_countdownTimer;

int32_t Packet_SMSG_DUEL_COUNTDOWN(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t countdown;
    msg->Get(countdown);
    s_countdown = countdown / 1000;

    // Less than a second is nothing to count down.
    if (!s_countdown) {
        return 1;
    }

    CGDuelInfo::ProcessCountdown(nullptr, nullptr);
    return 1;
}

int32_t Packet_SMSG_DUEL_COMPLETE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint8_t completed;
    msg->Get(completed);

    if (s_duelArbiter) {
        if (!completed) {
            CGGameUI::DisplayError(ERR_DUEL_CANCELLED);
        }

        s_duelArbiter = WOWGUID();
        FrameScript_SignalEvent(SCRIPT_EVENT_DUEL_FINISHED, nullptr);
    }

    if (s_countdownTimer) {
        ClientKillTimer(s_countdownTimer, CGDuelInfo::ProcessCountdown, "ProcessCountdown");
        s_countdownTimer = 0;
    }

    CGDuelInfo::m_dueler = WOWGUID();
    return 1;
}

int32_t Packet_SMSG_DUEL_WINNER(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint8_t retreat;
    char winner[48];
    char loser[48];
    msg->Get(retreat);
    msg->GetString(winner, sizeof(winner));
    msg->GetString(loser, sizeof(loser));
    const char* format;

    if (retreat) {
        format = FrameScript_GetFormat("DUEL_WINNER_RETREAT", -1, GENDER_NOT_APPLICABLE);
    } else {
        format = FrameScript_GetFormat("DUEL_WINNER_KNOCKOUT", -1, GENDER_NOT_APPLICABLE);
    }

    char buffer[3000];
    SStrPrintf(buffer, sizeof(buffer), format, winner, loser);
    CGChat::AddChatMessage(buffer, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
    return 1;
}

void CGDuelInfo::AcceptDuel() {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_DUEL_ACCEPTED));
    msg.Put(s_duelArbiter.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

void CGDuelInfo::CancelDuel() {
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_DUEL_CANCELLED));
    msg.Put(s_duelArbiter.m_guid);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

int32_t Packet_SMSG_DUEL_REQUESTED(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    msg->Get(s_duelArbiter.m_guid);
    WOWGUID requester;
    msg->Get(requester.m_guid);

    if (requester == ClntObjMgrGetActivePlayer()) {
        CGGameUI::DisplayError(ERR_DUEL_REQUESTED);
        CGDuelInfo::AcceptDuel();
        return 1;
    }

    if (FriendList::s_friendList->IsIgnored(requester, true)) {
        CGDuelInfo::CancelDuel();
        s_duelArbiter = WOWGUID();
        return 1;
    }

    Player player = Player::Find(requester);

    if (player) {
        FrameScript_SignalEvent(SCRIPT_EVENT_DUEL_REQUESTED, "%s", Units::GetUnitName(player, nullptr, 1));
    }

    CGDuelInfo::m_dueler = requester;
    return 1;
}

void CGDuelInfo::InitializeGame() {
    ClientServices::SetMessageHandler(SMSG_DUEL_REQUESTED, Packet_SMSG_DUEL_REQUESTED, nullptr);
    ClientServices::SetMessageHandler(SMSG_DUEL_OUT_OF_BOUNDS, Packet_SMSG_DUEL_OUTOFBOUNDS, nullptr);
    ClientServices::SetMessageHandler(SMSG_DUEL_IN_BOUNDS, Packet_SMSG_DUEL_INBOUNDS, nullptr);
    ClientServices::SetMessageHandler(SMSG_DUEL_COUNTDOWN, Packet_SMSG_DUEL_COUNTDOWN, nullptr);
    ClientServices::SetMessageHandler(SMSG_DUEL_COMPLETE, Packet_SMSG_DUEL_COMPLETE, nullptr);
    ClientServices::SetMessageHandler(SMSG_DUEL_WINNER, Packet_SMSG_DUEL_WINNER, nullptr);
}

int32_t CGDuelInfo::ProcessCountdown(const void* data, void* param) {
    char buffer[3000];
    SStrPrintf(buffer, sizeof(buffer), FrameScript_GetFormat("DUEL_COUNTDOWN", -1, GENDER_NOT_APPLICABLE), s_countdown);
    CGChat::AddChatMessage(buffer, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);

    if (--s_countdown) {
        s_countdownTimer = ClientSetTimer(1000, CGDuelInfo::ProcessCountdown, nullptr);
    } else {
        s_countdownTimer = 0;
    }

    return 1;
}

int32_t Packet_SMSG_DUEL_OUTOFBOUNDS(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    FrameScript_SignalEvent(SCRIPT_EVENT_DUEL_OUTOFBOUNDS, nullptr);
    return 1;
}

int32_t Packet_SMSG_DUEL_INBOUNDS(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    FrameScript_SignalEvent(SCRIPT_EVENT_DUEL_INBOUNDS, nullptr);
    return 1;
}

void CGDuelInfo::ShutdownGame() {
    ClientServices::ClearMessageHandler(SMSG_DUEL_REQUESTED);
    ClientServices::ClearMessageHandler(SMSG_DUEL_OUT_OF_BOUNDS);
    ClientServices::ClearMessageHandler(SMSG_DUEL_IN_BOUNDS);
    ClientServices::ClearMessageHandler(SMSG_DUEL_COUNTDOWN);
    ClientServices::ClearMessageHandler(SMSG_DUEL_COMPLETE);
    ClientServices::ClearMessageHandler(SMSG_DUEL_WINNER);
}

void CGDuelInfo::LeaveWorld() {
    s_duelArbiter = WOWGUID();

    if (s_countdownTimer) {
        ClientKillTimer(s_countdownTimer, CGDuelInfo::ProcessCountdown, "ProcessCountdown");
        s_countdownTimer = 0;
    }
}

static int32_t Script_StartDuel(lua_State* L) {
    int32_t exact = StringToBOOL(L, 2, 0);
    WOWGUID guid = CGGameUI::ClosestObjectMatch(lua_tolstring(L, 1, nullptr), TYPE_PLAYER, UNIT_TARGET_ANY, exact, FLT_MAX, 0);

    if (guid) {
        Spell_C::CastSpell(CGSpellBook::m_duelSpell, nullptr, guid, false);
        CGDuelInfo::m_dueler = guid;
    }

    return 0;
}

static int32_t Script_AcceptDuel(lua_State* L) {
    CGDuelInfo::AcceptDuel();
    return 0;
}

static int32_t Script_CancelDuel(lua_State* L) {
    CGDuelInfo::CancelDuel();
    return 0;
}

static FrameScript_Method s_ScriptFunctions[] = {
    { "StartDuel", &Script_StartDuel },
    { "AcceptDuel", &Script_AcceptDuel },
    { "CancelDuel", &Script_CancelDuel },
};

void DuelInfoRegisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_ScriptFunctions) / sizeof(s_ScriptFunctions[0]); i++) {
        FrameScript_RegisterFunction(s_ScriptFunctions[i].name, s_ScriptFunctions[i].method);
    }
}

void DuelInfoUnregisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_ScriptFunctions) / sizeof(s_ScriptFunctions[0]); i++) {
        FrameScript_UnregisterFunction(s_ScriptFunctions[i].name);
    }
}
