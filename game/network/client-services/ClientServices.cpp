#include <cstdint>
#include <cstring>
#include "game/network/client-services/ClientServices.h"
#include "game/entities/units/UnitAuras.h"
#include "game/entities/units/UnitNames.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/blizzard-core/mpq/Types.h"
#include "engine/console/ConsoleCommand.h"
#include "engine/console/ConsoleVar.h"
#include "engine/console/Types.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/platform/Processor.h"
#include "engine/platform/System.h"
#include "engine/platform/TimeManager.h"
#include "engine/storm/storm.h"
#include "game/world/time/WowTime.h"
#include "game/app/Client.h"
#include "game/data/dbc/DBClient.h"
#include "game/data/records/ChrClassesRec.h"
#include "game/data/records/ChrRacesRec.h"
#include "game/data/records/MapRec.h"
#include "game/data/records/SpellRec.h"
#include "game/network/warden/WardenClient.h"
#include "game/world/time/GameTime.h"
#include "game/data/names/DeclinedNames.h"
#include "game/data/names/ValidateName.h"
#include "game/app/ClientCommands.h"
#include "game/ui/login/CGlueMgr.h"
#include "game/ui/login/Types.h"
#include "game/spells/SpellTable.h"
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "engine/storm/stpl.h"
#include "game/entities/objects/WGUID.h"
#include "game/entities/players/Player.h"
#include "game/entities/players/PlayerState.h"
#include "game/entities/players/PlayerTravel.h"
#include "game/entities/units/Unit.h"
#include "game/network/Types.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/ui/framework/AddOns.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/Types.h"
#include "game/ui/unit-frames/PortraitButton.h"
#include "game/network/login/BattlenetLogin.h"
#include "game/network/login/GruntLogin.h"
#include "game/network/login/Login.h"
#include "game/network/login/LoginResponse.h"
#include "game/network/client-services/AccountData.h"
#include "GameVersion.h"
#include "game/extensions/Tables.h"

static const char* s_errorTokens[] = {
    "RESPONSE_SUCCESS",
    "RESPONSE_FAILURE",
    "RESPONSE_CANCELLED",
    "RESPONSE_DISCONNECTED",
    "RESPONSE_FAILED_TO_CONNECT",
    "RESPONSE_CONNECTED",
    "RESPONSE_VERSION_MISMATCH",
    "CSTATUS_CONNECTING",
    "CSTATUS_NEGOTIATING_SECURITY",
    "CSTATUS_NEGOTIATION_COMPLETE",
    "CSTATUS_NEGOTIATION_FAILED",
    "CSTATUS_AUTHENTICATING",
    "AUTH_OK",
    "AUTH_FAILED",
    "AUTH_REJECT",
    "AUTH_BAD_SERVER_PROOF",
    "AUTH_UNAVAILABLE",
    "AUTH_SYSTEM_ERROR",
    "AUTH_BILLING_ERROR",
    "AUTH_BILLING_EXPIRED",
    "AUTH_VERSION_MISMATCH",
    "AUTH_UNKNOWN_ACCOUNT",
    "AUTH_INCORRECT_PASSWORD",
    "AUTH_SESSION_EXPIRED",
    "AUTH_SERVER_SHUTTING_DOWN",
    "AUTH_ALREADY_LOGGING_IN",
    "AUTH_LOGIN_SERVER_NOT_FOUND",
    "AUTH_WAIT_QUEUE",
    "AUTH_BANNED",
    "AUTH_ALREADY_ONLINE",
    "AUTH_NO_TIME",
    "AUTH_DB_BUSY",
    "AUTH_SUSPENDED",
    "AUTH_PARENTAL_CONTROL",
    "AUTH_LOCKED_ENFORCED",
    "REALM_LIST_IN_PROGRESS",
    "REALM_LIST_SUCCESS",
    "REALM_LIST_FAILED",
    "REALM_LIST_INVALID",
    "REALM_LIST_REALM_NOT_FOUND",
    "ACCOUNT_CREATE_IN_PROGRESS",
    "ACCOUNT_CREATE_SUCCESS",
    "ACCOUNT_CREATE_FAILED",
    "CHAR_LIST_RETRIEVING",
    "CHAR_LIST_RETRIEVED",
    "CHAR_LIST_FAILED",
    "CHAR_CREATE_IN_PROGRESS",
    "CHAR_CREATE_SUCCESS",
    "CHAR_CREATE_ERROR",
    "CHAR_CREATE_FAILED",
    "CHAR_CREATE_NAME_IN_USE",
    "CHAR_CREATE_DISABLED",
    "CHAR_CREATE_PVP_TEAMS_VIOLATION",
    "CHAR_CREATE_SERVER_LIMIT",
    "CHAR_CREATE_ACCOUNT_LIMIT",
    "CHAR_CREATE_SERVER_QUEUE",
    "CHAR_CREATE_ONLY_EXISTING",
    "CHAR_CREATE_EXPANSION",
    "CHAR_CREATE_EXPANSION_CLASS",
    "CHAR_CREATE_LEVEL_REQUIREMENT",
    "CHAR_CREATE_UNIQUE_CLASS_LIMIT",
    "CHAR_CREATE_CHARACTER_IN_GUILD",
    "CHAR_CREATE_RESTRICTED_RACECLASS",
    "CHAR_CREATE_CHARACTER_CHOOSE_RACE",
    "CHAR_CREATE_CHARACTER_ARENA_LEADER",
    "CHAR_CREATE_CHARACTER_DELETE_MAIL",
    "CHAR_CREATE_CHARACTER_SWAP_FACTION",
    "CHAR_CREATE_CHARACTER_RACE_ONLY",
    "CHAR_CREATE_CHARACTER_GOLD_LIMIT",
    "CHAR_CREATE_FORCE_LOGIN",
    "CHAR_DELETE_IN_PROGRESS",
    "CHAR_DELETE_SUCCESS",
    "CHAR_DELETE_FAILED",
    "CHAR_DELETE_FAILED_LOCKED_FOR_TRANSFER",
    "CHAR_DELETE_FAILED_GUILD_LEADER",
    "CHAR_DELETE_FAILED_ARENA_CAPTAIN",
    "CHAR_LOGIN_IN_PROGRESS",
    "CHAR_LOGIN_SUCCESS",
    "CHAR_LOGIN_NO_WORLD",
    "CHAR_LOGIN_DUPLICATE_CHARACTER",
    "CHAR_LOGIN_NO_INSTANCES",
    "CHAR_LOGIN_FAILED",
    "CHAR_LOGIN_DISABLED",
    "CHAR_LOGIN_NO_CHARACTER",
    "CHAR_LOGIN_LOCKED_FOR_TRANSFER",
    "CHAR_LOGIN_LOCKED_BY_BILLING",
    "CHAR_LOGIN_LOCKED_BY_MOBILE_AH",
    "CHAR_NAME_SUCCESS",
    "CHAR_NAME_FAILURE",
    "CHAR_NAME_NO_NAME",
    "CHAR_NAME_TOO_SHORT",
    "CHAR_NAME_TOO_LONG",
    "CHAR_NAME_INVALID_CHARACTER",
    "CHAR_NAME_MIXED_LANGUAGES",
    "CHAR_NAME_PROFANE",
    "CHAR_NAME_RESERVED",
    "CHAR_NAME_INVALID_APOSTROPHE",
    "CHAR_NAME_MULTIPLE_APOSTROPHES",
    "CHAR_NAME_THREE_CONSECUTIVE",
    "CHAR_NAME_INVALID_SPACE",
    "CHAR_NAME_CONSECUTIVE_SPACES",
    "CHAR_NAME_RUSSIAN_CONSECUTIVE_SILENT_CHARACTERS",
    "CHAR_NAME_RUSSIAN_SILENT_CHARACTER_AT_BEGINNING_OR_END",
    "CHAR_NAME_DECLENSION_DOESNT_MATCH_BASE_NAME",
};

