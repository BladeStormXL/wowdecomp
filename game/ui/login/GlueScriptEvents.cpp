#include "game/ui/login/GlueMgr.h"
#include <cstdint>
#include <cstdio>
#include "engine/base/Coordinate.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/blizzard-core/streaming/Streaming.h"
#include "engine/console/ConsoleVar.h"
#include "engine/console/IConsole.h"
#include "engine/ui/frames/CSimpleTop.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/ui/script/FrameScript_Object.h"
#include "engine/ui/xml/LoadXML.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/platform/Processor.h"
#include "engine/platform/System.h"
#include "engine/services/AsyncFile.h"
#include "engine/graphics/shader-effects/ShadowCache.h"
#include "engine/storm/storm.h"
#include "third-party/lua-5.1/src/lauxlib.h"
#include "third-party/lua-5.1/src/lua.h"
#include "game/app/Client.h"
#include "game/app/console/ConsoleClient.h"
#include "game/data/dbc/DBClient.h"
#include "game/ui/login/CGlueMgr.h"
#include "game/network/Types.h"
#include "game/sound/SoundInterface2.h"
#include "game/ui/framework/AddOns.h"
#include "game/network/login/Login.h"
#include "game/network/connection/WDataStore.h"
#include "game/network/client-services/ClientServices.h"
#include "game/app/console/ConsoleDevice.h"
#include "game/network/connection/RealmConnection.h"
#include "engine/graphics/screen/Scrn.h"
#include "engine/event/Event.h"
#include "game/data/names/DeclinedNames.h"
#include "game/data/names/ValidateName.h"
#include "game/ui/character-select/CharacterSelection.h"
#include "game/network/login/BattlenetLogin.h"
#include "game/network/client-services/AccountData.h"
#include "GameVersion.h"
#include "ClientVersion.h"

int32_t Script_GetLocale(lua_State* L);
int32_t Script_PlayCreditsMusic(lua_State* L);
int32_t Script_PatchDownloadProgress(lua_State* L);
int32_t Script_GetAddOnEnableState(lua_State* L);
int32_t Script_ResetAddOns(lua_State* L);
int32_t Script_GetBillingTimeRemaining(lua_State* L);
int32_t Script_GetBillingPlan(lua_State* L);
int32_t Script_GetBillingTimeRested(lua_State* L);
int32_t Script_IsLinuxClient(lua_State* L);
int32_t Script_RestoreVideoResolutionDefaults(lua_State* L);
int32_t Script_RestoreVideoEffectsDefaults(lua_State* L);
int32_t Script_RestoreVideoStereoDefaults(lua_State* L);

static int32_t Script_GetBuildInfo(lua_State* L) {
    lua_pushstring(L, FrameScript_GetText("VERSION", -1, GENDER_NOT_APPLICABLE));
    lua_pushstring(L, FrameScript_GetText("RELEASE_BUILD", -1, GENDER_NOT_APPLICABLE));
    lua_pushstring(L, CLIENT_NAME " " CLIENT_BUILD_STRING);
    lua_pushstring(L, CLIENT_COMMIT);
    lua_pushstring(L, CLIENT_DATE);
    return 5;
}

static int32_t Script_SetSavedAccountName(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_error(L, "Usage: SetSavedAccountName(\"accountName\")");
        return 0;
    }

    g_accountNameVar->Set(lua_tolstring(L, 1, nullptr), true, false, false, true);
    return 0;
}

static int32_t Script_GetUsesToken(lua_State* L) {
    lua_pushboolean(L, g_accountUsesTokenVar->m_intValue);
    return 1;
}

static int32_t Script_SetUsesToken(lua_State* L) {
    if (lua_type(L, 1) != LUA_TBOOLEAN) {
        luaL_error(L, "Usage: SetUsesToken( 0 | 1 )");
        return 0;
    }

    g_accountUsesTokenVar->Set(lua_toboolean(L, 1), true, false, false, true);
    return 0;
}

static int32_t Script_SetSavedAccountList(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_error(L, "Usage: SetSavedAccountList(\"accountList\")");
        return 0;
    }

    g_accountListVar->Set(lua_tolstring(L, 1, nullptr), true, false, false, true);
    return 0;
}

static int32_t Script_SetCurrentScreen(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_error(L, "Usage: SetCurrentScreen(\"screen\")");
        return 0;
    }

    CGlueMgr::UpdateCurrentScreen(lua_tolstring(L, 1, nullptr));

    if (!Blizzard::Streaming::IsStreamingMode()) {
        AsyncFileReadWaitAll();
    }

    return 0;
}

static int32_t Script_QuitGame(lua_State* L) {
    CGlueMgr::QuitGame();
    return 0;
}

static int32_t Script_PlayGlueMusic(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_error(L, "Usage: PlayGlueMusic(\"filename\")");
        return 0;
    }

    SI2::StartGlueMusic(lua_tolstring(L, 1, nullptr));
    return 0;
}

static int32_t Script_PlayGlueAmbience(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_error(L, "Usage: PlayGlueAmbience(\"sound name\", \"(optional)fade in time\")");
        return 0;
    }

    float fadeInTime = lua_isnumber(L, 2) ? static_cast<float>(lua_tonumber(L, 2)) : -1.0f;
    SI2::StartGlueAmbience(lua_tolstring(L, 1, nullptr), fadeInTime);
    return 0;
}

static int32_t Script_StopGlueAmbience(lua_State* L) {
    SI2::StopGlueAmbience(1.0f);
    return 0;
}

static int32_t Script_StopGlueMusic(lua_State* L) {
    SI2::StopCreditsMusic();
    SI2::StopGlueMusic(-1.0f);
    return 0;
}

static int32_t Script_AcceptTOS(lua_State* L) {
    CGlueMgr::AcceptTOS();
    return 0;
}

