#include "game/ui/guild/PetitionVendor.h"
#include "engine/math/Color.h"
#include "engine/ui/script/FrameScript.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/Types.h"
#include "game/data/cache/CGPetition.h"
#include <cstring>
#include "engine/storm/storm.h"
#include "game/data/cache/DBCacheInstances.h"
#include "game/data/cache/ArenaTeamCache.h"
#include "game/data/cache/CGPetition.h"
#include "game/entities/players/Player.h"
#include "game/entities/units/Unit.h"
#include "game/entities/items/Items.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/PlayerPetitions.h"
#include "game/entities/players/Players.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/ui/pvp/ArenaTeamInfo.h"
#include "game/ui/framework/ScriptEvents.h"
#include <cstdint>
#include "engine/ui/script/FrameScript_Object.h"
#include "engine/base/CDataStore.h"
#include "game/network/client-services/ClientServices.h"
#include "game/network/Types.h"
#include "third-party/lua-5.1/src/lua.h"
#include "third-party/lua-5.1/src/lauxlib.h"
#include "engine/math/CImVector.h"
#include "game/app/Client.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/names/ValidateName.h"
WOWGUID CGPetitionVendorInfo::m_vendor;

uint32_t CGPetitionVendorInfo::m_numPetitionItems;

WOWGUID CGPetitionVendorInfo::m_petitionItem;

uint8_t CGPetitionVendorInfo::m_petitionItemSlot;

WOWGUID CGPetitionVendorInfo::m_petitionItemContainer;

GuildPetitionInfo CGPetitionVendorInfo::m_petitionItems[10];

uint32_t CGPetitionVendorInfo::m_arenaTeamSize;

uint32_t CGPetitionVendorInfo::m_arenaBackgroundColor = COLOR_WHITE_ARGB;

uint32_t CGPetitionVendorInfo::m_arenaEmblemStyle = 0xFFFFFFFF;

uint32_t CGPetitionVendorInfo::m_arenaEmblemColor = COLOR_WHITE_ARGB;

uint32_t CGPetitionVendorInfo::m_arenaBorderStyle = 0xFFFFFFFF;

uint32_t CGPetitionVendorInfo::m_arenaBorderColor = COLOR_WHITE_ARGB;


int32_t CGPetitionVendorInfo::ClickPetitionButton(WOWGUID item, WOWGUID container, uint8_t slot) {
    if (!CGPetitionVendorInfo::m_vendor) {
        return 0;
    }

    if (!item) {
        CGPetitionVendorInfo::m_petitionItem = WOWGUID();
        FrameScript_SignalEvent(SCRIPT_EVENT_PETITION_VENDOR_UPDATE, nullptr);
        return 1;
    }

    Item object = Item::Find(item);

    if (!object || !Items::IsPetition(object)) {
        return 0;
    }

    CGPetitionVendorInfo::m_petitionItem = item;
    CGPetitionVendorInfo::m_petitionItemContainer = container;
    CGPetitionVendorInfo::m_petitionItemSlot = slot;
    FrameScript_SignalEvent(SCRIPT_EVENT_PETITION_VENDOR_UPDATE, nullptr);
    return 1;
}

void CGPetitionVendorInfo::ShowPetitionList(WOWGUID vendor, const GuildPetitionInfo* petitions, uint32_t count) {
    CGGameUI::SetInteractTarget(vendor);
    CGPetitionVendorInfo::m_vendor = vendor;

    if (vendor) {
        CGPetitionVendorInfo::m_petitionItem = WOWGUID();
        FrameScript_SignalEvent(SCRIPT_EVENT_PETITION_VENDOR_UPDATE, nullptr);
    }

    if (count >= 10) {
        count = 10;
    }

    memcpy(CGPetitionVendorInfo::m_petitionItems, petitions, sizeof(GuildPetitionInfo) * count);
    CGPetitionVendorInfo::m_numPetitionItems = count;
    CGPetitionVendorInfo::m_arenaTeamSize = 0;
    CGPetitionVendorInfo::m_arenaBackgroundColor = 0xFFFFFFFF;
    CGPetitionVendorInfo::m_arenaEmblemStyle = 0xFFFFFFFF;
    CGPetitionVendorInfo::m_arenaEmblemColor = 0xFFFFFFFF;
    CGPetitionVendorInfo::m_arenaBorderStyle = 0xFFFFFFFF;
    CGPetitionVendorInfo::m_arenaBorderColor = 0xFFFFFFFF;
    FrameScript_SignalEvent(SCRIPT_EVENT_PETITION_VENDOR_SHOW, nullptr);
}