char ClientServices::s_accountName[1280];

REALM_INFO ClientServices::m_selectRealmInfo;

ClientConnection* g_clientConnection;

ClientServices* ClientServices::m_instance;

bool ClientServices::s_newLogin;

bool ClientServices::m_selectRealmInfoValid;

Login* ClientServices::s_loginObj;

static char s_statusText[256];

RealmResponse* ClientServices::s_clientRealmResponse;

ClientConnection* ClientServices::s_currentConnection;

CHARACTER_INFO ClientServices::s_characterInfo;

static CLIENTCDKEY s_cdKey;

static bool s_cdKeyLoaded;

static const char* s_processorVendors[] = { "Unknown", "intel", "AMD", "PPC" };

static void LogConnectionStatus(WOWCS_OPS op, int32_t errorCode, int32_t initiating, int32_t result) {
    char opText[32];
    char errorText[32];

    switch (op) {
        case COP_NONE:
            SStrCopy(opText, "COP_NONE", sizeof(opText));
            break;

        case COP_INIT:
            SStrCopy(opText, "COP_INIT", sizeof(opText));
            break;

        case COP_CONNECT:
            SStrCopy(opText, "COP_CONNECT", sizeof(opText));
            break;

        case COP_AUTHENTICATE:
            SStrCopy(opText, "COP_AUTHENTICATE", sizeof(opText));
            break;

        case COP_CREATE_ACCOUNT:
            SStrCopy(opText, "COP_CREATE_ACCOUNT", sizeof(opText));
            break;

        case COP_CREATE_CHARACTER:
            SStrCopy(opText, "COP_CREATE_CHARACTER", sizeof(opText));
            break;

        case COP_GET_CHARACTERS:
            SStrCopy(opText, "COP_GET_CHARACTERS", sizeof(opText));
            break;

        case COP_DELETE_CHARACTER:
            SStrCopy(opText, "COP_DELETE_CHARACTER", sizeof(opText));
            break;

        case COP_LOGIN_CHARACTER:
            SStrCopy(opText, "COP_LOGIN_CHARACTER", sizeof(opText));
            break;

        case COP_GET_REALMS:
            SStrCopy(opText, "COP_GET_REALMS", sizeof(opText));
            break;

        case COP_WAIT_QUEUE:
            SStrCopy(opText, "COP_WAIT_QUEUE", sizeof(opText));
            break;

        default:
            SStrPrintf(opText, sizeof(opText), "%d", op);
            break;
    }

    switch (errorCode) {
        case ResponseCodes::RESPONSE_SUCCESS:
            SStrCopy(errorText, "RESPONSE_SUCCESS", sizeof(errorText));
            break;

        case ResponseCodes::RESPONSE_FAILURE:
            SStrCopy(errorText, "RESPONSE_FAILURE", sizeof(errorText));
            break;

        case ResponseCodes::RESPONSE_CANCELLED:
            SStrCopy(errorText, "RESPONSE_CANCELLED", sizeof(errorText));
            break;

        case ResponseCodes::RESPONSE_DISCONNECTED:
            SStrCopy(errorText, "RESPONSE_DISCONNECTED", sizeof(errorText));
            break;

        case ResponseCodes::RESPONSE_FAILED_TO_CONNECT:
            SStrCopy(errorText, "RESPONSE_FAILED_TO_CONNECT", sizeof(errorText));
            break;

        case ResponseCodes::RESPONSE_CONNECTED:
            SStrCopy(errorText, "RESPONSE_CONNECTED", sizeof(errorText));
            break;

        case ResponseCodes::RESPONSE_VERSION_MISMATCH:
            SStrCopy(errorText, "RESPONSE_VERSION_MISMATCH", sizeof(errorText));
            break;

        case ResponseCodes::CSTATUS_CONNECTING:
            SStrCopy(errorText, "CSTATUS_CONNECTING", sizeof(errorText));
            break;

        case ResponseCodes::CSTATUS_NEGOTIATING_SECURITY:
            SStrCopy(errorText, "CSTATUS_NEGOTIATING_SECURITY", sizeof(errorText));
            break;

        case ResponseCodes::CSTATUS_NEGOTIATION_COMPLETE:
            SStrCopy(errorText, "CSTATUS_NEGOTIATION_COMPLETE", sizeof(errorText));
            break;

        case ResponseCodes::CSTATUS_NEGOTIATION_FAILED:
            SStrCopy(errorText, "CSTATUS_NEGOTIATION_FAILED", sizeof(errorText));
            break;

        case ResponseCodes::CSTATUS_AUTHENTICATING:
            SStrCopy(errorText, "CSTATUS_AUTHENTICATING", sizeof(errorText));
            break;

        case ResponseCodes::AUTH_OK:
            SStrCopy(errorText, "AUTH_OK", sizeof(errorText));
            break;

        case ResponseCodes::AUTH_FAILED:
            SStrCopy(errorText, "AUTH_FAILED", sizeof(errorText));
            break;

        case ResponseCodes::AUTH_REJECT:
            SStrCopy(errorText, "AUTH_REJECT", sizeof(errorText));
            break;

        case ResponseCodes::AUTH_BAD_SERVER_PROOF:
            SStrCopy(errorText, "AUTH_BAD_SERVER_PROOF", sizeof(errorText));
            break;

        case ResponseCodes::AUTH_UNAVAILABLE:
            SStrCopy(errorText, "AUTH_UNAVAILABLE", sizeof(errorText));
            break;

        case ResponseCodes::AUTH_SYSTEM_ERROR:
            SStrCopy(errorText, "AUTH_SYSTEM_ERROR", sizeof(errorText));
            break;

        case ResponseCodes::AUTH_BILLING_ERROR:
            SStrCopy(errorText, "AUTH_BILLING_ERROR", sizeof(errorText));
            break;

        case ResponseCodes::AUTH_BILLING_EXPIRED:
            SStrCopy(errorText, "AUTH_BILLING_EXPIRED", sizeof(errorText));
            break;

        case ResponseCodes::AUTH_VERSION_MISMATCH:
            SStrCopy(errorText, "AUTH_VERSION_MISMATCH", sizeof(errorText));
            break;

        case ResponseCodes::AUTH_UNKNOWN_ACCOUNT:
            SStrCopy(errorText, "AUTH_UNKNOWN_ACCOUNT", sizeof(errorText));
            break;

        case ResponseCodes::AUTH_INCORRECT_PASSWORD:
            SStrCopy(errorText, "AUTH_INCORRECT_PASSWORD", sizeof(errorText));
            break;

        case ResponseCodes::AUTH_SESSION_EXPIRED:
            SStrCopy(errorText, "AUTH_SESSION_EXPIRED", sizeof(errorText));
            break;

        case ResponseCodes::AUTH_SERVER_SHUTTING_DOWN:
            SStrCopy(errorText, "AUTH_SERVER_SHUTTING_DOWN", sizeof(errorText));
            break;

        case ResponseCodes::AUTH_ALREADY_LOGGING_IN:
            SStrCopy(errorText, "AUTH_ALREADY_LOGGING_IN", sizeof(errorText));
            break;

        case ResponseCodes::AUTH_LOGIN_SERVER_NOT_FOUND:
            SStrCopy(errorText, "AUTH_LOGIN_SERVER_NOT_FOUND", sizeof(errorText));
            break;

        case ResponseCodes::AUTH_WAIT_QUEUE:
            SStrCopy(errorText, "AUTH_WAIT_QUEUE", sizeof(errorText));
            break;

        case ResponseCodes::REALM_LIST_IN_PROGRESS:
            SStrCopy(errorText, "REALM_LIST_IN_PROGRESS", sizeof(errorText));
            break;

        case ResponseCodes::REALM_LIST_SUCCESS:
            SStrCopy(errorText, "REALM_LIST_SUCCESS", sizeof(errorText));
            break;

        case ResponseCodes::REALM_LIST_FAILED:
            SStrCopy(errorText, "REALM_LIST_FAILED", sizeof(errorText));
            break;

        case ResponseCodes::REALM_LIST_INVALID:
            SStrCopy(errorText, "REALM_LIST_INVALID", sizeof(errorText));
            break;

        case ResponseCodes::REALM_LIST_REALM_NOT_FOUND:
            SStrCopy(errorText, "REALM_LIST_REALM_NOT_FOUND", sizeof(errorText));
            break;

        case ResponseCodes::CHAR_DELETE_FAILED_GUILD_LEADER:
            SStrCopy(errorText, "CHAR_DELETE_FAILED_GUILD_LEADER", sizeof(errorText));
            break;

        case ResponseCodes::CHAR_DELETE_FAILED_ARENA_CAPTAIN:
            SStrCopy(errorText, "CHAR_DELETE_FAILED_ARENA_CAPTAIN", sizeof(errorText));
            break;

        default:
            SStrPrintf(errorText, sizeof(errorText), "%d", errorCode);
            break;
    }

    if (initiating) {
        CGlueMgr::LogConnectionStatus("ClientConnection %s: %s code=%s %s", "Initiating", opText, errorText, "");
    } else {
        CGlueMgr::LogConnectionStatus("ClientConnection %s: %s code=%s %s", "Completed", opText, errorText, result ? "result=TRUE" : "result=FALSE");
    }
}