static int32_t Script_AcceptEULA(lua_State* L) {
    CGlueMgr::AcceptEULA();
    return 0;
}

static int32_t Script_AcceptTerminationWithoutNotice(lua_State* L) {
    CGlueMgr::AcceptTerminationWithoutNotice();
    return 0;
}

static int32_t Script_AcceptScanning(lua_State* L) {
    CGlueMgr::AcceptScanning();
    return 0;
}

static int32_t Script_AcceptContest(lua_State* L) {
    CGlueMgr::AcceptContest();
    return 0;
}

static int32_t Script_DefaultServerLogin(lua_State* L) {
    if (!lua_isstring(L, 1) || !lua_isstring(L, 2)) {
        luaL_error(L, "Usage: DefaultServerLogin(\"accountName\", \"password\")");
        return 0;
    }

    CGlueMgr::LoginServerLogin(lua_tolstring(L, 1, nullptr), const_cast<char*>(lua_tolstring(L, 2, nullptr)));
    return 0;
}

static int32_t Script_StatusDialogClick(lua_State* L) {
    CGlueMgr::StatusDialogClick();
    return 0;
}

static int32_t Script_DisableAllAddOns(lua_State* L) {
    const char* character = lua_tolstring(L, 1, nullptr);

    for (uint32_t i = 0; i < GetNumAddOns(); i++) {
        SetAddOnEnableState(GetAddOnByIndex(i), character, 0);
    }

    return 0;
}

static int32_t Script_GetCursorPosition(lua_State* L) {
    float x = 0.0f;
    float y = 0.0f;
    NDCToDDC(CSimpleTop::s_instance->m_mousePosition.x, CSimpleTop::s_instance->m_mousePosition.y, &x, &y);

    lua_pushnumber(L, DDCToNDCWidth(CoordinateGetAspectCompensation() * 1024.0f * x));
    lua_pushnumber(L, DDCToNDCWidth(CoordinateGetAspectCompensation() * 1024.0f * y));
    return 2;
}

static int32_t Script_GetClientExpansionLevel(lua_State* L) {
    lua_pushnumber(L, GetClientExpansionLevel() + 1);
    return 1;
}

static int32_t Script_GetScreenWidth(lua_State* L) {
    float width = NDCToDDCWidth(1.0f);
    lua_pushnumber(L, DDCToNDCWidth(CoordinateGetAspectCompensation() * 1024.0f * width));
    return 1;
}

static int32_t Script_GetScreenHeight(lua_State* L) {
    float height = NDCToDDCHeight(1.0f);
    lua_pushnumber(L, DDCToNDCWidth(CoordinateGetAspectCompensation() * 1024.0f * height));
    return 1;
}

static int32_t Script_ScanDLLStart(lua_State* L) {
    if (!lua_isstring(L, 1) || !lua_isstring(L, 2)) {
        luaL_error(L, "Usage: ScanDLLStart(\"VersionURL\", \"DLLURL\")");
        return 0;
    }

    CGlueMgr::ScanDLLStart(lua_tolstring(L, 1, nullptr), lua_tolstring(L, 2, nullptr));
    return 0;
}

static int32_t Script_ScanDLLContinueAnyway(lua_State* L) {
    CGlueMgr::ScanDLLContinueAnyway();
    return 0;
}

static int32_t Script_IsScanDLLFinished(lua_State* L) {
    if (CGlueMgr::IsScanDLLFinished()) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

int32_t Script_IsWindowsClient(lua_State* L) {
    lua_pushnumber(L, 1.0);
    return 1;
}

static int32_t Script_SetCVar(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_error(L, "Usage: SetCVar(\"cvar\", value [, \"scriptCvar\")");
        return 0;
    }

    const char* name = lua_tolstring(L, 1, nullptr);
    CVar* var = CVar::LookupRegistered(name);

    if (!var) {
        luaL_error(L, "Couldn't find CVar named '%s'", name);
        return 0;
    }

    if (var->m_flags & CVAR_FLAGS::CVAR_READ_ONLY) {
        luaL_error(L, "\"%s\" is read-only", name);
        return 0;
    }

    const char* value = lua_tolstring(L, 2, nullptr);

    if (!value) {
        value = "0";
    }

    var->Set(value, true, false, false, true);
    return 0;
}

