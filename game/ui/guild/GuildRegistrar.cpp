#include "game/ui/guild/GuildRegistrar.h"
#include "engine/ui/script/FrameScript.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/Types.h"
#include <cstring>
#include "engine/storm/storm.h"
#include "game/app/Client.h"
#include "game/data/names/ValidateName.h"
#include "game/data/cache/CGPetition.h"
#include "game/entities/players/Player.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/PlayerPetitions.h"
#include "game/entities/players/PlayerTalk.h"
#include "game/entities/players/Players.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include <cstdint>
#include "engine/ui/script/FrameScript_Object.h"
#include "third-party/lua-5.1/src/lua.h"
#include "third-party/lua-5.1/src/lauxlib.h"

WOWGUID CGGuildRegistrar::m_registrar;

GuildPetitionInfo CGGuildRegistrar::m_petition;

void CGGuildRegistrar::EnterWorld() {
    CGGuildRegistrar::m_petition.m_index = 0;
    CGGuildRegistrar::m_petition.m_itemID = 0;
    CGGuildRegistrar::m_petition.m_displayID = 0;
    CGGuildRegistrar::m_petition.m_cost = 0;
    CGGuildRegistrar::m_petition.m_charterType = CGPetition::STATIC_TYPE_GUILD;
    CGGuildRegistrar::m_petition.m_requiredSignatures = 0;
}

void CGGuildRegistrar::SetRegistrar(WOWGUID registrar, const GuildPetitionInfo* petition) {
    CGGameUI::SetInteractTarget(registrar);
    CGGuildRegistrar::m_petition.m_index = 0;
    CGGuildRegistrar::m_petition.m_itemID = 0;
    CGGuildRegistrar::m_petition.m_displayID = 0;
    CGGuildRegistrar::m_petition.m_cost = 0;
    CGGuildRegistrar::m_petition.m_charterType = CGPetition::STATIC_TYPE_GUILD;
    CGGuildRegistrar::m_petition.m_requiredSignatures = 0;
    CGGuildRegistrar::m_registrar = registrar;
    CGGuildRegistrar::m_petition = *petition;
    FrameScript_SignalEvent(SCRIPT_EVENT_GUILD_REGISTRAR_SHOW, nullptr);
}

void CGGuildRegistrar::CloseRegistrar() {
    if (!CGGuildRegistrar::m_registrar) {
        return;
    }

    CGGameUI::ClearInteractTarget(CGGuildRegistrar::m_registrar, 0);
    CGGuildRegistrar::m_registrar = WOWGUID();
    FrameScript_SignalEvent(SCRIPT_EVENT_GUILD_REGISTRAR_CLOSED, nullptr);
}

int32_t CGGuildRegistrar::ValidateAndReportGuildName(const char* name) {
    VALIDATE_NAME_RESULT error = ValidateGuildName(s_locale, name);

    if (!error) {
        return 1;
    }

    CGGameUI::DisplayNameError(error);
    return 0;
}

void CGGuildRegistrar::BuyGuildCharter(const char* name) {
    if (!name || !*name || !CGGuildRegistrar::m_registrar) {
        return;
    }

    Player player = ClntObjMgrGetActivePlayerObj();

    if (!player) {
        return;
    }

    if (player.PlayerData().playerGuildid) {
        CGGameUI::DisplayError(ERR_ALREADY_IN_GUILD);
        return;
    }

    if (Players::GetCoinage(player) < CGGuildRegistrar::m_petition.m_cost) {
        CGGameUI::DisplayError(ERR_NOT_ENOUGH_MONEY);
        return;
    }

    uint32_t buffer[sizeof(CGPetition) / sizeof(uint32_t)];
    memset(buffer, 0, sizeof(buffer));
    CGPetition* petition = reinterpret_cast<CGPetition*>(buffer);
    SStrCopy(petition->m_title, name, sizeof(petition->m_title));
    petition->m_muid = CGGuildRegistrar::m_petition.m_index;
    Players::BuyPetition(CGGuildRegistrar::m_registrar, petition);
}

static int32_t Script_GetGuildCharterCost(lua_State* L) {
    lua_pushnumber(L, CGGuildRegistrar::m_petition.m_cost);
    return 1;
}

static int32_t Script_CloseGuildRegistrar(lua_State* L) {
    if (CGGuildRegistrar::m_registrar) {
        CGGameUI::ClearInteractTarget(CGGuildRegistrar::m_registrar, 0);
        CGGuildRegistrar::m_registrar = WOWGUID();
        FrameScript_SignalEvent(SCRIPT_EVENT_GUILD_REGISTRAR_CLOSED, nullptr);
    }

    return 0;
}

static int32_t Script_BuyGuildCharter(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_error(L, "Usage: BuyGuildCharter(guildName)");
        return 0;
    }

    const char* name = lua_tolstring(L, 1, nullptr);
    VALIDATE_NAME_RESULT error = ValidateGuildName(s_locale, name);

    if (error) {
        CGGameUI::DisplayNameError(error);
        lua_pushnil(L);
    } else {
        CGGuildRegistrar::BuyGuildCharter(name);
        lua_pushnumber(L, 1.0);
    }

    return 1;
}

static int32_t Script_TurnInGuildCharter(lua_State* L) {
    Player player = ClntObjMgrGetActivePlayerObj();

    if (player) {
        Players::TurnInGuildCharter(player);
    }

    return 0;
}

static int32_t Script_GetTabardInfo(lua_State* L) {
    Player player = ClntObjMgrGetActivePlayerObj();

    if (player) {
        WOWGUID registrar = CGGuildRegistrar::m_registrar;
        Players::TalkToTabardVendor(player, registrar);
    }

    if (CGGuildRegistrar::m_registrar) {
        CGGameUI::ClearInteractTarget(CGGuildRegistrar::m_registrar, 0);
        CGGuildRegistrar::m_registrar = WOWGUID();
        FrameScript_SignalEvent(SCRIPT_EVENT_GUILD_REGISTRAR_CLOSED, nullptr);
    }

    return 0;
}

static FrameScript_Method s_ScriptFunctions[] = {
    { "CloseGuildRegistrar", &Script_CloseGuildRegistrar },
    { "GetGuildCharterCost", &Script_GetGuildCharterCost },
    { "BuyGuildCharter", &Script_BuyGuildCharter },
    { "TurnInGuildCharter", &Script_TurnInGuildCharter },
    { "GetTabardInfo", &Script_GetTabardInfo },
};

void GuildRegistrarRegisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_ScriptFunctions) / sizeof(s_ScriptFunctions[0]); i++) {
        FrameScript_RegisterFunction(s_ScriptFunctions[i].name, s_ScriptFunctions[i].method);
    }
}

void GuildRegistrarUnregisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_ScriptFunctions) / sizeof(s_ScriptFunctions[0]); i++) {
        FrameScript_UnregisterFunction(s_ScriptFunctions[i].name);
    }
}