ClientConnection::ClientConnection(RealmResponse* realmResponse) : RealmConnection(realmResponse) {
    this->m_connected = 0;
    this->m_characterLoggedIn = 0;
    this->m_inGame = 0;
    this->m_statusComplete = 1;
    this->m_statusResult = 1;
    this->m_statusOp = COP_NONE;
    this->m_errorCode = RESPONSE_SUCCESS;
    this->m_cleanup = nullptr;
    this->m_quitAfterLogout = 0;
    this->m_loggingOut = 0;
    this->m_realmConnectPending = 0;
}

ClientConnection::~ClientConnection() = default;

void ClientServices::LoadCDKey() {
    memset(&s_cdKey, 0, sizeof(s_cdKey));

    SArchive* archive;

    if (!SFile::OpenArchive("Data\\base.MPQ", 100, System_SFile::ARCHIVE_FLAG_INITIALIZE_TABLES_ON_OPEN, &archive) || !archive) {
        return;
    }

    void* data;
    uint32_t size = sizeof(s_cdKey.m_key);

    if (SFile::ReadFile(archive, "telemetry.dat", &data, &size, 0, 0, nullptr) && data) {
        if (size == sizeof(s_cdKey.m_key)) {
            s_cdKeyLoaded = true;
            s_cdKey.m_length = 20;
            memcpy(s_cdKey.m_key, data, sizeof(s_cdKey.m_key));
        }

        SFile::Unload(data);
    }

    SFile::CloseArchive(archive);
}

void ClientConnection::Cleanup() {
    if (this->m_cleanup) {
        this->m_cleanup();
        this->m_cleanup = nullptr;
    }
}

void ClientConnection::AccountLogin(const char* name, const char* password, int32_t region, int32_t locale) {
    STORM_ASSERT_FATAL(this->m_statusComplete == 1);
    STORM_ASSERT_FATAL(name);
    STORM_ASSERT_FATAL(password);

    this->Initiate(COP_AUTHENTICATE, CSTATUS_AUTHENTICATING, nullptr);
}

void ClientConnection::Disconnect() {
    this->NetClient::Disconnect();
    this->m_connected = 0;
    WardenClient_Destroy();
}

ClientConnection* ClientServices::Connection() {
    STORM_ASSERT_FATAL(ClientServices::s_currentConnection);

    return ClientServices::s_currentConnection;
}

Login* ClientServices::LoginConnection() {
    return ClientServices::s_loginObj;
}

void ClientServices::Send2(CDataStore* msg) {
    STORM_ASSERT_FATAL(ClientServices::s_currentConnection);

    ClientServices::s_currentConnection->Send(msg);
}

void ClientServices::SetMessageHandler(NETMESSAGE msgId, MESSAGE_HANDLER handler, void* param) {
    STORM_ASSERT_FATAL(handler);

    STORM_ASSERT_FATAL(ClientServices::s_currentConnection);

    ClientServices::s_currentConnection->SetMessageHandler(msgId, handler, param);
}

void ClientServices::ClearMessageHandler(NETMESSAGE msgId) {
    STORM_ASSERT_FATAL(ClientServices::s_currentConnection);

    ClientServices::s_currentConnection->ResetHandler(msgId);
}

const char* ClientServices::GetSelectedRealmName() {
    if (!ClientServices::s_realmNameVar) {
        ClientServices::s_realmNameVar = CVar::Register("realmName", "Last realm connected to", CVAR_FLAGS::CVAR_NONE, "", nullptr, CATEGORY_NET, false, nullptr, false);
    }

    return ClientServices::s_realmNameVar->m_stringValue.m_str;
}

REALM_INFO* ClientServices::GetSelectedRealm() {
    return ClientServices::m_selectRealmInfoValid ? &ClientServices::m_selectRealmInfo : nullptr;
}

void ClientConnection::Cancel(int32_t errorCode) {
    this->Complete(0, errorCode);
}

void ClientServices::FileData(const uint8_t* data, uint32_t size) {
    CGlueMgr::DownloadFeed(data, size);
}

const char* ClientServices::GetErrorToken(int32_t errorCode) {
    if (static_cast<uint32_t>(errorCode - 1) > 0x66) {
        return "";
    }

    return s_errorTokens[errorCode];
}

int32_t ClientServices::CharacterValidateName(const char* name) {
    return static_cast<int32_t>(ValidateCharacterNameConst(s_locale, name, true, true, true, true, 0)) + CHAR_NAME_SUCCESS;
}

int32_t ClientServices::CharacterValidateDeclension(const char* name, const char* declension) {
    return static_cast<int32_t>(ValidateCharacterNameDeclension(s_locale, name, declension)) + CHAR_NAME_SUCCESS;
}

int32_t ClientConnection::PollStatus(WOWCS_OPS& op, const char** text, int32_t& result, int32_t& errorCode) {
    op = this->m_statusOp;
    errorCode = this->m_errorCode;
    result = this->m_statusResult;

    if (!this->m_statusComplete) {
        *text = "";
        return this->m_statusComplete;
    }

    const char* token = errorCode >= 0 && errorCode < static_cast<int32_t>(sizeof(s_errorTokens) / sizeof(s_errorTokens[0])) ? FrameScript_GetText(s_errorTokens[errorCode], -1, GENDER_NOT_APPLICABLE) : nullptr;

    if (!token) {
        SStrPrintf(s_statusText, sizeof(s_statusText), "(%i)", errorCode);
        *text = s_statusText;
        return this->m_statusComplete;
    }

    if (errorCode == AUTH_WAIT_QUEUE) {
        SStrPrintf(s_statusText, sizeof(s_statusText), FrameScript_GetFormat(s_errorTokens[errorCode], -1, GENDER_NOT_APPLICABLE), ClientServices::Connection()->m_queuePosition);
        *text = s_statusText;
        return this->m_statusComplete;
    }

    *text = token;
    return this->m_statusComplete;
}

void ClientServices::Destroy() {
    ClientServices::m_selectRealmInfoValid = false;

    if (ClientServices::s_loginObj) {
        ClientServices::s_loginObj->Logoff();
    }

    ConsoleCommandUnregister("logout");

    if (g_clientConnection) {
        if (g_clientConnection->m_connected) {
            g_clientConnection->Disconnect();
        }

        delete g_clientConnection;
        g_clientConnection = nullptr;
    }

    if (ClientServices::s_loginObj) {
        delete ClientServices::s_loginObj;
        ClientServices::s_loginObj = nullptr;
    }

    if (ClientServices::s_clientRealmResponse) {
        delete ClientServices::s_clientRealmResponse;
        ClientServices::s_clientRealmResponse = nullptr;
    }

    if (ClientServices::m_instance) {
        delete ClientServices::m_instance;
        ClientServices::m_instance = nullptr;
    }
}