static int32_t Script_ShowChangedOptionWarnings(lua_State* L) {
    if (CGlueMgr::ShowChangedOptionWarnings()) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_StopAllSFX(lua_State* L) {
    SI2::StopAllSounds(static_cast<float>(lua_tonumber(L, 1)));
    return 0;
}

int32_t Script_RestartGx(lua_State* L) {
    ConsoleCommandExecute("gxRestart", 1);
    return 0;
}

static int32_t Script_IsStreamingTrial(lua_State* L) {
    return SFile::IsTrial();
}

static int32_t Script_IsConsoleActive(lua_State* L) {
    if (ConsoleGetActive()) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_RunScript(lua_State* L) {
    if (lua_isstring(L, 1)) {
        const char* script = lua_tolstring(L, 1, nullptr);

        if (script && *script) {
            FrameScript_Execute(script, script, nullptr);
        }
    }

    return 0;
}

static int32_t Script_IsTrialAccount(lua_State* L) {
    CVar* converted = CVar::Lookup("converted");
    Login* login = ClientServices::LoginConnection();
    int32_t trial;

    if (login) {
        trial = login->IsTrialAccount();
    } else {
        if (!converted) {
            lua_pushnil(L);
            return 1;
        }

        trial = converted->m_intValue == 0;
    }

    if (trial) {
        lua_pushnumber(L, 1.0);
        return 1;
    }

    lua_pushnil(L);
    return 1;
}

static int32_t Script_IsSystemSupported(lua_State* L) {
    lua_pushnumber(L, 1.0);
    return 1;
}

static int32_t Script_GetSavedAccountName(lua_State* L) {
    lua_pushstring(L, g_accountNameVar->m_stringValue.m_str);
    return 1;
}

static int32_t Script_GetSavedAccountList(lua_State* L) {
    lua_pushstring(L, g_accountListVar->m_stringValue.m_str);
    return 1;
}

static int32_t Script_ShowTOSNotice(lua_State* L) {
    if (CGlueMgr::m_rereadTOS) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_TOSAccepted(lua_State* L) {
    if (CGlueMgr::m_acceptedTOS) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_ShowEULANotice(lua_State* L) {
    if (CGlueMgr::m_rereadEULA) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_EULAAccepted(lua_State* L) {
    if (CGlueMgr::m_acceptedEULA) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_ShowTerminationWithoutNoticeNotice(lua_State* L) {
    if (CGlueMgr::m_rereadTerminationWithoutNotice) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_TerminationWithoutNoticeAccepted(lua_State* L) {
    if (CGlueMgr::m_acceptedTerminationWithoutNotice) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_ShowScanningNotice(lua_State* L) {
    if (CGlueMgr::m_rereadScanning) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_ScanningAccepted(lua_State* L) {
    if (CGlueMgr::m_acceptedScanning) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_ShowContestNotice(lua_State* L) {
    if (CGlueMgr::m_rereadContest) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_ContestAccepted(lua_State* L) {
    if (CGlueMgr::m_acceptedContest) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_GetServerName(lua_State* L) {
    lua_pushstring(L, ClientServices::GetSelectedRealmName());

    int32_t pvp = 0;
    int32_t rp = 0;
    int32_t down = 1;
    REALM_INFO* realm = ClientServices::GetSelectedRealm();

    if (realm) {
        for (int32_t i = 0; i < g_cfg_ConfigsDB.GetNumRecords(); i++) {
            Cfg_ConfigsRec* config = g_cfg_ConfigsDB.GetRecordByIndex(i);

            if (config->m_realmType == realm->type) {
                pvp = config->m_playerKillingAllowed != 0;
                rp = config->m_roleplaying != 0;
                down = realm->flags & REALM_FLAG_OFFLINE;
                break;
            }
        }
    }

    if (pvp) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    if (rp) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    if (down) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 4;
}

static int32_t Script_GetCVar(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_error(L, "Usage: GetCVar(\"cvar\")");
        return 0;
    }

    CVar* var = CVar::LookupRegistered(lua_tolstring(L, 1, nullptr));

    if (!var) {
        luaL_error(L, "Couldn't find CVar named '%s'", lua_tolstring(L, 1, nullptr));
        return 0;
    }

    lua_pushstring(L, var->m_stringValue.m_str);
    return 1;
}

static int32_t Script_GetCVarDefault(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_error(L, "Usage: GetCVarDefault(\"cvar\")");
        return 0;
    }

    CVar* var = CVar::LookupRegistered(lua_tolstring(L, 1, nullptr));

    if (!var) {
        luaL_error(L, "Couldn't find CVar named '%s'", lua_tolstring(L, 1, nullptr));
        return 0;
    }

    if (var->m_defaultValue.m_str) {
        lua_pushstring(L, var->m_defaultValue.m_str);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_GetCVarMin(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_error(L, "Usage: GetCVarMin(\"cvar\")");
        return 0;
    }

    CVar* var = CVar::LookupRegistered(lua_tolstring(L, 1, nullptr));

    if (!var) {
        luaL_error(L, "Couldn't find CVar named '%s'", lua_tolstring(L, 1, nullptr));
        return 0;
    }

    const char* name = var->m_key.m_str;

    if (!SStrCmpI(name, "extShadowQuality", STORM_MAX_STR)) {
        lua_pushnumber(L, 0.0);
        return 1;
    }

    if (!SStrCmpI(name, "farclip", STORM_MAX_STR)) {
        lua_pushnumber(L, 177.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_GetCVarMax(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_error(L, "Usage: GetCVarMax(\"cvar\")");
        return 0;
    }

    CVar* var = CVar::LookupRegistered(lua_tolstring(L, 1, nullptr));

    if (!var) {
        luaL_error(L, "Couldn't find CVar named '%s'", lua_tolstring(L, 1, nullptr));
        return 0;
    }

    const char* name = var->m_key.m_str;

    if (!SStrCmpI(name, "extShadowQuality", STORM_MAX_STR)) {
        uint32_t mode = 0;
        uint32_t maxMode = CShadowCache::GetMaxShadowMode();

        do {
            if (!CShadowCache::ValidateShadowMode(static_cast<EShadowMode>(mode))) {
                break;
            }

            mode++;
        } while (mode <= maxMode);

        lua_pushnumber(L, mode - 1);
        return 1;
    }

    if (!SStrCmpI(name, "farclip", STORM_MAX_STR)) {
        lua_pushnumber(L, 1277.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_GetCVarAbsoluteMin(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_error(L, "Usage: GetCVarAbsoluteMin(\"cvar\")");
        return 0;
    }

    CVar* var = CVar::LookupRegistered(lua_tolstring(L, 1, nullptr));

    if (!var) {
        luaL_error(L, "Couldn't find CVar named '%s'", lua_tolstring(L, 1, nullptr));
        return 0;
    }

    if (SStrCmpI(var->m_key.m_str, "extShadowQuality", STORM_MAX_STR)) {
        lua_pushnil(L);
    } else {
        lua_pushnumber(L, 0.0);
    }

    return 1;
}

static int32_t Script_GetCVarAbsoluteMax(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_error(L, "Usage: GetCVarAbsoluteMax(\"cvar\")");
        return 0;
    }

    CVar* var = CVar::LookupRegistered(lua_tolstring(L, 1, nullptr));

    if (!var) {
        luaL_error(L, "Couldn't find CVar named '%s'", lua_tolstring(L, 1, nullptr));
        return 0;
    }

    if (SStrCmpI(var->m_key.m_str, "extShadowQuality", STORM_MAX_STR)) {
        lua_pushnil(L);
    } else {
        lua_pushnumber(L, CShadowCache::GetMaxShadowMode());
    }

    return 1;
}

static int32_t Script_GetChangedOptionWarnings(lua_State* L) {
    uint32_t count = CGlueMgr::m_numChangedOptionWarnings;

    if (!count) {
        return 0;
    }

    lua_checkstack(L, count);

    for (uint32_t i = 0; i < count; i++) {
        const char* warning = CGlueMgr::m_changedOptionWarnings[i];
        lua_pushlstring(L, warning, SStrLen(warning));
    }

    return count;
}

int32_t Script_IsMacClient(lua_State* L) {
    lua_pushnil(L);
    return 1;
}

int32_t Script_IsLinuxClient(lua_State* L) {
    lua_pushnil(L);
    return 1;
}

int32_t Script_GetMovieResolution(lua_State* L) {
    CVar* resolution = CVar::Lookup("gxResolution");

    STORM_ASSERT_FATAL(resolution && resolution->m_stringValue.m_str);

    int32_t width;
    int32_t height;
    sscanf(resolution->m_stringValue.m_str, "%dx%d", &width, &height);
    lua_pushnumber(L, width);

    return 1;
}

static int32_t Script_ShowCursor(lua_State* L) {
    g_theGxDevicePtr->CursorSetVisible(1);
    return 0;
}

static int32_t Script_HideCursor(lua_State* L) {
    g_theGxDevicePtr->CursorSetVisible(0);

    return 0;
}

int32_t Script_GetAccountExpansionLevel(lua_State* L) {
    lua_pushnumber(L, ClientServices::Connection()->m_accountExpansion);

    return 1;
}

static int32_t Script_GetCVarBool(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_error(L, "Usage: GetCVarBool(\"cvar\")");
        return 0;
    }

    CVar* var = CVar::LookupRegistered(lua_tolstring(L, 1, nullptr));

    if (var && StringToBOOL(var->m_stringValue.m_str)) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_DisconnectFromServer(lua_State* L) {
    if (ClientServices::Connection()->m_connected) {
        CGlueMgr::m_disconnectPending = 1;
        ClientServices::Connection()->Disconnect();
    }

    ClientServices::LoginConnection()->Logoff();
    return 0;
}

static int32_t Script_EnterWorld(lua_State* L) {
    CGlueMgr::EnterWorld();
    return 0;
}

static int32_t Script_IsConnectedToServer(lua_State* L) {
    if (ClientServices::Connection()->m_connected) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_RequestRealmSplitInfo(lua_State* L) {
    WDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_REALM_SPLIT));
    msg.Put(static_cast<uint32_t>(0xFFFFFFFF));
    msg.Finalize();
    ClientServices::Send2(&msg);
    return 0;
}

static int32_t Script_ReadyForAccountDataTimes(lua_State* L) {
    WDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_READY_FOR_ACCOUNT_DATA_TIMES));
    msg.Finalize();
    ClientServices::Send2(&msg);
    return 0;
}

int32_t Script_GetNumAddOns(lua_State* L) {
    lua_pushnumber(L, GetNumAddOns());
    return 1;
}

static int32_t Script_ResetAddOns(lua_State* L) {
    LoadAddOnEnableState(nullptr);
    return 0;
}

int32_t Script_RestoreVideoStereoDefaults(lua_State* L) {
    ConsoleDeviceDefaults(OPTION_PAGE_2);
    return 0;
}

int32_t Script_GetLocale(lua_State* L) {
    lua_pushstring(L, s_iniLocaleNames[s_locale]);
    return 1;
}

static int32_t Script_PatchDownloadProgress(lua_State* L) {
    lua_pushnumber(L, CGlueMgr::m_patchDownloadProgress);
    return 1;
}

static int32_t Script_PlayCreditsMusic(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_error(L, "Usage: PlayCreditsMusic( \"Sound kit name\" )");
        return 0;
    }

    SI2::StartCreditsMusic(lua_tolstring(L, 1, nullptr));
    return 0;
}

static int32_t Script_GetBillingTimeRemaining(lua_State* L) {
    uint32_t remaining = ClientServices::Connection()->m_billingTimeRemaining;

    if (ClientServices::Connection()->m_billingFlags & RealmConnection::BILLING_FLAG_UNKNOWN_1) {
        remaining = 0;
    }

    lua_pushnumber(L, remaining);
    return 1;
}

static int32_t Script_GetBillingPlan(lua_State* L) {
    uint32_t flags = ClientServices::Connection()->m_billingFlags;
    uint32_t plan = flags & RealmConnection::BILLING_PLAN_MASK;
    int32_t type = RealmConnection::BILLING_TYPE_UNKNOWN_0;

    if (plan == RealmConnection::BILLING_FLAG_UNKNOWN_1) {
        type = RealmConnection::BILLING_TYPE_UNKNOWN_1;
    } else if (plan == RealmConnection::BILLING_FLAG_UNKNOWN_2) {
        type = RealmConnection::BILLING_TYPE_UNKNOWN_2;
    } else if (!plan) {
        type = RealmConnection::BILLING_TYPE_UNKNOWN_3;
    } else if (plan == RealmConnection::BILLING_FLAG_UNKNOWN_4) {
        type = RealmConnection::BILLING_TYPE_UNKNOWN_4;
    }

    lua_pushnumber(L, type);
    lua_pushnumber(L, (flags & RealmConnection::BILLING_FLAG_UNKNOWN_5) != 0);
    lua_pushnumber(L, (flags & RealmConnection::BILLING_FLAG_UNKNOWN_3) != 0);
    return 3;
}

static int32_t Script_Screenshot(lua_State* L) {
    ScrnScreenshot(&CGlueMgr::HandleScreenshot, reinterpret_cast<uint8_t*>(ClientServices::GetClientStamp()), 88);
    return 0;
}

static int32_t Script_GetAddOnEnableState(lua_State* L) {
    if ((!lua_isstring(L, 1) && lua_type(L, 1)) || !lua_isnumber(L, 2)) {
        luaL_error(L, "Usage: GetAddOnEnableState(\"character\", index)");
        return 0;
    }

    const char* character = lua_tolstring(L, 1, nullptr);
    const char* name = GetAddOnByIndex(static_cast<uint32_t>(lua_tonumber(L, 2)) - 1);

    if (!name) {
        luaL_error(L, "AddOn index must be in the range of 1 to %d", GetNumAddOns());
        return 0;
    }

    lua_pushnumber(L, GetAddOnEnableState(name, character, true));
    return 1;
}

static int32_t Script_LaunchURL(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_error(L, "Usage: LaunchURL(\"URL\")");
        return 0;
    }

    ClientServices::LaunchURL(lua_tolstring(L, 1, nullptr));
    return 0;
}

static int32_t Script_GetCreditsText(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: Script_GetCreditText(versionIndex)");
        return 0;
    }

    int32_t version = static_cast<int32_t>(lua_tonumber(L, 1));
    const char* filename;

    if (version == 1) {
        filename = "credits.html";
    } else if (version == 2) {
        filename = "credits_BC.html";
    } else {
        filename = "credits_LK.html";
    }

    void* text;

    if (SFile::ReadFile(nullptr, filename, &text, nullptr, 1, 1, nullptr)) {
        lua_pushstring(L, static_cast<const char*>(text));
        SFile::Unload(text);
    }

    return 1;
}

static int32_t Script_TokenEntered(lua_State* L) {
    if (lua_isstring(L, 1)) {
        CGlueMgr::LoginEnterToken(lua_tolstring(L, 1, nullptr));
    }

    return 0;
}

static int32_t Script_GetAddOnInfo(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: GetAddOnInfo(index)");
        return 0;
    }

    const char* name = GetAddOnByIndex(static_cast<uint32_t>(lua_tonumber(L, 1)) - 1);

    if (!name) {
        luaL_error(L, "AddOn index must be in the range of 1 to %d", GetNumAddOns());
        return 0;
    }

    lua_pushstring(L, name);
    const char* title = GetAddOnTitle(name);

    if (title) {
        lua_pushstring(L, title);
    } else {
        lua_pushnil(L);
    }

    const char* notes = GetAddOnNotes(name);

    if (notes) {
        lua_pushstring(L, notes);
    } else {
        lua_pushnil(L);
    }

    const char* url = GetAddOnURL(name);

    if (url) {
        lua_pushstring(L, url);
    } else {
        lua_pushnil(L);
    }

    UIADDON_LOADABLE_REASON reason = UIADDON_LOADABLE;
    UIADDON_LOADABLE_REASON dependencyReason = UIADDON_LOADABLE;

    if (IsAddOnLoadable(name, false, reason, dependencyReason, nullptr)) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    if (reason || dependencyReason) {
        char buffer[128];
        lua_pushstring(L, AddOnUnloadableToken(reason, dependencyReason, buffer, sizeof(buffer)));
    } else {
        lua_pushnil(L);
    }

    lua_pushstring(L, AddOnSecurityToken(GetAddOnSecurity(name)));

    if (IsAddOnUpdateAvailable(name)) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 8;
}

static int32_t Script_SaveAddOns(lua_State* L) {
    SaveAddOnEnableState();
    return 0;
}

static int32_t Script_IsAddonVersionCheckEnabled(lua_State* L) {
    if (IsAddonVersionCheckEnabled()) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_SetRealmSplitState(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: SetRealmSplitState(1 or 2)");
        return 0;
    }

    uint32_t state = static_cast<uint32_t>(lua_tonumber(L, 1));

    if (state <= 2) {
        WDataStore msg;
        msg.Put(static_cast<uint32_t>(CMSG_REALM_SPLIT));
        msg.Put(state);
        msg.Finalize();
        ClientServices::Send2(&msg);
    }

    return 0;
}

static int32_t Script_IsShiftKeyDown(lua_State* L) {
    if (EventIsKeyDown(KEY_LSHIFT) || EventIsKeyDown(KEY_RSHIFT)) {
        lua_pushnumber(L, 1.0);
    } else {
        lua_pushnil(L);
    }

    return 1;
}

static int32_t Script_SetAddonVersionCheck(lua_State* L) {
    if (StringToBOOL(L, 1, 1)) {
        SetAddonVersionCheck(1);
    } else {
        SetAddonVersionCheck(0);
    }

    return 0;
}

static int32_t Script_GetNumDeclensionSets(lua_State* L) {
    if (!lua_isstring(L, 1)) {
        luaL_error(L, "Usage: GetNumDeclensionSets(\"name\", gender)");
        return 0;
    }

    int32_t sex = 2;
    const char* name = lua_tolstring(L, 1, nullptr);

    if (lua_isnumber(L, 2)) {
        int32_t value = lua_tointeger(L, 2);

        for (int32_t i = 0; i < 3; i++) {
            if (g_scriptSexIndex[i] == value) {
                sex = i;
                break;
            }
        }
    }

    lua_pushnumber(L, GetNumNameDeclensionSets(s_locale, name, sex));
    return 1;
}

static int32_t Script_DeclineName(lua_State* L) {
    if (!lua_isstring(L, 1) || !lua_isnumber(L, 3)) {
        luaL_error(L, "Usage: DeclineName(\"name\", gender, declensionSet)");
        return 0;
    }

    int32_t sex = 2;
    const char* name = lua_tolstring(L, 1, nullptr);

    if (lua_isnumber(L, 2)) {
        int32_t value = lua_tointeger(L, 2);

        for (int32_t i = 0; i < 3; i++) {
            if (g_scriptSexIndex[i] == value) {
                sex = i;
                break;
            }
        }
    }

    char declensions[NUM_DECLENSIONS][1024];

    if (GetNameDeclensions(s_locale, declensions[0], name, sex, static_cast<int32_t>(lua_tonumber(L, 3)) - 1)) {
        for (uint32_t i = 0; i < NUM_DECLENSIONS; i++) {
            lua_pushstring(L, declensions[i]);
        }

        return NUM_DECLENSIONS;
    }

    for (uint32_t i = 0; i < NUM_DECLENSIONS; i++) {
        lua_pushnil(L);
    }

    return NUM_DECLENSIONS;
}

static int32_t Script_GetNumGameAccounts(lua_State* L) {
    Login* login = ClientServices::LoginConnection();

    if (!login) {
        luaL_error(L, "No login available");
        return 0;
    }

    if (login->GetLoginServerType() != LOGIN_SERVER_TYPE_BATTLENET) {
        luaL_error(L, "Wrong login type");
        return 0;
    }

    lua_pushnumber(L, static_cast<BattlenetLogin*>(login)->GetNumGameAccounts());
    return 1;
}

static int32_t Script_GetGameAccountInfo(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: GetGameAccountInfo(index)");
        return 0;
    }

    uint32_t index = static_cast<int32_t>(lua_tonumber(L, 1)) - 1;
    Login* login = ClientServices::LoginConnection();

    if (!login) {
        luaL_error(L, "No login available");
        return 0;
    }

    if (login->GetLoginServerType() != LOGIN_SERVER_TYPE_BATTLENET) {
        luaL_error(L, "Wrong login type");
        return 0;
    }

    BattlenetLogin* battlenet = static_cast<BattlenetLogin*>(login);
    const char* name = battlenet->GetGameAccountName(index);

    if (!name) {
        return 0;
    }

    lua_pushstring(L, name);
    lua_pushnumber(L, battlenet->GetGameAccountRegion(index));
    return 2;
}

static int32_t Script_SetGameAccount(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: SetGameAccount(index)");
        return 0;
    }

    uint32_t index = static_cast<int32_t>(lua_tonumber(L, 1)) - 1;
    Login* login = ClientServices::LoginConnection();

    if (!login) {
        luaL_error(L, "No login available");
        return 0;
    }

    if (login->GetLoginServerType() != LOGIN_SERVER_TYPE_BATTLENET) {
        luaL_error(L, "Wrong login type");
        return 0;
    }

    lua_pushboolean(L, static_cast<BattlenetLogin*>(login)->SetGameAccount(index));
    return 1;
}

static int32_t Script_SetClearConfigData(lua_State* L) {
    if (lua_type(L, 1) == LUA_TBOOLEAN) {
        SetClearConfigData(lua_toboolean(L, 1));
    } else {
        SetClearConfigData(1);
    }

    return 0;
}

static int32_t Script_GetAddOnDependencies(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: GetAddOnDependencies(index)");
        return 0;
    }

    const char* name = GetAddOnByIndex(static_cast<int32_t>(lua_tonumber(L, 1)) - 1);

    if (!name) {
        luaL_error(L, "AddOn index must be in the range of 1 to %d", GetNumAddOns());
        return 0;
    }

    TSGrowableArray<char*>* dependencies = GetAddonDeps(name);

    if (!dependencies) {
        return 0;
    }

    lua_checkstack(L, dependencies->m_count);

    for (uint32_t i = 0; i < dependencies->m_count; i++) {
        lua_pushstring(L, dependencies->m_data[i]);
    }

    return dependencies->m_count;
}

static int32_t Script_QuitGameAndRunLauncher(lua_State* L) {
    CGlueMgr::QuitGameAndRunLauncher();
    return 0;
}

static int32_t Script_PINEntered(lua_State* L) {
    uint8_t digits[10];
    int32_t count = 0;

    for (int32_t i = 1; i < 11; i++) {
        if (lua_type(L, i) <= LUA_TNIL) {
            break;
        }

        if (!lua_isnumber(L, i)) {
            luaL_error(L, "Usage: PINEntered(4-10 key positions) - non-numeric arg #%d", count + 1);
        }

        digits[i - 1] = static_cast<uint8_t>(lua_tonumber(L, i));
        count++;
    }

    if (count < 4 || count > 10) {
        luaL_error(L, "Usage: PINEntered(4-10 key positions) - bad number of args %d", count);
    }

    CGlueMgr::LoginEnterPIN(count, digits);
    return 0;
}

static int32_t Script_MatrixEntered(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: MatrixEntered(number)");
    }

    double value = lua_tonumber(L, 1);

    if (value > 9) {
        luaL_error(L, "MatrixEntered: number must be 0 to 9");
    }

    CGlueMgr::LoginEnterMatrix(static_cast<uint8_t>(value));
    return 0;
}

static int32_t Script_MatrixRevert(lua_State* L) {
    CGlueMgr::LoginRevertMatrix();
    return 0;
}

static int32_t Script_MatrixCommit(lua_State* L) {
    CGlueMgr::LoginCommitMatrix();
    return 0;
}

static int32_t Script_GetMatrixCoordinates(lua_State* L) {
    uint32_t x;
    uint32_t y;

    if (CGlueMgr::LoginGetMatrixCoordinate(&x, &y)) {
        lua_pushnumber(L, 1.0);
        lua_pushnumber(L, x);
        lua_pushnumber(L, y);
    } else {
        lua_pushnil(L);
        lua_pushnil(L);
        lua_pushnil(L);
    }

    return 3;
}

static int32_t Script_PatchDownloadCancel(lua_State* L) {
    CGlueMgr::PatchDownloadCancel();
    return 0;
}

static int32_t Script_PatchDownloadApply(lua_State* L) {
    CGlueMgr::PatchDownloadApply();
    return 0;
}

static int32_t Script_LaunchAddOnURL(lua_State* L) {
    if (!lua_isnumber(L, 1)) {
        luaL_error(L, "Usage: LaunchAddOnURL(index)");
    }

    const char* name = GetAddOnByIndex(static_cast<uint32_t>(static_cast<int64_t>(lua_tonumber(L, 1))) - 1);

    if (!name) {
        luaL_error(L, "AddOn index must be in the range of 1 to %d", GetNumAddOns());
    }

    const char* url = GetAddOnURL(name);

    if (url) {
        OsLaunchURL(url);
    }

    return 0;
}

static int32_t Script_EnableAddOn(lua_State* L) {
    if ((!lua_isstring(L, 1) && lua_type(L, 1)) || !lua_isnumber(L, 2)) {
        luaL_error(L, "Usage: EnableAddOn(\"character\", index)");
    }

    const char* character = lua_tolstring(L, 1, nullptr);
    const char* name = GetAddOnByIndex(static_cast<uint32_t>(static_cast<int64_t>(lua_tonumber(L, 2))) - 1);

    if (!name) {
        luaL_error(L, "AddOn index must be in the range of 1 to %d", GetNumAddOns());
    }

    SetAddOnEnableState(name, character, 2);
    return 0;
}

static int32_t Script_EnableAllAddOns(lua_State* L) {
    const char* character = lua_tolstring(L, 1, nullptr);

    for (uint32_t i = 0; i < GetNumAddOns(); i++) {
        SetAddOnEnableState(GetAddOnByIndex(i), character, 2);
    }

    return 0;
}

static int32_t Script_DisableAddOn(lua_State* L) {
    if ((!lua_isstring(L, 1) && lua_type(L, 1)) || !lua_isnumber(L, 2)) {
        luaL_error(L, "Usage: DisableAddOn(\"character\", index)");
    }

    const char* character = lua_tolstring(L, 1, nullptr);
    const char* name = GetAddOnByIndex(static_cast<uint32_t>(static_cast<int64_t>(lua_tonumber(L, 2))) - 1);

    if (!name) {
        luaL_error(L, "AddOn index must be in the range of 1 to %d", GetNumAddOns());
    }

    SetAddOnEnableState(name, character, 0);
    return 0;
}

static int32_t Script_SurveyNotificationDone(lua_State* L) {
    if (StringToBOOL(L, 1, 0)) {
        CGlueMgr::SurveySendResults();
    }

    CGlueMgr::SurveyDownloadEnd();
    return 1;
}

static int32_t Script_CancelLogin(lua_State* L) {
    CGlueMgr::CancelLogin();
    return 0;
}

static int32_t Script_AcceptChangedOptionWarnings(lua_State* L) {
    CGlueMgr::AcceptChangedOptionWarnings();
    return 0;
}

static int32_t Script_IsStreamingMode(lua_State* L) {
    return SFile::IsStreamingMode();
}

static FrameScript_Method s_scriptFunctions[] = {
    { "IsShiftKeyDown", &Script_IsShiftKeyDown },
    { "GetBuildInfo", &Script_GetBuildInfo },
    { "GetLocale", &Script_GetLocale },
    { "GetSavedAccountName", &Script_GetSavedAccountName },
    { "SetSavedAccountName", &Script_SetSavedAccountName },
    { "GetUsesToken", &Script_GetUsesToken },
    { "SetUsesToken", &Script_SetUsesToken },
    { "GetSavedAccountList", &Script_GetSavedAccountList },
    { "SetSavedAccountList", &Script_SetSavedAccountList },
    { "SetCurrentScreen", &Script_SetCurrentScreen },
    { "QuitGame", &Script_QuitGame },
    { "QuitGameAndRunLauncher", &Script_QuitGameAndRunLauncher },
    { "PlayGlueMusic", &Script_PlayGlueMusic },
    { "PlayCreditsMusic", &Script_PlayCreditsMusic },
    { "StopGlueMusic", &Script_StopGlueMusic },
    { "GetMovieResolution", &Script_GetMovieResolution },
    { "GetScreenWidth", &Script_GetScreenWidth },
    { "GetScreenHeight", &Script_GetScreenHeight },
    { "LaunchURL", &Script_LaunchURL },
    { "ShowTOSNotice", &Script_ShowTOSNotice },
    { "TOSAccepted", &Script_TOSAccepted },
    { "AcceptTOS", &Script_AcceptTOS },
    { "ShowEULANotice", &Script_ShowEULANotice },
    { "EULAAccepted", &Script_EULAAccepted },
    { "AcceptEULA", &Script_AcceptEULA },
    { "ShowTerminationWithoutNoticeNotice", &Script_ShowTerminationWithoutNoticeNotice },
    { "TerminationWithoutNoticeAccepted", &Script_TerminationWithoutNoticeAccepted },
    { "AcceptTerminationWithoutNotice", &Script_AcceptTerminationWithoutNotice },
    { "ShowScanningNotice", &Script_ShowScanningNotice },
    { "ScanningAccepted", &Script_ScanningAccepted },
    { "AcceptScanning", &Script_AcceptScanning },
    { "ShowContestNotice", &Script_ShowContestNotice },
    { "ContestAccepted", &Script_ContestAccepted },
    { "AcceptContest", &Script_AcceptContest },
    { "DefaultServerLogin", &Script_DefaultServerLogin },
    { "StatusDialogClick", &Script_StatusDialogClick },
    { "GetServerName", &Script_GetServerName },
    { "DisconnectFromServer", &Script_DisconnectFromServer },
    { "IsConnectedToServer", &Script_IsConnectedToServer },
    { "EnterWorld", &Script_EnterWorld },
    { "Screenshot", &Script_Screenshot },
    { "PatchDownloadProgress", &Script_PatchDownloadProgress },
    { "PatchDownloadCancel", &Script_PatchDownloadCancel },
    { "PatchDownloadApply", &Script_PatchDownloadApply },
    { "GetNumAddOns", &Script_GetNumAddOns },
    { "GetAddOnInfo", &Script_GetAddOnInfo },
    { "LaunchAddOnURL", &Script_LaunchAddOnURL },
    { "GetAddOnDependencies", &Script_GetAddOnDependencies },
    { "GetAddOnEnableState", &Script_GetAddOnEnableState },
    { "EnableAddOn", &Script_EnableAddOn },
    { "EnableAllAddOns", &Script_EnableAllAddOns },
    { "DisableAddOn", &Script_DisableAddOn },
    { "DisableAllAddOns", &Script_DisableAllAddOns },
    { "SaveAddOns", &Script_SaveAddOns },
    { "ResetAddOns", &Script_ResetAddOns },
    { "IsAddonVersionCheckEnabled", &Script_IsAddonVersionCheckEnabled },
    { "SetAddonVersionCheck", &Script_SetAddonVersionCheck },
    { "GetCursorPosition", &Script_GetCursorPosition },
    { "ShowCursor", &Script_ShowCursor },
    { "HideCursor", &Script_HideCursor },
    { "GetBillingTimeRemaining", &Script_GetBillingTimeRemaining },
    { "GetBillingPlan", &Script_GetBillingPlan },
    { "GetBillingTimeRested", &Script_GetBillingTimeRested },
    { "SurveyNotificationDone", &Script_SurveyNotificationDone },
    { "PINEntered", &Script_PINEntered },
    { "PlayGlueAmbience", &Script_PlayGlueAmbience },
    { "StopGlueAmbience", &Script_StopGlueAmbience },
    { "GetCreditsText", &Script_GetCreditsText },
    { "GetAccountExpansionLevel", &Script_GetAccountExpansionLevel },
    { "GetClientExpansionLevel", &Script_GetClientExpansionLevel },
    { "MatrixEntered", &Script_MatrixEntered },
    { "MatrixRevert", &Script_MatrixRevert },
    { "MatrixCommit", &Script_MatrixCommit },
    { "GetMatrixCoordinates", &Script_GetMatrixCoordinates },
    { "ScanDLLStart", &Script_ScanDLLStart },
    { "ScanDLLContinueAnyway", &Script_ScanDLLContinueAnyway },
    { "IsScanDLLFinished", &Script_IsScanDLLFinished },
    { "IsWindowsClient", &Script_IsWindowsClient },
    { "IsMacClient", &Script_IsMacClient },
    { "IsLinuxClient", &Script_IsLinuxClient },
    { "SetRealmSplitState", &Script_SetRealmSplitState },
    { "RequestRealmSplitInfo", &Script_RequestRealmSplitInfo },
    { "CancelLogin", &Script_CancelLogin },
    { "GetCVar", &Script_GetCVar },
    { "GetCVarBool", &Script_GetCVarBool },
    { "SetCVar", &Script_SetCVar },
    { "GetCVarDefault", &Script_GetCVarDefault },
    { "GetCVarMin", &Script_GetCVarMin },
    { "GetCVarMax", &Script_GetCVarMax },
    { "GetCVarAbsoluteMin", &Script_GetCVarAbsoluteMin },
    { "GetCVarAbsoluteMax", &Script_GetCVarAbsoluteMax },
    { "GetChangedOptionWarnings", &Script_GetChangedOptionWarnings },
    { "AcceptChangedOptionWarnings", &Script_AcceptChangedOptionWarnings },
    { "ShowChangedOptionWarnings", &Script_ShowChangedOptionWarnings },
    { "TokenEntered", &Script_TokenEntered },
    { "GetNumDeclensionSets", &Script_GetNumDeclensionSets },
    { "DeclineName", &Script_DeclineName },
    { "GetNumGameAccounts", &Script_GetNumGameAccounts },
    { "GetGameAccountInfo", &Script_GetGameAccountInfo },
    { "SetGameAccount", &Script_SetGameAccount },
    { "StopAllSFX", &Script_StopAllSFX },
    { "SetClearConfigData", &Script_SetClearConfigData },
    { "RestartGx", &Script_RestartGx },
    { "RestoreVideoResolutionDefaults", &Script_RestoreVideoResolutionDefaults },
    { "RestoreVideoEffectsDefaults", &Script_RestoreVideoEffectsDefaults },
    { "RestoreVideoStereoDefaults", &Script_RestoreVideoStereoDefaults },
    { "IsStreamingMode", &Script_IsStreamingMode },
    { "IsStreamingTrial", &Script_IsStreamingTrial },
    { "IsConsoleActive", &Script_IsConsoleActive },
    { "RunScript", &Script_RunScript },
    { "ReadyForAccountDataTimes", &Script_ReadyForAccountDataTimes },
    { "IsTrialAccount", &Script_IsTrialAccount },
    { "IsSystemSupported", &Script_IsSystemSupported },
};

void GlueScriptEventsRegisterFunctions() {
    for (uint32_t i = 0; i < sizeof(s_scriptFunctions) / sizeof(s_scriptFunctions[0]); i++) {
        FrameScript_RegisterFunction(s_scriptFunctions[i].name, s_scriptFunctions[i].method);
    }
}

void GlueScriptEventsUnregisterFunctions() {
    for (uint32_t i = 0; i < sizeof(s_scriptFunctions) / sizeof(s_scriptFunctions[0]); i++) {
        FrameScript_UnregisterFunction(s_scriptFunctions[i].name);
    }
}
