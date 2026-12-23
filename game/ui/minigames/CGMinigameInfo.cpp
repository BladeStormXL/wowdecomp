#include "game/ui/minigames/CGMinigameInfo.h"
#include "engine/base/CDataStore.h"
#include "engine/ui/script/FrameScript.h"
#include "game/ui/minigames/Minigame_c.h"
#include "game/ui/framework/Types.h"
#include "game/network/client-services/ClientServices.h"
#include <cstdint>
#include "engine/ui/script/FrameScript_Object.h"
#include "third-party/lua-5.1/src/lua.h"
#include "third-party/lua-5.1/src/lauxlib.h"

CMinigame_C* CGMinigameInfo::m_minigame;

void CGMinigameInfo::InitializeGame() {
    ClientServices::SetMessageHandler(SMSG_MINIGAME_SETUP, Packet_SMSG_MINIGAME_SETUP, nullptr);
    ClientServices::SetMessageHandler(SMSG_MINIGAME_STATE, Packet_SMSG_MINIGAME_STATE, nullptr);
}

void CGMinigameInfo::ShutdownGame() {
    ClientServices::ClearMessageHandler(SMSG_MINIGAME_SETUP);
    ClientServices::ClearMessageHandler(SMSG_MINIGAME_STATE);
}

int32_t Packet_SMSG_MINIGAME_STATE(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    if (CGMinigameInfo::m_minigame) {
        CGMinigameInfo::m_minigame->UpdateState(msg);
    }

    FrameScript_SignalEvent(SCRIPT_EVENT_MINIGAME_UPDATE, nullptr);
    return 1;
}

void CGMinigameInfo::LeaveWorld() {
    if (CGMinigameInfo::m_minigame) {
        delete CGMinigameInfo::m_minigame;
        CGMinigameInfo::m_minigame = nullptr;
    }
}

int32_t Packet_SMSG_MINIGAME_SETUP(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint64_t guid;
    uint8_t type;
    msg->Get(guid);
    msg->Get(type);

    if (CGMinigameInfo::m_minigame) {
        delete CGMinigameInfo::m_minigame;
        CGMinigameInfo::m_minigame = nullptr;
    }

    CGMinigameInfo::m_minigame = CMinigame_C::CreateMinigame(static_cast<MINIGAME_TYPE>(type), guid);

    // A kind of game the client does not have gives no game.
    if (!CGMinigameInfo::m_minigame) {
        return 1;
    }

    CGMinigameInfo::m_minigame->UpdateSetup(msg);
    FrameScript_SignalEvent(SCRIPT_EVENT_START_MINIGAME, nullptr);
    FrameScript_SignalEvent(SCRIPT_EVENT_MINIGAME_UPDATE, nullptr);
    return 1;
}

static const char* s_minigameNames[] = { "TicTacToe", nullptr };

static int32_t Script_GetMinigameType(lua_State* L) {
    CMinigame_C* minigame = CGMinigameInfo::m_minigame;

    // The native name table is indexed by type without the -1, so TicTacToe yields nil.
    if (minigame && minigame->m_type == MINIGAME_TICTACTOE) {
        lua_pushstring(L, s_minigameNames[minigame->m_type]);
        return 1;
    }

    lua_pushnil(L);
    return 1;
}

static int32_t Script_MakeMinigameMove(lua_State* L) {
    if (!lua_isnumber(L, 1) || !lua_isnumber(L, 2)) {
        luaL_error(L, "Usage: MakeMinigameMove(moveType, param)");
        return 0;
    }

    uint8_t moveType = static_cast<int32_t>(lua_tonumber(L, 1) - 1.0);
    double param = lua_tonumber(L, 2);

    if (CGMinigameInfo::m_minigame) {
        CGMinigameInfo::m_minigame->MakeMove(moveType, static_cast<int32_t>(param - 1.0));
    }

    return 0;
}

static int32_t Script_GetMinigameState(lua_State* L) {
    return CGMinigameInfo::m_minigame ? CGMinigameInfo::m_minigame->PushStateToLua(L) : 0;
}

static FrameScript_Method s_ScriptFunctions[] = {
    { "GetMinigameType", &Script_GetMinigameType },
    { "MakeMinigameMove", &Script_MakeMinigameMove },
    { "GetMinigameState", &Script_GetMinigameState },
};

void MinigameInfoRegisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_ScriptFunctions) / sizeof(s_ScriptFunctions[0]); i++) {
        FrameScript_RegisterFunction(s_ScriptFunctions[i].name, s_ScriptFunctions[i].method);
    }
}

void MinigameInfoUnregisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_ScriptFunctions) / sizeof(s_ScriptFunctions[0]); i++) {
        FrameScript_UnregisterFunction(s_ScriptFunctions[i].name);
    }
}