void ClientConnection::CharacterForceLogout() {
    this->CharacterLogout(false, true);
}

void ClientServices::Initialize() {
    if (!g_clientConnection) {
        ClientServices::s_clientRealmResponse = new (__FILE__, __LINE__) ClientRealmResponseAdapter();
        g_clientConnection = new (__FILE__, __LINE__) ClientConnection(ClientServices::s_clientRealmResponse);

        STORM_ASSERT_FATAL(g_clientConnection);
    }

    ClientServices::s_currentConnection = g_clientConnection;
    ConsoleCommandRegister("logout", ConsoleCommand_Logout, CATEGORY_DEFAULT, nullptr);
}

int32_t SendBugOpcode(uint32_t suggestion, const char* text) {
    if (!text || !*text) {
        return 0;
    }

    char info[4096] = { 0 };
    char line[256];
    char name[256];
    uint32_t size = sizeof(name);

    if (OsGetUserName(name, &size)) {
        SStrPrintf(line, sizeof(line), "Username:\t%s\n", name);
        SStrPack(info, line, sizeof(info));
    }

    size = sizeof(name);

    if (OsGetComputerName(name, &size)) {
        SStrPrintf(line, sizeof(line), "Computer:\t%s\n", name);
        SStrPack(info, line, sizeof(info));
    }

    SStrPrintf(line, sizeof(line), "Processors:\t%u\n", OsGetNumberOfProcessors());
    SStrPack(info, line, sizeof(info));
    int32_t vendor;
    OsGetProcessorFeaturesEx(vendor);

    if (static_cast<uint32_t>(vendor) > OS_PROCESSOR_VENDOR_CPUID_FAILED) {
        vendor = OS_PROCESSOR_VENDOR_UNKNOWN;
    }

    SStrPrintf(line, sizeof(line), "Processor vendor:\t%s\n", s_processorVendors[vendor]);
    SStrPack(info, line, sizeof(info));
    uint64_t clocks = OsGetAsyncClocksPerSecond();
    double speed;
    char unit;

    if (clocks >= 990000000) {
        speed = static_cast<double>(clocks / 1000000);
        unit = 'G';
    } else {
        speed = static_cast<double>(clocks / 1000);
        unit = 'M';
    }

    SStrPrintf(line, sizeof(line), "Processor speed:\t%6.2f%cHz\n", speed * 0.001, unit);
    SStrPack(info, line, sizeof(info));
    SStrPrintf(line, sizeof(line), "Memory:\t%uMB\n", static_cast<uint32_t>(OsGetPhysicalMemory() >> 20));
    SStrPack(info, line, sizeof(info));
    SStrPack(info, "OS:\t\t", sizeof(info));
    OsGetVersionString(line, sizeof(line));
    SStrPack(info, line, sizeof(info));
    SStrPack(info, "\n", sizeof(info));
    SStrPrintf(line, sizeof(line), "Version:\t%s\n", "WoW [Release] Build " GAME_BUILD_STRING " (" GAME_BUILD_DATE " " GAME_BUILD_TIME ")");
    SStrPack(info, line, sizeof(info));
    const char* account = ClientServices::s_accountName[0] ? ClientServices::s_accountName : nullptr;

    if (account) {
        SStrPrintf(line, sizeof(line), "Realm:\t%s\n", ClientServices::GetSelectedRealmName());
        SStrPack(info, line, sizeof(info));
        SStrPrintf(line, sizeof(line), "Account:\t%s\n", account);
        SStrPack(info, line, sizeof(info));

        if (ClientServices::Connection() && ClientServices::Connection()->m_inGame) {
            Player player = ClntObjMgrGetActivePlayerObj();

            if (player) {
                CGUnitData* unit = &player.Fields();
                ChrRacesRec* race = g_chrRacesDB.GetRecord(unit->raceID);
                ChrClassesRec* playerClass = g_chrClassesDB.GetRecord(unit->classId);
                const char* className = playerClass ? playerClass->m_name_lang : "Unknown";
                const char* raceName = race ? race->m_name_lang : "Unknown";
                SStrPrintf(line, sizeof(line), "Character:\t%s (level %i %s %s %s)\n", Units::GetUnitName(player, nullptr, 1), player.Fields().unitFieldLevel, raceName, s_sexNames[player.Fields().sex], className);
                SStrPack(info, line, sizeof(info));
                int32_t mapId = Players::GetNewContinentID();
                MapRec* map = g_mapDB.GetRecord(mapId);

                if (map) {
                    SStrPrintf(line, sizeof(line), "Map:\t\t%u (%s)\n", mapId, map->m_Directory);
                } else {
                    SStrPrintf(line, sizeof(line), "Map:\t\t%u\n", mapId);
                }

                SStrPack(info, line, sizeof(info));

                if (CGGameUI::m_zoneText && *CGGameUI::m_zoneText) {
                    SStrPrintf(line, sizeof(line), "Zone:\t\t%s", CGGameUI::m_zoneText);
                    SStrPack(info, line, sizeof(info));

                    if (CGGameUI::m_subZoneText && *CGGameUI::m_subZoneText) {
                        SStrPrintf(line, sizeof(line), " - %s", CGGameUI::m_subZoneText);
                        SStrPack(info, line, sizeof(info));
                    }

                    SStrPack(info, "\n", sizeof(info));
                }

                C3Vector position = player->GetPosition();
                SStrPrintf(line, sizeof(line), "Position:\t%f %f %f, %f\n", position.x, position.y, position.z, player->GetFacing());
                SStrPack(info, line, sizeof(info));

                if (CGGameUI::m_lockedTarget) {
                    Unit target = Unit::Find(CGGameUI::m_lockedTarget);

                    if (target) {
                        SStrPrintf(line, sizeof(line), "Target:\t%s\n", Units::GetUnitName(target, nullptr, 1));
                        SStrPack(info, line, sizeof(info));
                    }
                }

                SStrPrintf(line, sizeof(line), "Auras:\n");
                SStrPack(info, line, sizeof(info));
                SpellRec spell;

                for (uint32_t i = 0; i < Units::GetAuraCount(player); i++) {
                    int32_t spellId = Units::GetAuraSpellId(player, i);

                    if (!spellId) {
                        continue;
                    }

                    const char* spellName = g_spellDB.GetRecord(spellId, &spell) ? spell.m_name_lang : "UNKNOWN";
                    SStrPrintf(line, sizeof(line), "\t%s(%d)\n", spellName, spellId);
                    SStrPack(info, line, sizeof(info));
                }
            }
        }
    }

    uint32_t infoSize = SStrLen(info) + 1;
    uint32_t textSize = SStrLen(text) + 1;
    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_BUG));
    msg.Put(suggestion);
    msg.Put(infoSize);
    msg.PutData(info, infoSize);
    msg.Put(textSize);
    msg.PutData(text, textSize);
    msg.Finalize();
    ClientServices::Send2(&msg);
    return 1;
}