void CGPetitionVendorInfo::BuyPetition(uint32_t index, const char* name) {
    if (index >= CGPetitionVendorInfo::m_numPetitionItems || !name || !*name || !CGPetitionVendorInfo::m_vendor) {
        return;
    }

    Player player = ClntObjMgrGetActivePlayerObj();

    if (!player) {
        return;
    }

    if (CGPetitionVendorInfo::m_petitionItems[index].m_charterType == CGPetition::STATIC_TYPE_GUILD && player.PlayerData().playerGuildid) {
        CGGameUI::DisplayError(ERR_ALREADY_IN_GUILD);
        return;
    }

    if (CGPetitionVendorInfo::m_petitionItems[index].m_charterType == CGPetition::STATIC_TYPE_ARENA) {
        for (uint32_t i = 0; i < 3; i++) {
            ArenaTeam* team = CGArenaTeamInfo::GetArenaTeam(i);

            if (!team || !team->m_teamId) {
                continue;
            }

            WOWGUID none = WOWGUID();
            ArenaTeamCache* cache = g_arenaTeamCache.GetRecord(team->m_teamId, none, nullptr, nullptr, false);

            if (cache && cache->m_type == CGPetitionVendorInfo::m_petitionItems[index].m_requiredSignatures + 1) {
                CGGameUI::DisplayError(ERR_ALREADY_IN_ARENA_TEAM);
                return;
            }
        }
    }

    if (CGPetitionVendorInfo::m_petitionItems[index].m_charterType == CGPetition::STATIC_TYPE_ARENA) {
        int32_t level = player.Fields().unitFieldLevel;

        if (level != 60 && level != 70 && level != 80) {
            int32_t required = 70;

            if (level > 70 && level < 80) {
                required = 80;
            }

            CGGameUI::DisplayError(ERR_ARENA_TEAM_LEVEL_TOO_LOW_I, required);
        }
    }

    if (Players::GetCoinage(player) < CGPetitionVendorInfo::m_petitionItems[index].m_cost) {
        CGGameUI::DisplayError(ERR_NOT_ENOUGH_MONEY);
        return;
    }

    uint32_t buffer[sizeof(CGPetition) / sizeof(uint32_t)];
    memset(buffer, 0, sizeof(buffer));
    CGPetition* petition = reinterpret_cast<CGPetition*>(buffer);
    SStrCopy(petition->m_title, name, sizeof(petition->m_title));
    petition->m_muid = CGPetitionVendorInfo::m_petitionItems[index].m_index;
    Players::BuyPetition(CGPetitionVendorInfo::m_vendor, petition);
}

void PetitionVendorClose() {
    if (!CGPetitionVendorInfo::m_vendor) {
        return;
    }

    CGGameUI::ClearInteractTarget(CGPetitionVendorInfo::m_vendor, 0);
    CGPetitionVendorInfo::m_vendor = WOWGUID();
    FrameScript_SignalEvent(SCRIPT_EVENT_PETITION_VENDOR_CLOSED, nullptr);
}

void PetitionVendorItemCallback(int32_t id, const WOWGUID& guid, void* param, bool success) {
    if (success) {
        FrameScript_SignalEvent(SCRIPT_EVENT_PETITION_VENDOR_UPDATE, nullptr);
    }
}

