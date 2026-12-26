#include "game/ui/guild/CGTabardCreationFrame.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerGuild.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/ui/framework/GameUI.h"
#include "engine/ui/script/FrameScript.h"
#include "game/ui/framework/Types.h"
#include "game/ui/framework/ScriptEvents.h"
#include <cstdint>
#include "engine/ui/script/FrameScript_Object.h"

WOWGUID CGTabardCreationFrame::m_vendor;

void CGTabardCreationFrame::EnterWorld() {
    CGTabardCreationFrame::m_vendor = WOWGUID();
}

void CGTabardCreationFrame::Open(const WOWGUID& vendor) {
    CGTabardCreationFrame::m_vendor = vendor;
    Player player = ClntObjMgrGetActivePlayerObj();

    if (player) {
        Players::TurnOnGuildTabardPurchase(player);
    }

    CGGameUI::SetInteractTarget(vendor);
    FrameScript_SignalEvent(SCRIPT_EVENT_OPEN_TABARD_FRAME, nullptr);
}

void CGTabardCreationFrame::Close() {
    if (!CGTabardCreationFrame::m_vendor) {
        return;
    }

    Player player = ClntObjMgrGetActivePlayerObj();

    if (player) {
        Players::TurnOffGuildTabardPurchase(player);
    }

    CGGameUI::ClearInteractTarget(CGTabardCreationFrame::m_vendor, 0);
    CGTabardCreationFrame::m_vendor = WOWGUID();
    FrameScript_SignalEvent(SCRIPT_EVENT_CLOSE_TABARD_FRAME, nullptr);
}

uint32_t GuildGetTabardCost() {
    return 100000;
}

static int32_t Script_GetTabardCreationCost(lua_State* L) {
    lua_pushnumber(L, GuildGetTabardCost());
    return 1;
}

static int32_t Script_CloseTabardCreation(lua_State* L) {
    CGTabardCreationFrame::Close();
    return 0;
}

static FrameScript_Method s_ScriptFunctions[] = {
    { "CloseTabardCreation", &Script_CloseTabardCreation },
    { "GetTabardCreationCost", &Script_GetTabardCreationCost },
};

void TabardCreationRegisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_ScriptFunctions) / sizeof(s_ScriptFunctions[0]); i++) {
        FrameScript_RegisterFunction(s_ScriptFunctions[i].name, s_ScriptFunctions[i].method);
    }
}

void TabardCreationUnregisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_ScriptFunctions) / sizeof(s_ScriptFunctions[0]); i++) {
        FrameScript_UnregisterFunction(s_ScriptFunctions[i].name);
    }
}