void ClientServices::Logon(const char* username, const char* password) {
    if (ClientServices::s_newLogin) {
        if (ClientServices::s_loginObj) {
            delete ClientServices::s_loginObj;
            ClientServices::s_loginObj = nullptr;
        }

        ClientServices::s_newLogin = false;
    }

    bool battlenet = SStrChr(username, '@') != nullptr;

    if (ClientServices::s_loginObj && ((ClientServices::s_loginObj->GetLoginServerType() == LOGIN_SERVER_TYPE_BATTLENET && !battlenet) || (ClientServices::s_loginObj->GetLoginServerType() == LOGIN_SERVER_TYPE_GRUNT && battlenet))) {
        delete ClientServices::s_loginObj;
        ClientServices::s_loginObj = nullptr;
    }

    if (!ClientServices::s_loginObj) {
        if (battlenet) {
            ClientServices::s_loginObj = new (__FILE__, __LINE__) BattlenetLogin();
        } else {
            ClientServices::s_loginObj = new (__FILE__, __LINE__) GruntLogin();
        }

        ClientServices::s_loginObj->Init(ClientServices::CreateLoginResponse());
    }

    ClientServices::s_loginObj->SetRawAccountName(username);

    char accountName[1280];

    if (ClientServices::s_decorateAccountName->m_intValue) {
        switch (s_locale) {
            case LOCALE_en_US:
            case LOCALE_es_MX:
                SStrPrintf(accountName, sizeof(accountName), s_region == 3 ? "%s#EU" : "%s#US", username);
                break;

            case LOCALE_ko_KR:
                SStrPrintf(accountName, sizeof(accountName), "%s#KR", username);
                break;

            case LOCALE_fr_FR:
            case LOCALE_de_DE:
            case LOCALE_es_ES:
            case LOCALE_ru_RU:
                SStrPrintf(accountName, sizeof(accountName), "%s#EU", username);
                break;

            case LOCALE_zh_CN:
            case LOCALE_zh_TW:
                SStrPrintf(accountName, sizeof(accountName), "%s#CN", username);
                break;

            default:
                break;
        }
    } else {
        SStrPrintf(accountName, sizeof(accountName), "%s", username);
    }

    ClientServices::s_loginObj->SetLogonCreds(accountName, password);

    const char* portal = ClientServices::s_loginObj->GetLoginServerType() == LOGIN_SERVER_TYPE_BATTLENET ? ClientServices::s_portalVar->m_stringValue.m_str : "";
    const char* realmList = ClientServices::s_loginObj->GetLoginServerType() == LOGIN_SERVER_TYPE_BATTLENET ? ClientServices::s_realmListBNVar->m_stringValue.m_str : ClientServices::s_realmListVar->m_stringValue.m_str;
    ClientServices::s_loginObj->Logon(realmList, portal);
}

static char s_clientStamp[88];

char* ClientServices::GetClientStamp() {
    const char* account = ClientServices::s_accountName[0] ? ClientServices::s_accountName : nullptr;
    REALM_INFO* realm = ClientServices::m_selectRealmInfoValid ? &ClientServices::m_selectRealmInfo : nullptr;
    uint32_t time;
    WowTime::WowEncodeTime(time, &g_clientGameTime);
    memset(s_clientStamp, 0, sizeof(s_clientStamp));

    if (!account || !realm) {
        return s_clientStamp;
    }

    SStrCopy(s_clientStamp, account, 64);
    const char* address = realm->realmAddress;
    *reinterpret_cast<uint32_t*>(&s_clientStamp[64]) = time;
    const char* source = &address[SStrLen(address)];
    memset(&s_clientStamp[68], '0', 17);

    // The address is read from its end, each number into its own place of the stamp: never before the start of the
    // address, never outside the place.
    auto copyNumber = [&source, address](int32_t first, int32_t last, bool digitsOnly) {
        char* dest = &s_clientStamp[last];

        while (source > address && dest >= &s_clientStamp[first] && (!digitsOnly || (source[-1] >= '0' && source[-1] <= '9'))) {
            *dest-- = *--source;
        }

        // The separator before the number.
        if (source > address) {
            source--;
        }
    };

    copyNumber(80, 84, true);
    copyNumber(77, 79, true);
    copyNumber(74, 76, true);
    copyNumber(71, 73, true);
    copyNumber(68, 70, false);

    s_clientStamp[85] = static_cast<char>(0xFF);
    s_clientStamp[86] = 63;
    s_clientStamp[87] = 15;
    return s_clientStamp;
}

void ClientServices::LoginServerStatus(LOGIN_STATE state, LOGIN_RESULT result, const char* addressString, const char* stateString, const char* resultString, uint16_t flags) {
    CGlueMgr::SetLoginStateAndResult(state, result, addressString, stateString, resultString, flags);

    if (state != LOGIN_STATE_AUTHENTICATED) {
        return;
    }

    LoginData loginData;
    SStrCopy(loginData.m_account, ClientServices::s_loginObj->m_username, sizeof(loginData.m_account));
    loginData.m_loginServerID = ClientServices::s_loginObj->GetServerId();
    memcpy(loginData.m_sessionKey, ClientServices::s_loginObj->m_sessionKey, sizeof(loginData.m_sessionKey));
    loginData.m_loginServerType = ClientServices::s_loginObj->GetLoginServerType();

    STORM_ASSERT_FATAL(ClientServices::s_currentConnection);

    ClientServices::s_currentConnection->SetLoginData(&loginData);
    SStrCopy(ClientServices::s_accountName, loginData.m_account, sizeof(ClientServices::s_accountName));
    CGlueMgr::SetCurrentAccount(loginData.m_account);
    InitializeAddOns(loginData.m_account);
    CVar::DeleteAccountCVars();
}

inline void CommandManager::InternalSend(CDataStore* msg) {
    STORM_ASSERT(this->m_rc);
    this->m_rc->Send(msg);
}

void ClientServices::SendPacket(CDataStore* msg) {
    StaticSingleton<CommandManager>::Instance()->InternalSend(msg);
}

LOGIN_SERVER_TYPE ClientServices::GetLoginServerType() {
    STORM_ASSERT_RECOVERABLE(ClientServices::LoginConnection());

    if (!ClientServices::LoginConnection()) {
        return LOGIN_SERVER_TYPE_GRUNT;
    }

    return ClientServices::LoginConnection()->GetLoginServerType();
}

LoginResponse* ClientServices::CreateLoginResponse() {
    if (!ClientServices::m_instance) {
        ClientServices::m_instance = new (__FILE__, __LINE__) ClientServices;
    }

    return ClientServices::m_instance;
}

void ClientConnection::Initiate(WOWCS_OPS op, int32_t errorCode, void (*cleanup)()) {
    this->m_cleanup = cleanup;
    this->m_statusOp = op;
    this->m_errorCode = errorCode;
    this->m_statusComplete = 0;
    LogConnectionStatus(op, errorCode, 1, 0);
}

void ClientServices::GetRealmList() {
    ClientConnection* connection = ClientServices::s_currentConnection;

    if (!connection) {
        SErrDisplayAppFatalMessage("", "", 0);
    }

    connection->Initiate(COP_GET_REALMS, REALM_LIST_IN_PROGRESS, nullptr);

    if (ClientServices::s_loginObj->IsLoggedOn()) {
        ClientServices::s_loginObj->GetRealmList();
    } else {
        ClientServices::s_loginObj->Reconnect();
    }
}

void ClientConnection::Complete(int32_t result, int32_t errorCode) {
    this->Cleanup();

    this->m_statusResult = result;
    this->m_errorCode = errorCode;
    this->m_statusComplete = 1;
    LogConnectionStatus(this->m_statusOp, errorCode, 0, result);
}

bool ClientServices::GetCdKeys(Grunt::CdKey& cdKey) {
    if (!s_cdKeyLoaded) {
        return false;
    }

    Grunt::CdKey::Info* info = cdKey.m_keys.New();
    cdKey.m_count = 1;
    memcpy(info, &s_cdKey, sizeof(*info));

    return true;
}