void CGPetitionVendorInfo::EnterWorld() {
    CGPetitionVendorInfo::m_numPetitionItems = 0;
    CGPetitionVendorInfo::m_petitionItem = WOWGUID{ 0 };
}

static int32_t Script_GetNumPetitionItems(lua_State* L) {
    lua_pushnumber(L, CGPetitionVendorInfo::m_numPetitionItems);
    return 1;
}

static int32_t Script_TurnInPetition(lua_State* L) {
    if (!CGPetitionVendorInfo::m_vendor) {
        return 0;
    }

    WOWGUID item = CGPetitionVendorInfo::m_petitionItem;

    if (item) {
        CDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_TURN_IN_PETITION));
        msg.Put(item.m_guid);
        msg.Put(static_cast<uint32_t>(-1));
        msg.Put(static_cast<uint32_t>(-1));
        msg.Put(static_cast<uint32_t>(-1));
        msg.Put(static_cast<uint32_t>(-1));
        msg.Put(static_cast<uint32_t>(-1));
        msg.Finalize();
        ClientServices::Send2(&msg);
    }

    return 0;
}

static int32_t Script_GetPetitionItemInfo(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: GetPetitionItemInfo(index)");
        return 0;
    }

    uint32_t index = static_cast<uint32_t>(lua_tonumber(L, 1)) - 1;
    GuildPetitionInfo* petition;
    WOWGUID none;

    if (index < CGPetitionVendorInfo::m_numPetitionItems && (petition = &CGPetitionVendorInfo::m_petitionItems[index]) && petition->m_itemID && (none = WOWGUID(), g_itemDBCache.GetRecord(petition->m_itemID, none, PetitionVendorItemCallback, nullptr, false))) {
        char name[256];
        Items::BuildItemName(name, sizeof(name), petition->m_itemID, 0);
        lua_pushstring(L, name);
        char texture[260];
        Items::GetInventoryArtPath(texture, sizeof(texture), petition->m_displayID);
        lua_pushstring(L, texture);
        lua_pushnumber(L, petition->m_cost);
        return 3;
    }

    lua_pushnil(L);
    lua_pushnil(L);
    lua_pushnumber(L, 0.0);
    return 3;
}

static int32_t Script_ClickPetitionButton(lua_State* L) {
    WOWGUID item;
    WOWGUID container;
    uint32_t slot;
    CGGameUI::GetCursorItem(item, container, slot);
    WOWGUID previous = CGPetitionVendorInfo::m_petitionItem;
    WOWGUID previousContainer = CGPetitionVendorInfo::m_petitionItemContainer;
    uint8_t previousSlot = CGPetitionVendorInfo::m_petitionItemSlot;

    if (CGPetitionVendorInfo::ClickPetitionButton(item, container, slot)) {
        CGGameUI::ClearCursor(0, 1);

        if (previous) {
            CGGameUI::SetCursorItem(previous, previousContainer, previousSlot, 1, 0, 1);
        }
    }

    return 0;
}

static int32_t Script_ClosePetitionVendor(lua_State* L) {
    if (CGPetitionVendorInfo::m_vendor) {
        CGGameUI::ClearInteractTarget(CGPetitionVendorInfo::m_vendor, 0);
        CGPetitionVendorInfo::m_vendor = WOWGUID();
        FrameScript_SignalEvent(SCRIPT_EVENT_PETITION_VENDOR_CLOSED, nullptr);
    }

    return 0;
}

static int32_t Script_BuyPetition(lua_State* L) {
    if (!lua_isnumber(L, 1) || !lua_isstring(L, 2)) {
        luaL_error(L, "Usage: BuyPetition(index, name)");
        return 0;
    }

    uint32_t index = static_cast<uint32_t>(lua_tonumber(L, 1)) - 1;
    const char* name = lua_tolstring(L, 2, nullptr);
    VALIDATE_NAME_RESULT error = ValidateGuildName(s_locale, name);

    if (error) {
        CGGameUI::DisplayNameError(error);
        lua_pushnil(L);
    } else {
        CGPetitionVendorInfo::BuyPetition(index, name);
        lua_pushnumber(L, 1.0);
    }

    return 1;
}