void ClientServices::RealmEnumCallback(uint32_t result) {
    STORM_ASSERT_FATAL(ClientServices::s_currentConnection);

    if (result == 1) {
        ClientServices::s_currentConnection->Complete(0, AUTH_SESSION_EXPIRED);
        return;
    }

    if (result == 3 || result == 2 || result == 4) {
        ClientServices::s_currentConnection->Complete(0, REALM_LIST_FAILED);
        return;
    }

    ClientConnection* connection = ClientServices::s_currentConnection;

    if (connection->m_statusOp != COP_CONNECT || connection->m_realmConnectPending) {
        if (connection->m_statusOp == COP_GET_REALMS) {
            connection->Complete(1, REALM_LIST_SUCCESS);
        }

        return;
    }

    if (ClientServices::s_loginObj->GetLoginServerType() == LOGIN_SERVER_TYPE_BATTLENET) {
        if (ClientServices::m_selectRealmInfoValid || ClientServices::SetSelectedRealmInfo(0)) {
            connection->m_realmConnectPending = 1;
            ClientServices::s_loginObj->JoinRealm(ClientServices::m_selectRealmInfo.regionId, ClientServices::m_selectRealmInfo.battlegroupId, ClientServices::m_selectRealmInfo.realmId);
        } else {
            ClientServices::Connection()->Complete(0, REALM_LIST_REALM_NOT_FOUND);
        }
    } else {
        connection->m_realmConnectPending = 1;
        ClientServices::ConnectToSelectedServer();
    }
}

int32_t ClientConnection::HandleConnect() {
    this->Complete(1, RESPONSE_CONNECTED);
    this->m_connected = 1;
    WardenClient_Initialize();

    return this->NetClient::HandleConnect();
}

int32_t ClientConnection::HandleDisconnect() {
    this->Cleanup();

    this->m_statusComplete = 1;
    this->m_connected = 0;
    this->m_loggingOut = 0;
    WardenClient_Destroy();

    return this->NetClient::HandleDisconnect();
}

int32_t ClientConnection::HandleCantConnect() {
    this->Complete(0, RESPONSE_FAILED_TO_CONNECT);
    this->m_connected = 0;
    WardenClient_Destroy();

    return this->NetClient::HandleCantConnect();
}

void ClientConnection::Connect() {
    STORM_ASSERT_FATAL(this->m_statusComplete == 1);

    CGlueMgr::ResetQueueState();
    this->m_realmConnectPending = 0;
    this->Initiate(COP_CONNECT, CSTATUS_CONNECTING, nullptr);

    if (this->m_connected) {
        this->Complete(1, RESPONSE_CONNECTED);
    }

    ClientServices::s_loginObj->GetRealmList();
}

bool ClientServices::SetSelectedRealmInfo(BOOL force) {
    LoginResponse* response = ClientServices::CreateLoginResponse();

    if (!response) {
        return false;
    }

    for (uint32_t i = 0; i < response->m_realmList.m_count; i++) {
        REALM_INFO* realm = &response->m_realmList.m_data[i];

        if (!SStrCmpUTF8I(realm->realmName, ClientServices::GetSelectedRealmName(), STORM_MAX_STR)) {
            if (!(realm->flags & REALM_FLAG_INVALID) || force) {
                ClientServices::m_selectRealmInfoValid = true;
                memcpy(&ClientServices::m_selectRealmInfo, realm, sizeof(ClientServices::m_selectRealmInfo));
                return true;
            }

            break;
        }
    }

    ClientServices::m_selectRealmInfoValid = false;

    return false;
}

void ClientServices::ConnectToSelectedServer() {
    if (!ClientServices::m_selectRealmInfoValid && !ClientServices::SetSelectedRealmInfo(0)) {
        ClientServices::Connection()->Complete(0, REALM_LIST_REALM_NOT_FOUND);
        return;
    }

    if (ClientServices::Connection()->GetNetState() != NS_INITIALIZED) {
        ClientServices::Connection()->Complete(0, REALM_LIST_REALM_NOT_FOUND);
        return;
    }

    ClientServices::s_currentConnection->SetSelectedRealm(ClientServices::m_selectRealmInfo.regionId, ClientServices::m_selectRealmInfo.battlegroupId, ClientServices::m_selectRealmInfo.realmId);
    ClientServices::Connection()->NetClient::Connect(ClientServices::m_selectRealmInfo.realmAddress);
}

bool ClientServices::SelectRealm(const char* realmName) {
    STORM_ASSERT_FATAL(ClientServices::s_realmNameVar);

    ClientServices::s_realmNameVar->Set(realmName, true, false, false, true);

    return ClientServices::SetSelectedRealmInfo(1);
}

REALM_INFO* ClientServices::GetRealmInfoByIndex(uint32_t index) {
    if (index < ClientServices::CreateLoginResponse()->m_realmList.Count()) {
        return &ClientServices::CreateLoginResponse()->m_realmList[index];
    }

    return nullptr;
}

void ClientConnection::HandleAuthResult(int32_t result) {
    this->Complete(result == AUTH_OK, result);
}

void ClientConnection::GetCharacterList() {
    this->Initiate(COP_GET_CHARACTERS, CHAR_LIST_RETRIEVING, nullptr);

    if (this->m_connected) {
        this->RequestCharacterEnum();
    } else {
        this->Cancel(RESPONSE_FAILED_TO_CONNECT);
    }
}

void ClientRealmResponseAdapter::AddOnListReceived(RealmConnection* connection) {
    FrameScript_SignalEvent(GLUE_EVENT_ADDON_LIST_UPDATE, nullptr);
}

void ClientRealmResponseAdapter::HandleAuthResponse(RealmConnection* connection, uint8_t result) {
    ClientConnection* clientConnection = static_cast<ClientConnection*>(connection);

    if (result == AUTH_WAIT_QUEUE) {
        clientConnection->m_statusOp = COP_WAIT_QUEUE;
        clientConnection->m_errorCode = AUTH_WAIT_QUEUE;
        clientConnection->m_statusComplete = 0;
        LogConnectionStatus(COP_WAIT_QUEUE, AUTH_WAIT_QUEUE, 1, 1);
        CGlueMgr::UpdateWaitQueue(clientConnection->m_queuePosition);
    } else {
        clientConnection->HandleAuthResult(result);
    }

    AccountDataInitialize(true);
}

void ClientRealmResponseAdapter::CharacterListReceived(RealmConnection* connection, const TSFixedArray<CHARACTER_INFO>& characters, int32_t success) {
    ClientConnection* clientConnection = static_cast<ClientConnection*>(connection);

    if (success) {
        clientConnection->Complete(1, CHAR_LIST_RETRIEVED);
    } else {
        clientConnection->Complete(0, CHAR_LIST_FAILED);
    }
}

int32_t ClientConnection::EnumerateCharacters(void (*callback)(CHARACTER_INFO& info, void* param), void* param) {
    STORM_ASSERT_FATAL(callback);

    int32_t count = this->m_characterList.Count();

    for (int32_t i = 0; i < count; i++) {
        callback(this->m_characterList.m_data[i], param);
    }

    return count;
}

int32_t ClientServices::ValidDisconnect(const void* connection) {
    if (!connection || !ClientServices::s_currentConnection) {
        SErrDisplayAppFatalMessage("", "", 0);
    }

    return connection == ClientServices::s_currentConnection;
}

const char* ClientServices::GetAccountName() {
    return ClientServices::s_accountName[0] ? ClientServices::s_accountName : nullptr;
}

void ClientServices::SetAccountName(const char* accountName) {
    STORM_ASSERT_FATAL(accountName);

    SStrCopy(ClientServices::s_accountName, accountName, sizeof(ClientServices::s_accountName));
}

void ClientServices::SetCharacterInfo(const CHARACTER_INFO* info) {
    STORM_ASSERT_FATAL(info);

    memcpy(&ClientServices::s_characterInfo, info, sizeof(ClientServices::s_characterInfo));
}

CHARACTER_INFO* ClientServices::GetCharacterInfo() {
    return &ClientServices::s_characterInfo;
}

const char* ClientServices::GetCharacterName() {
    return ClientServices::s_characterInfo.name[0] ? ClientServices::s_characterInfo.name : nullptr;
}

void ClientConnection::HandleCharacterCreate(uint8_t result) {
    this->Complete(result == CHAR_CREATE_SUCCESS, result);
}

void ClientConnection::RequestCharacterCreate(const CHARACTER_CREATE_INFO& info) {
    // What an extension has to tell the server about the character goes before the request.
    ExtensionTables::CharacterCreate();

    this->Initiate(COP_CREATE_CHARACTER, CHAR_CREATE_IN_PROGRESS, nullptr);

    if (!this->m_connected) {
        this->Cancel(RESPONSE_FAILED_TO_CONNECT);
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_CHAR_CREATE));
    msg.PutString(info.name);
    msg.Put(info.raceID);
    msg.Put(info.classID);
    msg.Put(info.sexID);
    msg.Put(info.skinID);
    msg.Put(info.faceID);
    msg.Put(info.hairStyleID);
    msg.Put(info.hairColorID);
    msg.Put(info.facialHairStyleID);
    msg.Put(info.outfitID);
    msg.Finalize();
    this->Send(&msg);
}

void ClientConnection::CharacterLogin(WOWGUID guid, int32_t unknown2) {
    this->Initiate(COP_LOGIN_CHARACTER, CHAR_LOGIN_IN_PROGRESS, nullptr);

    if (!this->m_connected) {
        this->Cancel(RESPONSE_FAILED_TO_CONNECT);
        return;
    }

    this->RequestCharacterLogin(guid, unknown2);
    this->m_characterLoggedIn = 1;
}

int32_t ClientConnection::CharacterLoggingOut() {
    return this->m_loggingOut;
}

void ClientConnection::CharacterSetInGame(int32_t state) {
    this->Complete(1, CHAR_LOGIN_SUCCESS);
    this->m_inGame = state;

    if (this->m_loggingOut) {
        FrameScript_SignalEvent(SCRIPT_EVENT_LOGOUT_CANCEL, nullptr);
        this->m_loggingOut = 0;
    }
}

void ClientConnection::HandleCharacterDelete(uint8_t result) {
    this->Complete(result == CHAR_DELETE_SUCCESS, result);
}

void ClientConnection::RequestCharacterDelete(WOWGUID guid) {
    this->Initiate(COP_DELETE_CHARACTER, CHAR_DELETE_IN_PROGRESS, nullptr);

    if (!this->m_connected) {
        this->Cancel(RESPONSE_FAILED_TO_CONNECT);
        return;
    }

    CDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_CHAR_DELETE));
    msg.Put(guid.m_guid);
    msg.Finalize();
    this->Send(&msg);
}

void ClientRealmResponseAdapter::GameServerResult(RealmConnection* connection, const char* message1, const char* message2, const char* message3) {
}

void ClientRealmResponseAdapter::LoginServerResult(LOGIN_STATE state, LOGIN_RESULT result, const char* message1, const char* message2, const char* message3) {
}

void ClientRealmResponseAdapter::RealmListReceived(TSFixedArray<REALM_INFO>& realms) {
}

void ClientRealmResponseAdapter::MessageReceived(RealmConnection* connection, uint32_t message) {
}

void ClientRealmResponseAdapter::OnChatReceived(RealmConnection* connection, WOWGUID guid, const char* text, uint8_t type) {
}

void ClientRealmResponseAdapter::OnAccountOnline(RealmConnection* connection, int32_t unknown2, WOWGUID guid) {
}

void ClientRealmResponseAdapter::OnAFKMonitorInfoResponse(RealmConnection* connection, WOWGUID guid, int32_t unknown3, int32_t unknown4, int32_t unknown5, int32_t unknown6) {
}

void ClientRealmResponseAdapter::HandleConnect(RealmConnection* connection) {
}

void ClientRealmResponseAdapter::HandleDisconnect(RealmConnection* connection) {
}

void ClientRealmResponseAdapter::HandleCantConnect(RealmConnection* connection) {
}

uint8_t ClientServices::GetCharacterRace() {
    return ClientServices::s_characterInfo.raceID;
}

uint8_t ClientServices::GetCharacterClass() {
    return ClientServices::s_characterInfo.classID;
}

uint8_t ClientServices::GetCharacterSex() {
    return ClientServices::s_characterInfo.sexID;
}

void ClientConnection::HandleLogoutAbortAck() {
    if (this->m_loggingOut) {
        FrameScript_SignalEvent(SCRIPT_EVENT_LOGOUT_CANCEL, nullptr);
        this->m_loggingOut = 0;
    }
}

const char* ClientServices::GetLoginServer() {
    if (ClientServices::s_loginObj->GetLoginServerType() == LOGIN_SERVER_TYPE_BATTLENET) {
        return ClientServices::s_realmListBNVar->m_stringValue.m_str;
    }

    return ClientServices::s_realmListVar->m_stringValue.m_str;
}

bool ClientServices::HasLoginServer(const char* username) {
    const char* server = ClientServices::s_realmListVar->m_stringValue.m_str;
    return SStrChr(username, '@') || (server && *server);
}

void ClientConnection::CharacterAbortLogout() {
    CDataStore netMsg;
    netMsg.Put(static_cast<uint32_t>(CMSG_LOGOUT_CANCEL));
    netMsg.Finalize();
    this->Send(&netMsg);
    this->m_loggingOut = 0;
}

void ClientConnection::HandleLogoutComplete() {
    if (this->m_inGame) {
        this->CharacterSetInGame(0);
    }

    this->m_characterLoggedIn = 0;

    STORM_ASSERT_FATAL(ClientServices::s_currentConnection);

    if (this == ClientServices::s_currentConnection) {
        ClientDestroyGame(1, 1, 0);
    }

    this->m_loggingOut = 0;

    if (this->m_quitAfterLogout) {
        ClientPostClose(STARTUP_STRING_NONE);
    }
}

void ClientServices::JoinRealmResult(uint32_t realmId, int32_t address, int32_t port, int32_t unknown4, int32_t error) {
    if (ClientServices::s_loginObj->GetLoginServerType() != LOGIN_SERVER_TYPE_BATTLENET) {
        return;
    }

    STORM_ASSERT_FATAL(ClientServices::s_currentConnection);

    if (!ClientServices::m_selectRealmInfoValid || !realmId || ClientServices::m_selectRealmInfo.realmId != realmId) {
        ClientServices::s_currentConnection->Complete(0, RESPONSE_FAILED_TO_CONNECT);
        return;
    }

    LoginData loginData;
    SStrCopy(loginData.m_account, ClientServices::s_loginObj->m_username, sizeof(loginData.m_account));
    loginData.m_loginServerID = ClientServices::s_loginObj->GetServerId();
    memcpy(loginData.m_sessionKey, ClientServices::s_loginObj->m_sessionKey, sizeof(loginData.m_sessionKey));
    loginData.m_loginServerType = ClientServices::s_loginObj->GetLoginServerType();
    ClientServices::Connection()->SetLoginData(&loginData);

    if (address || port) {
        SStrPrintf(ClientServices::m_selectRealmInfo.realmAddress, sizeof(ClientServices::m_selectRealmInfo.realmAddress), "%d.%d.%d.%d:%u", (address >> 24) & 0xFF, (address >> 16) & 0xFF, (address >> 8) & 0xFF, address & 0xFF, port);
    }

    ClientServices::ConnectToSelectedServer();
}

uint8_t ClientServices::GetCharacterLevel() {
    return ClientServices::s_characterInfo.experienceLevel;
}

void ClientConnection::CharacterLogout(bool exitAfterLogout, bool instant) {
    if ((this->m_loggingOut && !instant) || !this->m_inGame) {
        return;
    }

    STORM_ASSERT_FATAL(ClientServices::s_currentConnection);

    if (this != ClientServices::s_currentConnection) {
        this->CharacterSetInGame(0);
        this->m_characterLoggedIn = 0;
        return;
    }

    this->m_quitAfterLogout = exitAfterLogout;

    if (!instant) {
        this->m_loggingOut = 1;
    }

    CDataStore netMsg;
    netMsg.Put(static_cast<uint32_t>(instant ? CMSG_PLAYER_LOGOUT : CMSG_LOGOUT_REQUEST));
    netMsg.Finalize();
    this->Send(&netMsg);
}