static int32_t Script_TurnInArenaPetition(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: TurnInArenaPetition(teamSize)");
        return 0;
    }

    if (!CGPetitionVendorInfo::m_vendor) {
        return 0;
    }

    uint32_t background = 0xFFFFFFFF;
    uint32_t emblemColor = COLOR_WHITE_ARGB;
    uint32_t borderStyle = 0xFFFFFFFF;
    uint32_t emblemStyle;
    uint32_t borderColor;
    uint32_t teamSize = static_cast<uint32_t>(lua_tonumber(L, 1));
    uint32_t i = 2;

    while (lua_isnumber(L, i)) {
        if (++i > 12) {
            break;
        }
    }

    if (i > 12) {
        CImVector color = CImVector(0, 0, 0, 0);
        FrameScript_GetColorNoAlpha(L, 2, color);
        background = *reinterpret_cast<uint32_t*>(&color);
        emblemStyle = static_cast<int32_t>(lua_tonumber(L, 5));
        FrameScript_GetColorNoAlpha(L, 6, color);
        emblemColor = *reinterpret_cast<uint32_t*>(&color);
        borderStyle = static_cast<int32_t>(lua_tonumber(L, 9));
        FrameScript_GetColorNoAlpha(L, 10, color);
        borderColor = *reinterpret_cast<uint32_t*>(&color);
    } else {
        emblemStyle = background;
        borderColor = background;
    }

    CGPetitionVendorInfo::m_arenaTeamSize = teamSize;
    CGPetitionVendorInfo::m_arenaBackgroundColor = background;
    CGPetitionVendorInfo::m_arenaEmblemStyle = emblemStyle;
    CGPetitionVendorInfo::m_arenaEmblemColor = emblemColor;
    CGPetitionVendorInfo::m_arenaBorderStyle = borderStyle;
    CGPetitionVendorInfo::m_arenaBorderColor = borderColor;
    Player player = ClntObjMgrGetActivePlayerObj();

    if (player) {
        Players::TurnInArenaCharter(player, 1);
    }

    return 0;
}

static int32_t Script_HasFilledPetition(lua_State* L) {
    Player player = ClntObjMgrGetActivePlayerObj();

    if (player && Players::TurnInArenaCharter(player, 0)) {
        lua_pushnumber(L, 1.0);
        return 1;
    }

    lua_pushnil(L);
    return 1;
}

static FrameScript_Method s_ScriptFunctions[] = {
    { "ClosePetitionVendor", &Script_ClosePetitionVendor },
    { "GetNumPetitionItems", &Script_GetNumPetitionItems },
    { "GetPetitionItemInfo", &Script_GetPetitionItemInfo },
    { "BuyPetition", &Script_BuyPetition },
    { "ClickPetitionButton", &Script_ClickPetitionButton },
    { "TurnInPetition", &Script_TurnInPetition },
    { "TurnInArenaPetition", &Script_TurnInArenaPetition },
    { "HasFilledPetition", &Script_HasFilledPetition },
};

void PetitionVendorRegisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_ScriptFunctions) / sizeof(s_ScriptFunctions[0]); i++) {
        FrameScript_RegisterFunction(s_ScriptFunctions[i].name, s_ScriptFunctions[i].method);
    }
}

void PetitionVendorUnregisterScriptFunctions() {
    for (uint32_t i = 0; i < sizeof(s_ScriptFunctions) / sizeof(s_ScriptFunctions[0]); i++) {
        FrameScript_UnregisterFunction(s_ScriptFunctions[i].name);
    }
}