int32_t ClientServices::LaunchURL(const char* url) {
    return OsLaunchURL(url);
}

void ClientServices::LoginEnterToken(const char* token) {
    STORM_ASSERT_FATAL(ClientServices::s_loginObj);

    ClientServices::s_loginObj->EnterToken(token);
}

void ClientConnection::HandleLogoutResponse(int32_t result, BOOL instant) {
    if (result) {
        CGGameUI::DisplayError(ERR_LOGOUT_FAILED);
        this->m_loggingOut = 0;
    } else if (!instant) {
        FrameScript_SignalEvent(this->m_quitAfterLogout ? SCRIPT_EVENT_PLAYER_QUITING : SCRIPT_EVENT_PLAYER_CAMPING, nullptr);
    }
}

void ClientServices::LoginEnterPIN(int32_t count, uint8_t* digits) {
    STORM_ASSERT_FATAL(ClientServices::s_loginObj);

    ClientServices::s_loginObj->EnterPIN(count, digits);
}

void ClientServices::LoginEnterMatrix(uint8_t value) {
    STORM_ASSERT_FATAL(ClientServices::s_loginObj);

    ClientServices::s_loginObj->EnterMatrix(value);
}

void ClientServices::LoginRevertMatrix() {
    STORM_ASSERT_FATAL(ClientServices::s_loginObj);

    ClientServices::s_loginObj->RevertMatrix();
}

void ClientServices::LoginCommitMatrix() {
    STORM_ASSERT_FATAL(ClientServices::s_loginObj);

    ClientServices::s_loginObj->CommitMatrix();
}

void ClientServices::LoginFinalizeMatrix() {
    STORM_ASSERT_FATAL(ClientServices::s_loginObj);

    ClientServices::s_loginObj->FinalizeMatrix();
}

void ClientServices::FileAccept(bool accept, uint64_t offset) {
    ClientServices::s_loginObj->FileAccept(accept, offset);
    ClientServices::s_newLogin = true;
}

void ClientServices::StartDownload() {
    ClientServices::s_newLogin = true;
}

void ClientServices::SendSurveyData(uint16_t size, uint8_t* data) {
    ClientServices::s_loginObj->SendSurveyData(size, data);
}

void ClientServices::SendSurveyFailed() {
    ClientServices::s_loginObj->SendSurveyFailed();
}

int32_t ClientServices::GetSurveyId() {
    return ClientServices::s_loginObj->GetSurveyId();
}

void ClientConnection::HandleCharacterLoginFailed(uint8_t result) {
    if (this->m_inGame) {
        this->CharacterSetInGame(0);
    }

    this->m_characterLoggedIn = 0;

    STORM_ASSERT_FATAL(ClientServices::s_currentConnection);

    if (this == ClientServices::s_currentConnection) {
        ClientDestroyGame(1, 1, 1);
    }

    switch (result) {
        case ClientConnection::CHARACTER_LOGIN_FAILURE::LOGIN_FAILURE_UI_NO_WORLD:
            this->Cancel(CHAR_LOGIN_NO_WORLD);
            break;

        case ClientConnection::CHARACTER_LOGIN_FAILURE::LOGIN_FAILURE_UI_DUPLICATE_CHARACTER:
            this->Cancel(CHAR_LOGIN_DUPLICATE_CHARACTER);
            break;

        case ClientConnection::CHARACTER_LOGIN_FAILURE::LOGIN_FAILURE_UI_NO_INSTANCES:
            this->Cancel(CHAR_LOGIN_NO_INSTANCES);
            break;

        case ClientConnection::CHARACTER_LOGIN_FAILURE::LOGIN_FAILURE_UI_DISABLED:
            this->Cancel(CHAR_LOGIN_DISABLED);
            break;

        case ClientConnection::CHARACTER_LOGIN_FAILURE::LOGIN_FAILURE_UI_NO_CHARACTER:
            this->Cancel(CHAR_LOGIN_NO_CHARACTER);
            break;

        case ClientConnection::CHARACTER_LOGIN_FAILURE::LOGIN_FAILURE_UI_LOCKED_FOR_TRANSFER:
            this->Cancel(CHAR_LOGIN_LOCKED_FOR_TRANSFER);
            break;

        case ClientConnection::CHARACTER_LOGIN_FAILURE::LOGIN_FAILURE_UI_LOCKED_BY_BILLING:
            this->Cancel(CHAR_LOGIN_LOCKED_BY_BILLING);
            break;

        case ClientConnection::CHARACTER_LOGIN_FAILURE::LOGIN_FAILURE_UI_LOCKED_BY_MOBILE_AH:
            this->Cancel(CHAR_LOGIN_LOCKED_BY_MOBILE_AH);
            break;

        default:
            this->Cancel(CHAR_LOGIN_FAILED);
            break;
    }
}

CVar* ClientServices::s_realmListBNVar;

CVar* ClientServices::s_portalVar;

CVar* ClientServices::s_realmListVar;

CVar* ClientServices::s_ServerAlertVar;

CVar* ClientServices::s_realmNameVar;

CVar* ClientServices::s_decorateAccountName;

void ClientServices::InitLoginServerCVars(int32_t overwrite, const char* locale) {
    if (!ClientServices::s_realmListBNVar || !ClientServices::s_realmListVar || overwrite) {
        ClientServices::s_decorateAccountName = CVar::Register("decorateAccountName", "", CVAR_FLAGS::CVAR_NONE, "0", nullptr, CATEGORY_NET, false, nullptr, false);
    }

    char localeDir[260];

    if (locale && *locale) {
        SStrPrintf(localeDir, sizeof(localeDir), "data\\%s\\", locale);
    } else {
        localeDir[0] = '\0';
    }

    char path[260];

    if (!ClientServices::s_realmListBNVar || overwrite) {
        ClientServices::s_realmListBNVar = CVar::Register("realmListbn", "Address of Battle.net server", CVAR_FLAGS::CVAR_NONE, "", nullptr, CATEGORY_NET, false, nullptr, false);
        SStrPrintf(path, sizeof(path), "%srealmlistbn.wtf", localeDir);

        if (!CVar::Load(path)) {
            CVar::Load("realmlistbn.wtf");
        }
    }

    if (!ClientServices::s_portalVar || overwrite) {
        ClientServices::s_portalVar = CVar::Register("portal", "Name of Battle.net portal to use", CVAR_FLAGS::CVAR_NONE, "", nullptr, CATEGORY_NET, false, nullptr, false);
    }

    if (!ClientServices::s_ServerAlertVar || overwrite) {
        ClientServices::s_ServerAlertVar = CVar::Register("serverAlert", "Get the glue-string tag for the URL", CVAR_FLAGS::CVAR_NONE, "SERVER_ALERT_URL", nullptr, CATEGORY_NET, false, nullptr, false);
    }

    if (!ClientServices::s_realmListVar || overwrite) {
        ClientServices::s_realmListVar = CVar::Register("realmList", "Address of realm list server", CVAR_FLAGS::CVAR_NONE, "", nullptr, CATEGORY_NET, false, nullptr, false);
        SStrPrintf(path, sizeof(path), "%srealmlist.wtf", localeDir);

        if (!CVar::Load(path)) {
            CVar::Load("realmlist.wtf");
        }
    }
}

int32_t ConsoleCommand_Logout(const char* command, const char* arguments) {
    STORM_ASSERT_FATAL(ClientServices::s_currentConnection);

    if (ClientServices::s_currentConnection->m_inGame) {
        ClientServices::s_currentConnection->CharacterLogout(false, true);
    }

    return 1;
}
