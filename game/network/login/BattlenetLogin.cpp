#include "game/network/login/BattlenetLogin.h"
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "engine/base/CDataStore.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/blizzard-core/mpq/Types.h"
#include "engine/blizzard-core/system/Version.h"
#include "engine/console/IConsole.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/ui/xml/XMLTree.h"
#include "engine/platform/OsFile.h"
#include "engine/platform/OsSecureRandom.h"
#include "engine/platform/OsTcp.h"
#include "engine/platform/TimeManager.h"
#include "engine/storm/storm.h"
#include "game/network/battlenet/tumor/TumorManager.h"
#include "game/app/Client.h"
#include "game/data/dbc/DBClient.h"
#include "game/ui/login/CGlueMgr.h"
#include "game/ui/social/BattlenetUI.h"
#include "game/ui/framework/GameUI.h"
#include "game/network/login/LoginResponse.h"
#include "GameVersion.h"

BattlenetAllocator s_battlenetAllocator;

Battlenet::TumorManager* g_tumorManager;

bool BattlenetLogin::s_monolithicComponent;

char BattlenetLogin::s_monolithicPlatform[5];

// INLINED: asserts the tumor manager exists and sends it a creep event.
static void SendCreepEvent(Battlenet::Event::Creep::Invoke& invoke) {
    STORM_ASSERT_FATAL(g_tumorManager);

    g_tumorManager->SendEvent<Battlenet::Event::Creep::Invoke, Protocol>(Battlenet::Event::CREEP, invoke);
}

void BattlenetAssert(const char* message, const char* file, int32_t line) {
    SErrDisplayErrorFmt(0x85100000, file ? file : "", line, 0, 1, "Internal Battle.net Error: %s", message ? message : "");
    abort();
}

void* BattlenetAllocator::Alloc(uint32_t size) {
    return SMemAlloc(size, __FILE__, __LINE__, 0);
}

void BattlenetAllocator::Free(void* memory) {
    SMemFree(memory, __FILE__, __LINE__, 0);
}

bool BattlenetApplication::Send(uint32_t connection, const void* data, uint32_t size) {
    STORM_ASSERT_FATAL(connection == this->m_connection);

    return this->m_wowConnection->Send(static_cast<uint8_t*>(const_cast<void*>(data)), size, true);
}

uint64_t BattlenetApplication::GetCurrentTick() const {
    return OsGetAsyncTimeMs();
}

BattlenetApplication::~BattlenetApplication() {
    if (this->m_wowConnection) {
        this->m_wowConnection->Disconnect();
        this->m_wowConnection->SetResponse(nullptr, false);
        this->m_wowConnection->Release();
        this->m_wowConnection = nullptr;
    }
}

uint8_t BattlenetLogin::GetCharacterCount(uint32_t region, uint32_t battlegroup, uint32_t id) {
    RealmCharacterCount* counts = this->m_realmCharacterCounts;

    if (!counts) {
        return 0;
    }

    for (uint32_t i = 0; i < this->m_realmCharacterCountCount; i++, counts++) {
        if (counts->m_region == region && counts->m_battlegroup == battlegroup && counts->m_id == id) {
            return static_cast<uint8_t>(counts->m_count);
        }
    }

    return 0;
}

bool BattlenetLogin::Connected(const NETADDR& address) {
    char text[256];
    char addressString[32];

    this->m_loggedOn = true;

    SStrPrintf(text, sizeof(text), "Connected to %s", OsNetAddrToStr(&address, addressString, sizeof(addressString)));
    ConsoleWrite(text, DEFAULT_COLOR);

    STORM_ASSERT_FATAL(g_tumorManager && this->m_application);

    Battlenet::SystemClient& client = g_tumorManager->m_tumor;
    client.Connected(this->m_application->m_connection, this->m_application->m_localAddress);

    return true;
}

bool BattlenetLogin::Disconnected() {
    STORM_ASSERT_FATAL(g_tumorManager && this->m_application);

    Battlenet::SystemClient& client = g_tumorManager->m_tumor;
    client.Disconnected(this->m_application->m_connection);

    return false;
}

void BattlenetLogin::LogonResultBN(int32_t result) {
    this->m_logonResult = result;

    switch (result) {
        case BattlenetLogin::LOGON_RESULT::LOGON_RESULT_SUCCESS:
            this->m_loginResponse->UpdateLoginStatus(LOGIN_STATE_AUTHENTICATED, LOGIN_OK, nullptr, 0);
            break;

        case BattlenetLogin::LOGON_RESULT::LOGON_RESULT_UI_BAD_SERVER_PROOF:
            this->m_loginResponse->UpdateLoginStatus(LOGIN_STATE_FAILED, LOGIN_BAD_SERVER_PROOF, nullptr, 0);
            break;

        case BattlenetLogin::LOGON_RESULT::LOGON_RESULT_UNKNOWN_104:
        case BattlenetLogin::LOGON_RESULT::LOGON_RESULT_UNKNOWN_108:
        case BattlenetLogin::LOGON_RESULT::LOGON_RESULT_UNKNOWN_116:
        case BattlenetLogin::LOGON_RESULT::LOGON_RESULT_UNKNOWN_201:
            this->m_loginResponse->UpdateLoginStatus(LOGIN_STATE_FAILED, LOGIN_UNKNOWN_ACCOUNT, nullptr, 0);
            break;

        case BattlenetLogin::LOGON_RESULT::LOGON_RESULT_UNKNOWN_105:
        case BattlenetLogin::LOGON_RESULT::LOGON_RESULT_UNKNOWN_106:
            this->m_loginResponse->UpdateLoginStatus(LOGIN_STATE_FAILED, LOGIN_DISCONNECTED, nullptr, 0);
            break;

        case BattlenetLogin::LOGON_RESULT::LOGON_RESULT_UI_NO_GAME_ACCOUNT:
            this->m_loginResponse->UpdateLoginStatus(LOGIN_STATE_FAILED, LOGIN_NO_GAME_ACCOUNT, nullptr, 0);
            break;

        case BattlenetLogin::LOGON_RESULT::LOGON_RESULT_UNKNOWN_109:
        case BattlenetLogin::LOGON_RESULT::LOGON_RESULT_UNKNOWN_110:
        case BattlenetLogin::LOGON_RESULT::LOGON_RESULT_UNKNOWN_111:
        case BattlenetLogin::LOGON_RESULT::LOGON_RESULT_UNKNOWN_112:
            this->m_loginResponse->UpdateLoginStatus(LOGIN_STATE_FAILED, LOGIN_BADVERSION, nullptr, 0);
            break;

        case BattlenetLogin::LOGON_RESULT::LOGON_RESULT_UNKNOWN_113:
        case BattlenetLogin::LOGON_RESULT::LOGON_RESULT_UNKNOWN_200:
            this->m_loginResponse->UpdateLoginStatus(LOGIN_STATE_FAILED, LOGIN_AUTH_OUTAGE, nullptr, 0);
            break;

        case BattlenetLogin::LOGON_RESULT::LOGON_RESULT_UNKNOWN_115:
        case BattlenetLogin::LOGON_RESULT::LOGON_RESULT_UNKNOWN_205:
            this->m_loginResponse->UpdateLoginStatus(LOGIN_STATE_FAILED, LOGIN_ALREADYONLINE, nullptr, 0);
            break;

        case BattlenetLogin::LOGON_RESULT::LOGON_RESULT_UI_TOO_FAST:
            this->m_loginResponse->UpdateLoginStatus(LOGIN_STATE_FAILED, LOGIN_TOO_FAST, nullptr, 0);
            break;

        case BattlenetLogin::LOGON_RESULT::LOGON_RESULT_UI_USE_GRUNT:
            this->m_loginResponse->UpdateLoginStatus(LOGIN_STATE_FAILED, LOGIN_USE_GRUNT, nullptr, 0);
            break;

        case BattlenetLogin::LOGON_RESULT::LOGON_RESULT_UI_NO_GAME_ACCOUNTS_IN_REGION:
            this->m_loginResponse->UpdateLoginStatus(LOGIN_STATE_FAILED, LOGIN_NO_GAME_ACCOUNTS_IN_REGION, nullptr, 0);
            break;

        case BattlenetLogin::LOGON_RESULT::LOGON_RESULT_UI_ACCOUNT_LOCKED:
            this->m_loginResponse->UpdateLoginStatus(LOGIN_STATE_FAILED, LOGIN_ACCOUNT_LOCKED, nullptr, 0);
            break;

        case BattlenetLogin::LOGON_RESULT::LOGON_RESULT_UI_BANNED:
            this->m_loginResponse->UpdateLoginStatus(LOGIN_STATE_FAILED, LOGIN_BANNED, nullptr, 0);
            break;

        case BattlenetLogin::LOGON_RESULT::LOGON_RESULT_UI_SUSPENDED:
            this->m_loginResponse->UpdateLoginStatus(LOGIN_STATE_FAILED, LOGIN_SUSPENDED, nullptr, 0);
            break;

        case BattlenetLogin::LOGON_RESULT::LOGON_RESULT_UNKNOWN_204:
        case BattlenetLogin::LOGON_RESULT::LOGON_RESULT_UNKNOWN_212:
            this->m_loginResponse->UpdateLoginStatus(LOGIN_STATE_FAILED, LOGIN_GAME_ACCOUNT_LOCKED, nullptr, 0);
            break;

        case BattlenetLogin::LOGON_RESULT::LOGON_RESULT_UI_NO_TIME:
            this->m_loginResponse->UpdateLoginStatus(LOGIN_STATE_FAILED, LOGIN_NOTIME, nullptr, 0);
            break;

        case BattlenetLogin::LOGON_RESULT::LOGON_RESULT_UNKNOWN_207:
        case BattlenetLogin::LOGON_RESULT::LOGON_RESULT_UNKNOWN_208:
            this->m_loginResponse->UpdateLoginStatus(LOGIN_STATE_FAILED, LOGIN_EXPIRED, nullptr, 0);
            break;

        case BattlenetLogin::LOGON_RESULT::LOGON_RESULT_UI_PARENTAL_CONTROL:
            this->m_loginResponse->UpdateLoginStatus(LOGIN_STATE_FAILED, LOGIN_PARENTALCONTROL, nullptr, 0);
            break;

        case BattlenetLogin::LOGON_RESULT::LOGON_RESULT_UI_TRIAL_EXPIRED:
            this->m_loginResponse->UpdateLoginStatus(LOGIN_STATE_FAILED, LOGIN_TRIAL_EXPIRED, nullptr, 0);
            break;

        case BattlenetLogin::LOGON_RESULT::LOGON_RESULT_UI_ANTI_INDULGENCE:
            this->m_loginResponse->UpdateLoginStatus(LOGIN_STATE_FAILED, LOGIN_ANTI_INDULGENCE, nullptr, 0);
            break;

        default:
            this->m_loginResponse->UpdateLoginStatus(LOGIN_STATE_FAILED, LOGIN_FAILED, nullptr, 0);
            break;
    }

    this->m_surveyPending = false;
}

static void GetComponentVersion(const char* name, uint32_t& version, const char* data, uint32_t size) {
    XMLTree* tree = XMLTree_Load(data, size);

    for (XMLNode* node = XMLTree_GetRoot(tree)->m_child; node; node = node->m_next) {
        if (!SStrCmpI(node->m_name.m_str, "component", STORM_MAX_STR)) {
            const char* componentName = node->GetAttributeByName("name");
            const char* componentVersion = node->GetAttributeByName("version");

            if (componentName && componentVersion && !SStrCmpI(componentName, name, STORM_MAX_STR)) {
                version = SStrToInt(componentVersion);
            }
        }
    }

    XMLTree_Free(tree);
}

static uint32_t GetWowDataVersion() {
    uint32_t version = GAME_BUILD;
    void* data;
    uint32_t size;

    if (!SFileLoadFileEx(nullptr, "component.wow-data.txt", &data, &size, 0, 0, nullptr) || !data) {
        return GAME_BUILD;
    }

    GetComponentVersion("wow-data", version, static_cast<const char*>(data), size);
    SMemFree(data, __FILE__, __LINE__, 0);

    return version;
}

static uint32_t GetWowLangVersion(const char* locale) {
    char path[256];
    char fileName[32];
    char componentName[32];
    uint32_t version = GAME_BUILD;
    SArchive* archive = nullptr;

    if (SStrCmp(locale, s_localeCode, STORM_MAX_STR)) {
        sprintf(path, "Data/%s/patch-%s-2.MPQ", locale, locale);

        if (!OsFileExists(path)) {
            sprintf(path, "Data/%s/patch-%s.MPQ", locale, locale);

            if (!OsFileExists(path)) {
                sprintf(path, "Data/%s/locale-%s.MPQ", locale, locale);
            }
        }

        if (!SFile::OpenArchive(path, 0, System_SFile::ARCHIVE_FLAG_INITIALIZE_TABLES_ON_OPEN, &archive)) {
            return GAME_BUILD;
        }
    }

    sprintf(fileName, "component.wow-%s.txt", locale);

    void* data;
    uint32_t size;

    if (!SFile::ReadFile(archive, fileName, &data, &size, 0, 0, nullptr) || !data) {
        if (archive) {
            SFile::CloseArchive(archive);
        }

        return GAME_BUILD;
    }

    sprintf(componentName, "wow-%s", locale);
    GetComponentVersion(componentName, version, static_cast<const char*>(data), size);
    SMemFree(data, __FILE__, __LINE__, 0);

    if (archive) {
        SFile::CloseArchive(archive);
    }

    return version;
}

void BattlenetLogin::SetAuthModuleMatrixInfo(const char* info, const char* challenges) {
    this->m_matrixWidth = SStrToUnsigned(info);

    const char* cursor = SStrChr(info, ',');

    if (!cursor) {
        SErrDisplayAppFatalMessage("", "", 0);
    }

    cursor++;
    this->m_matrixHeight = SStrToUnsigned(cursor);

    cursor = SStrChr(cursor, ',');

    if (!cursor) {
        SErrDisplayAppFatalMessage("", "", 0);
    }

    cursor++;
    this->m_matrixMinDigitCount = SStrToUnsigned(cursor);

    cursor = SStrChr(cursor, ',');

    if (!cursor) {
        SErrDisplayAppFatalMessage("", "", 0);
    }

    cursor++;
    this->m_matrixMaxDigitCount = SStrToUnsigned(cursor);

    cursor = SStrChr(cursor, ',');

    if (!cursor) {
        SErrDisplayAppFatalMessage("", "", 0);
    }

    cursor++;
    this->m_matrixFlipCoords = SStrToUnsigned(cursor) != 0;

    cursor = SStrChr(cursor, ',');

    if (!cursor) {
        SErrDisplayAppFatalMessage("", "", 0);
    }

    cursor++;
    this->m_matrixChallengeCount = SStrToUnsigned(cursor);

    if (SStrChr(cursor, ',')) {
        SErrDisplayAppFatalMessage("", "", 0);
    }

    if (!this->m_matrixWidth || !this->m_matrixHeight || !this->m_matrixMinDigitCount || !this->m_matrixMaxDigitCount || !this->m_matrixChallengeCount) {
        SErrDisplayAppFatalMessage("", "", 0);
    }

    if (this->m_matrixData) {
        delete[] this->m_matrixData;
    }

    this->m_matrixData = new (__FILE__, __LINE__) uint32_t[this->m_matrixChallengeCount];

    for (uint32_t i = 0; i < this->m_matrixChallengeCount; i++) {
        if (!challenges) {
            SErrDisplayAppFatalMessage("", "", 0);
        }

        if (i) {
            challenges++;
        }

        this->m_matrixData[i] = SStrToUnsigned(challenges);
        challenges = SStrChr(challenges, ',');
    }

    if (challenges) {
        SErrDisplayAppFatalMessage("", "", 0);
    }

    this->m_matrixEnabled = true;
    this->m_loginResponse->UpdateLoginStatus(LOGIN_STATE_MATRIX, LOGIN_OK, nullptr, 0);
}

void BattlenetLogin::SetAuthModulePinInfo(const char* keyMap) {
    if (!keyMap || SStrLen(keyMap) != 10) {
        SErrDisplayAppFatalMessage("", "", 0);
    }

    for (uint32_t i = 0; i < 10; i++) {
        STORM_ASSERT_FATAL(isdigit(static_cast<uint8_t>(keyMap[i])));

        this->m_pinKeyMap[1 + i] = keyMap[i] - '0';
    }

    this->m_pinKeyMap[0] = 1;
    this->m_loginResponse->UpdateLoginStatus(LOGIN_STATE_PIN, LOGIN_OK, nullptr, 0);
}

void BattlenetLogin::SetTokenInfo(bool enabled, uint8_t required) {
    if (enabled) {
        this->m_tokenRequired = true;
        this->unused_10D5 = required;
        this->m_loginResponse->UpdateLoginStatus(LOGIN_STATE_TOKEN, LOGIN_OK, nullptr, 0);
    }
}

static bool IsInOrEnteringWorld() {
    return CGGameUI::s_inWorld || CGlueMgr::m_idleState == IDLE_ENTER_WORLD;
}

void BattlenetLogin::LogConnectionStatus(const char* format, ...) {
    char buffer[2048];

    if (format && *format) {
        va_list args;
        va_start(args, format);
        SStrVPrintf(buffer, sizeof(buffer), format, args);
        CGlueMgr::LogConnectionStatus(buffer);
    }
}

void BattlenetApplication::Disconnect(uint32_t connection) {
    STORM_ASSERT_FATAL(connection == this->m_connection);

    if (this->m_wowConnection) {
        this->m_wowConnection->Disconnect();
        BattlenetLogin::LogConnectionStatus("Disconnected from %x", this->m_wowConnection->GetConnectAddress());
    }
}

BattlenetApplication::BattlenetApplication() {
    this->m_eventId = Battlenet::Event::APP;
    this->m_login = nullptr;
    this->m_wowConnection = nullptr;
    this->m_connection = 0;
}

bool BattlenetLogin::CantConnect() {
    ConsoleWrite("BattlenetLogin was unable to connect to Sunken", DEFAULT_COLOR);
    this->m_loginResponse->UpdateLoginStatus(LOGIN_STATE_FAILED, LOGIN_SERVER_DOWN, nullptr, 0);
    this->m_logonStatus = LOGON_STATUS_FAILED;
    this->LogonResultBN(BattlenetLogin::LOGON_RESULT::LOGON_RESULT_LOCAL_CONNECTION_FAILURE);
    this->m_loggedOn = false;
    this->m_online = false;

    return false;
}

const char* BattlenetLogin::GetPatchInstruction(uint32_t index) {
    if (index < this->m_patchInstructions.m_count) {
        return this->m_patchInstructions.m_data[index].m_patch;
    }

    return nullptr;
}

uint32_t BattlenetApplication::Connect(const Battlenet::IP4::AddressPort& address, const uint32_t& tendrilId) {
    char buffer[64];

    this->m_connection = OsGetAsyncTimeMs();
    this->m_remoteAddress = address;

    if (!this->m_wowConnection) {
        this->m_wowConnection = new (__FILE__, __LINE__) WowConnection(this, nullptr);
        this->m_wowConnection->SetType(WOWC_TYPE_STREAM);
    }

    sprintf(buffer, "%d.%d.%d.%d:%d", address.m_address[0], address.m_address[1], address.m_address[2], address.m_address[3], address.m_port[1] + (address.m_port[0] << 8));
    BattlenetLogin::LogConnectionStatus("Connecting to %s", buffer);
    this->m_wowConnection->Connect(buffer, 5000);

    return this->m_connection;
}

uint32_t BattlenetApplication::OpenDatagram(int32_t port, const uint32_t& tendrilId) {
    SErrDisplayAppFatalMessage("", "", 0);
}

void BattlenetApplication::CloseDatagram(uint32_t connection) {
    SErrDisplayAppFatalMessage("", "", 0);
}

bool BattlenetApplication::SendDatagram(uint32_t connection, const void* data, uint32_t size, const Battlenet::IP4::AddressPort& address) {
    SErrDisplayAppFatalMessage("", "", 0);
}

uint64_t BattlenetApplication::GetCurrentTime() const {
    SErrDisplayAppFatalMessage("", "", 0);
}

void BattlenetApplication::LogLevel(const char* message, int32_t level) {
}

Battlenet::ApplicationFile* BattlenetApplication::OpenApplicationFile(const char* name) {
    return nullptr;
}

void BattlenetApplication::CloseApplicationFile(Battlenet::ApplicationFile* file) {
}

void BattlenetApplication::WCMessageReady(WowConnection* connection, uint32_t timeStamp, CDataStore* msg) {
}

void BattlenetLogin::HandleUpdateInvoke(const Battlenet::Event::Update::Invoke* invoke) {
    char program[5];
    char component[5];

    this->m_patchInstructionLock.Enter();

    PatchInstruction* instruction = this->m_patchInstructions.New();
    SStrCopy(instruction->m_patch, invoke->m_patch.m_data, sizeof(instruction->m_patch));

    invoke->m_program.ToString(program, sizeof(program));
    invoke->m_component.ToString(component, sizeof(component));
    BattlenetLogin::LogConnectionStatus("program=%s component=%s patch=%s", program, component, instruction->m_patch);

    this->m_patchInstructionLock.Leave();

    if (!invoke->unk_010C) {
        SStrCopy(this->m_fileName, "Patch", sizeof(this->m_fileName));
        this->m_fileSize = 0;
        this->m_loginResponse->UpdateLoginStatus(LOGIN_STATE_DOWNLOADFILE, LOGIN_OK, nullptr, 0);
    }
}

void BattlenetLogin::BuildRealmListResult() {
    CDataStore* msg = new (__FILE__, __LINE__) CDataStore();
    uint16_t count = 0;

    msg->Put(count);

    this->m_realmLock.Enter();

    for (BN_REALM* realm = this->m_realms.Head(); realm; realm = this->m_realms.Next(realm)) {
        REALM_INFO& info = realm->m_info;

        msg->Put(info.type);
        msg->Put(info.otherFlags);
        msg->Put(info.flags);
        msg->PutString(info.realmName);
        msg->PutString(info.realmAddress);
        msg->Put(info.population);
        msg->Put(info.numCharacters);
        msg->Put(info.category);
        msg->Put(info.regionId);
        msg->Put(info.battlegroupId);
        msg->Put(info.realmId);
        msg->Put(info.build);

        if (info.flags & REALM_FLAG_SPECIFY_BUILD) {
            msg->Put(info.versionMajor);
            msg->Put(info.versionMinor);
            msg->Put(info.versionRevision);
            msg->Put(info.versionBuild);
        }

        count++;
    }

    this->m_realmLock.Leave();

    msg->Put(static_cast<uint16_t>(0));
    msg->Set(0, count);
    msg->Finalize();

    this->RealmListResult(msg);

    delete msg;
}

void BattlenetLogin::JoinRealm(uint32_t region, uint32_t battlegroup, uint32_t id) {
    this->m_joinRealmId = id;

    Battlenet::Event::Creep::Invoke invoke;
    Battlenet::Realm::Request* request = invoke.Set<6, Battlenet::Realm::Request>();
    BSN::Optional<Battlenet::Realm::Address>* join = request->Set<1, BSN::Optional<Battlenet::Realm::Address>>();

    if (region || battlegroup || id) {
        join->exists = true;
        join->m_value.m_region = region;
        join->m_value.m_battlegroup = battlegroup;
        join->m_value.m_id = id;
    } else {
        join->exists = false;
    }

    SendCreepEvent(invoke);
}

void BattlenetLogin::GetLogonMethod() {
    if (!this->m_password) {
        return;
    }

    Battlenet::Event::Creep::Invoke invoke;
    Battlenet::Authentication::Request* authentication = invoke.Set<0, Battlenet::Authentication::Request>();
    Battlenet::Authentication::ModuleMessage* message = authentication->Set<2, Battlenet::Authentication::ModuleMessage>();
    message->m_moduleId = this->m_moduleId;
    message->m_name = Battlenet::Event::AuthModule::RequestPassword;

    Battlenet::Authentication::ModuleParam* param = message->m_params.New();
    *param->Set<0, BSN::String<256>>() = this->m_password;

    memset(this->m_password, 0, SStrLen(this->m_password));
    SMemFree(this->m_password, __FILE__, __LINE__, 0);
    this->m_password = nullptr;

    SendCreepEvent(invoke);
}

void BattlenetLogin::Logoff() {
    Battlenet::Event::Creep::Invoke invoke;
    invoke.Set<9, Battlenet::Event::Creep::Logoff>();

    if (g_tumorManager) {
        g_tumorManager->SendEvent<Battlenet::Event::Creep::Invoke, Protocol>(Battlenet::Event::CREEP, invoke);
    }
}

Battlenet::TumorManager* BattlenetLogin::CreateTumorManager() {
    if (g_tumorManager) {
        BattlenetUI::Uninit();
    }

    const char* program = "WoW";

    if (SFile::IsTrial()) {
        program = "WoWS";
    }

    Battlenet::Authentication::Settings settings;

    if (settings.m_seedLength < 32) {
        memset(&settings.m_seed[settings.m_seedLength], 0, 32 - settings.m_seedLength);
    }

    settings.m_seedLength = 32;
    OsSecureRandom(settings.m_seed, 32);

    settings.m_program = BSN::FourCC("WoW");
    settings.m_platform = BSN::FourCC("Win");
    settings.m_locale.m_value = SFile::s_locale;
    settings.m_systemLocale.m_value = SFile::s_locale;

    BattlenetLogin::LogConnectionStatus("Login program=%s platform=%s locale=%s", "WoW", "Win", s_localeCode);

    if (BattlenetLogin::s_monolithicComponent) {
        BattlenetLogin::s_monolithicComponent = false;
        SStrCopy(BattlenetLogin::s_monolithicPlatform, "Win", sizeof(BattlenetLogin::s_monolithicPlatform));
        SStrCopy(&BattlenetLogin::s_monolithicPlatform[1], &s_localeCode[1], 4);

        Battlenet::Authentication::Component* component = settings.m_components.New();
        component->m_program = BSN::FourCC(program);
        component->m_platform = BSN::FourCC(BattlenetLogin::s_monolithicPlatform);
        component->m_version = GAME_BUILD;
    } else {
        Battlenet::Authentication::Component* component = settings.m_components.New();
        component->m_program = BSN::FourCC(program);
        component->m_platform = BSN::FourCC("Win");
        component->m_version = GAME_BUILD;

        component = settings.m_components.New();
        component->m_program = BSN::FourCC("WoW");
        component->m_platform = BSN::FourCC("base");
        component->m_version = GetWowDataVersion();

        uint32_t localeCount = 0;

        for (int32_t i = 0; i < NUM_DB_LOCALES; i++) {
            if (g_hasIsoLocale[i]) {
                component = settings.m_components.New();
                component->m_program = BSN::FourCC("WoW");

                const char* locale = g_localeNames[i];
                component->m_platform = BSN::FourCC(locale);
                localeCount++;
                component->m_version = GetWowLangVersion(locale);
            }
        }

        if (!localeCount) {
            component = settings.m_components.New();
            component->m_program = BSN::FourCC("WoW");

            const char* locale = s_iniLocaleNames[s_locale];
            component->m_platform = BSN::FourCC(locale);
            component->m_version = GetWowLangVersion(locale);
        }

        component = settings.m_components.New();
        component->m_program = BSN::FourCC("Tool");
        component->m_platform = BSN::FourCC("Win");

        uint32_t launcherVersion = 0;
        Blizzard::Version::FileVersion version;

        if (Blizzard::Version::GetFileVersion("Launcher.exe", version)) {
            launcherVersion = version.m_revision;
        }

        component->m_version = launcherVersion;
    }

    this->m_patchInstructionLock.Enter();
    this->m_patchInstructions.Clear();
    this->m_patchInstructionLock.Leave();

    for (uint32_t i = 0; i < settings.m_components.m_count; i++) {
        char componentProgram[5];
        char componentPlatform[5];

        Battlenet::Authentication::Component& component = settings.m_components[i];
        component.m_program.ToString(componentProgram, sizeof(componentProgram));
        component.m_platform.ToString(componentPlatform, sizeof(componentPlatform));
        BattlenetLogin::LogConnectionStatus("Component %s.%s.%d", componentProgram, componentPlatform, component.m_version);
    }

    return Battlenet::TumorManager::Create(*this->m_application, settings);
}

void BattlenetLogin::EnterPIN(int32_t count, uint8_t* digits) {
    if (!this->m_pinKeyMap[0]) {
        return;
    }

    this->m_pinKeyMap[0] = 0;

    STORM_ASSERT_FATAL(static_cast<uint32_t>(count) <= 10);

    char pin[12];

    for (int32_t i = 0; i < count; i++) {
        pin[i] = digits[i] + '0';
    }

    pin[count] = '\0';

    Battlenet::Event::Creep::Invoke invoke;
    Battlenet::Authentication::Request* authentication = invoke.Set<0, Battlenet::Authentication::Request>();
    Battlenet::Authentication::ModuleMessage* message = authentication->Set<2, Battlenet::Authentication::ModuleMessage>();
    message->m_moduleId = this->m_moduleId;
    message->m_name = Battlenet::Event::AuthModule::RequestVirtualKeypadPIN;

    Battlenet::Authentication::ModuleParam* param = message->m_params.New();
    *param->Set<0, BSN::String<256>>() = pin;

    SendCreepEvent(invoke);
}

void BattlenetLogin::EnterMatrix(uint8_t value) {
    STORM_ASSERT_FATAL(this->m_matrixEnabled);

    Battlenet::Event::Creep::Invoke invoke;
    Battlenet::Authentication::Request* authentication = invoke.Set<0, Battlenet::Authentication::Request>();
    Battlenet::Authentication::ModuleMessage* message = authentication->Set<2, Battlenet::Authentication::ModuleMessage>();
    message->m_moduleId = this->m_moduleId;
    message->m_name = Battlenet::Event::AuthModule::EnterMatrixCard;

    Battlenet::Authentication::ModuleParam* param = message->m_params.New();
    *param->Set<1, uint32_t>() = value;

    SendCreepEvent(invoke);
}

void BattlenetLogin::RevertMatrix() {
    STORM_ASSERT_FATAL(this->m_matrixEnabled);

    Battlenet::Event::Creep::Invoke invoke;
    Battlenet::Authentication::Request* authentication = invoke.Set<0, Battlenet::Authentication::Request>();
    Battlenet::Authentication::ModuleMessage* message = authentication->Set<2, Battlenet::Authentication::ModuleMessage>();
    message->m_moduleId = this->m_moduleId;
    message->m_name = Battlenet::Event::AuthModule::RevertMatrixCard;

    SendCreepEvent(invoke);
}

void BattlenetLogin::CommitMatrix() {
    STORM_ASSERT_FATAL(this->m_matrixEnabled);

    Battlenet::Event::Creep::Invoke invoke;
    Battlenet::Authentication::Request* authentication = invoke.Set<0, Battlenet::Authentication::Request>();
    Battlenet::Authentication::ModuleMessage* message = authentication->Set<2, Battlenet::Authentication::ModuleMessage>();
    message->m_moduleId = this->m_moduleId;
    message->m_name = Battlenet::Event::AuthModule::CommitMatrixCard;

    SendCreepEvent(invoke);
}

void BattlenetLogin::FinalizeMatrix() {
    STORM_ASSERT_FATAL(this->m_matrixEnabled);

    this->m_matrixEnabled = false;

    Battlenet::Event::Creep::Invoke invoke;
    Battlenet::Authentication::Request* authentication = invoke.Set<0, Battlenet::Authentication::Request>();
    Battlenet::Authentication::ModuleMessage* message = authentication->Set<2, Battlenet::Authentication::ModuleMessage>();
    message->m_moduleId = this->m_moduleId;
    message->m_name = Battlenet::Event::AuthModule::FinalizeMatrixCard;

    SendCreepEvent(invoke);
}

void BattlenetLogin::EnterToken(const char* token) {
    STORM_ASSERT_FATAL(this->m_tokenRequired);

    this->m_tokenRequired = false;

    Battlenet::Event::Creep::Invoke invoke;
    Battlenet::Authentication::Request* authentication = invoke.Set<0, Battlenet::Authentication::Request>();
    Battlenet::Authentication::ModuleMessage* message = authentication->Set<2, Battlenet::Authentication::ModuleMessage>();
    message->m_moduleId = this->m_moduleId;
    message->m_name = Battlenet::Event::AuthModule::RequestToken;

    Battlenet::Authentication::ModuleParam* param = message->m_params.New();
    *param->Set<0, BSN::String<256>>() = token;

    SendCreepEvent(invoke);
}

void BattlenetLogin::SendSurveyInfoToModule() {
    Battlenet::Event::Creep::Invoke invoke;
    Battlenet::Authentication::Request* authentication = invoke.Set<0, Battlenet::Authentication::Request>();
    Battlenet::Authentication::ModuleMessage* message = authentication->Set<2, Battlenet::Authentication::ModuleMessage>();
    message->m_moduleId = this->m_moduleId;

    SErrDisplayAppFatalMessage("", "", 0);
}

bool BattlenetLogin::SetGameAccount(uint32_t index) {
    if (index >= this->m_gameAccounts.m_count || this->m_gameAccountSelected) {
        return false;
    }

    Battlenet::Event::Creep::Invoke invoke;
    Battlenet::Authentication::Request* authentication = invoke.Set<0, Battlenet::Authentication::Request>();
    Battlenet::Authentication::ModuleMessage* message = authentication->Set<2, Battlenet::Authentication::ModuleMessage>();
    message->m_moduleId = this->m_moduleId;
    message->m_name = Battlenet::Event::AuthModule::RequestGameAccount;

    GameAccount& account = this->m_gameAccounts.m_data[index];

    Battlenet::Authentication::ModuleParam* param = message->m_params.New();
    *param->Set<1, uint32_t>() = account.m_region;

    param = message->m_params.New();
    *param->Set<0, BSN::String<256>>() = account.m_name;

    SendCreepEvent(invoke);
    this->m_gameAccountSelected = 1;

    return true;
}

void BattlenetLogin::Logon(const char* loginServer, const char* portal) {
    if (this->m_loggedOn) {
        return;
    }

    if (!g_tumorManager) {
        g_tumorManager = this->CreateTumorManager();

        if (!g_tumorManager) {
            this->m_loginResponse->UpdateLoginStatus(LOGIN_STATE_FAILED, LOGIN_NO_BATTLENET_MANAGER, nullptr, 0);
            return;
        }

        BattlenetUI::Init();
    }

    if (!SStrChr(this->m_username, '@') || static_cast<uint32_t>(SStrLen(this->m_username) - 3) > 317) {
        FrameScript_SignalEvent(GLUE_EVENT_OPEN_STATUS_DIALOG, "%s%s", "OKAY_HTML", FrameScript_GetText("LOGIN_UNKNOWN_ACCOUNT", -1, GENDER_NOT_APPLICABLE));
        return;
    }

    this->m_reconnect = false;
    this->m_serviceState = SERVICE_STATE::SERVICE_STATE_DISCONNECTED;
    this->m_logonStatus = LOGON_STATUS_PENDING;
    this->m_logonResult = BattlenetLogin::LOGON_RESULT::LOGON_RESULT_SUCCESS;
    this->m_loginResponse->UpdateLoginStatus(LOGIN_STATE_CONNECTING, LOGIN_OK, nullptr, 0);

    if (portal && *portal) {
        Battlenet::Event::Creep::Invoke invoke;
        Battlenet::Event::Creep::Portal* request = invoke.Set<12, Battlenet::Event::Creep::Portal>();
        *request->Set<0, BSN::AsciiString<31>>() = portal;
        g_tumorManager->SendEvent<Battlenet::Event::Creep::Invoke, Protocol>(Battlenet::Event::CREEP, invoke);
    }

    this->m_gameAccountSelected = 0;

    Battlenet::Event::Creep::Invoke invoke;
    Battlenet::Authentication::Request* authentication = invoke.Set<0, Battlenet::Authentication::Request>();
    BSN::AsciiString<320>* accountName = authentication->Set<1, BSN::AsciiString<320>>();
    SStrLower(this->m_username);
    *accountName = this->m_username;
    g_tumorManager->SendEvent<Battlenet::Event::Creep::Invoke, Protocol>(Battlenet::Event::CREEP, invoke);
}

void BattlenetLogin::QueueEvent(BN_EVENT_ID id, void* data, int32_t size) {
    this->m_eventLock.Enter();

    BN_EVENT* event = this->m_events[this->m_eventIndex].NewNode(TSLIST_LINK_BEFORE, 0, 0);
    event->m_data = data;
    event->m_id = id;
    event->m_size = size;

    this->m_eventLock.Leave();
}

void BattlenetApplication::WCConnected(WowConnection* connection, WowConnection* inbound, uint32_t timeStamp, const NETCONNADDR* addr) {
    this->m_localAddress.m_address[0] = addr->selfAddr.data[4];
    this->m_localAddress.m_address[1] = addr->selfAddr.data[5];
    this->m_localAddress.m_address[2] = addr->selfAddr.data[6];
    this->m_localAddress.m_address[3] = addr->selfAddr.data[7];
    this->m_localAddress.m_port[0] = addr->selfAddr.data[2];
    this->m_localAddress.m_port[1] = addr->selfAddr.data[3];

    STORM_ASSERT_FATAL(this->m_login);

    NETADDR* peer = static_cast<NETADDR*>(malloc(sizeof(NETADDR)));
    *peer = addr->peerAddr;
    this->m_login->QueueEvent(BN_EVENT_CONNECTED, peer, sizeof(NETADDR));
}

void BattlenetApplication::WCDataReady(WowConnection* connection, uint32_t timeStamp, uint8_t* data, int32_t length) {
    STORM_ASSERT_FATAL(this->m_login);

    void* copy = malloc(length);
    memcpy(copy, data, length);
    this->m_login->QueueEvent(BN_EVENT_DATA, copy, length);
}

void BattlenetApplication::WCCantConnect(WowConnection* connection, uint32_t timeStamp, const NETCONNADDR* addr) {
    this->m_login->QueueEvent(BN_EVENT_CANT_CONNECT, nullptr, 0);
}

void BattlenetApplication::WCDisconnected(WowConnection* connection, uint32_t timeStamp, const NETCONNADDR* addr) {
    this->m_login->QueueEvent(BN_EVENT_DISCONNECTED, nullptr, 0);
}

void BattlenetLogin::UpdateRealmListData(uint32_t region, uint32_t battlegroup, uint32_t id, const Battlenet::Realm::Info* info, uint8_t flags, bool remove) {
    this->m_realmLock.Enter();

    REALM_INFO* realm = nullptr;

    for (BN_REALM* node = this->m_realms.Head(); node; node = this->m_realms.Next(node)) {
        if (node->m_info.regionId == region && node->m_info.battlegroupId == battlegroup && node->m_info.realmId == id) {
            realm = &node->m_info;

            if (remove) {
                this->m_realms.DeleteNode(node);
                this->m_realmLock.Leave();
                return;
            }

            break;
        }
    }

    if (!info) {
        this->m_realmLock.Leave();
        return;
    }

    if (!realm) {
        BN_REALM* node = this->m_realms.NewNode(TSLIST_LINK_BEFORE, 0, 0);

        if (!node) {
            this->m_realmLock.Leave();
            return;
        }

        realm = &node->m_info;
    }

    realm->type = info->m_type;
    realm->otherFlags = info->m_otherFlags;
    realm->flags = flags;
    SStrCopy(realm->realmName, info->m_name.m_data, sizeof(realm->realmName));
    SStrCopy(realm->realmAddress, "0.0.0.0", sizeof(realm->realmAddress));
    realm->population = info->m_population;
    realm->numCharacters = this->GetCharacterCount(region, battlegroup, id);
    realm->category = info->m_category;
    realm->regionId = region;
    realm->battlegroupId = battlegroup;
    realm->realmId = id;

    if (!info->m_build.exists) {
        realm->build = 0;
        realm->versionMajor = 0;
        realm->versionMinor = 0;
        realm->versionRevision = 0;
        realm->versionBuild = 0;
        this->m_realmLock.Leave();
        return;
    }

    realm->build = info->m_build.Get().m_build;
    realm->versionMajor = SStrToInt(info->m_build.Get().m_version.m_data);

    const char* cursor = SStrChr(info->m_build.Get().m_version.m_data, '.');

    if (cursor) {
        cursor++;
        realm->versionMinor = SStrToInt(cursor);
        cursor = SStrChr(cursor, '.');

        if (cursor) {
            cursor++;
            realm->versionRevision = SStrToInt(cursor);
            cursor = SStrChr(cursor, '.');

            if (cursor) {
                realm->versionBuild = SStrToInt(cursor + 1);
                realm->flags |= REALM_FLAG_SPECIFY_BUILD;
            }
        }
    }

    const Battlenet::IP4::AddressPort& address = info->m_build.Get().m_address;
    SStrPrintf(realm->realmAddress, sizeof(realm->realmAddress), "%u.%u.%u.%u:%u", address.m_address[0], address.m_address[1], address.m_address[2], address.m_address[3], address.m_port[1] + (address.m_port[0] << 8));

    this->m_realmLock.Leave();
}

void BattlenetLogin::GetRealmList() {
    if (this->m_realmListRequested) {
        this->QueueEvent(BN_EVENT_REALM_LIST, nullptr, 0);
    } else if (g_tumorManager && this->IsLoggedOn()) {
        this->m_realmListRequested = true;

        Battlenet::Event::Creep::Invoke invoke;
        Battlenet::Realm::Request* request = invoke.Set<6, Battlenet::Realm::Request>();
        Battlenet::Realm::ListRequest* list = request->Set<0, Battlenet::Realm::ListRequest>();
        list->m_subscribe = true;
        list->unk_0004 = 0;
        list->unk_0008 = 0;

        g_tumorManager->SendEvent<Battlenet::Event::Creep::Invoke, Protocol>(Battlenet::Event::CREEP, invoke);
    }
}

BattlenetLogin::BattlenetLogin() {
    this->m_application = nullptr;
    g_tumorManager = nullptr;
    this->m_moduleId = 0;
    this->m_logonResult = BattlenetLogin::LOGON_RESULT::LOGON_RESULT_SUCCESS;
    this->m_serviceState = SERVICE_STATE::SERVICE_STATE_DISCONNECTED;

    this->m_realmLock.Enter();
    this->m_realms.Clear();
    this->m_realmLock.Leave();

    this->m_realmListRequested = false;
    this->m_joinRealmId = 0;

    this->m_eventLock.Enter();
    this->m_events[0].Clear();
    this->m_events[1].Clear();
    this->m_eventLock.Leave();

    this->m_eventIndex = 0;

    this->m_gameAccountLock.Enter();
    this->m_gameAccounts.Clear();
    this->m_gameAccountLock.Leave();

    this->m_gameAccountSelected = 0;

    this->m_patchInstructionLock.Enter();
    this->m_patchInstructions.Clear();
    this->m_patchInstructionLock.Leave();

    this->m_accountFlags = 0;
    this->m_accountFlags2 = 0;
    this->m_surveyPending = false;
    this->m_surveyTime = 0;
}

void BattlenetLogin::DestroyTumorManager() {
    s_battlenetAllocator.Delete(g_tumorManager);

    this->m_eventLock.Enter();
    this->m_events[0].Clear();
    this->m_events[1].Clear();
    this->m_eventLock.Leave();

    this->m_realmLock.Enter();
    this->m_realms.Clear();
    this->m_realmLock.Leave();

    this->m_realmListRequested = false;

    this->m_gameAccountLock.Enter();
    this->m_gameAccounts.Clear();
    this->m_gameAccountLock.Leave();

    this->m_gameAccountSelected = 0;

    this->m_patchInstructionLock.Enter();
    this->m_patchInstructions.Clear();
    this->m_patchInstructionLock.Leave();
}

void BattlenetLogin::Init(LoginResponse* loginResponse) {
    STORM_ASSERT_FATAL(loginResponse);

    this->m_loginResponse = loginResponse;
    this->m_logonResult = BattlenetLogin::LOGON_RESULT::LOGON_RESULT_SUCCESS;
    this->m_serviceState = SERVICE_STATE::SERVICE_STATE_DISCONNECTED;

    this->m_realmLock.Enter();
    this->m_realms.Clear();
    this->m_realmLock.Leave();

    this->m_eventLock.Enter();
    this->m_events[0].Clear();
    this->m_events[1].Clear();
    this->m_eventLock.Leave();

    this->m_gameAccountLock.Enter();
    this->m_gameAccounts.Clear();
    this->m_gameAccountLock.Leave();

    this->m_gameAccountSelected = 0;
    this->m_realmCharacterCounts = static_cast<RealmCharacterCount*>(SMemAlloc(64 * sizeof(RealmCharacterCount), __FILE__, __LINE__, 0));
    this->m_realmCharacterCountCount = 0;
    this->m_surveyPending = false;
    this->m_surveyTime = 0;

    Battlenet::Initialize(s_battlenetAllocator);

    delete this->m_application;

    this->m_application = new (__FILE__, __LINE__) BattlenetApplication();

    if (this->m_application) {
        this->m_application->m_login = this;
        g_tumorManager = this->CreateTumorManager();

        if (g_tumorManager) {
            BattlenetUI::Init();
        } else {
            this->m_loginResponse->UpdateLoginStatus(LOGIN_STATE_FAILED, LOGIN_NO_BATTLENET_MANAGER, nullptr, 0);
        }
    } else {
        if (g_tumorManager) {
            s_battlenetAllocator.Delete(g_tumorManager);
            g_tumorManager = nullptr;
        }

        this->m_loginResponse->UpdateLoginStatus(LOGIN_STATE_FAILED, LOGIN_NO_BATTLENET_APPLICATION, nullptr, 0);
    }
}

void BattlenetLogin::HandleDisconnectEvents(uint32_t index) {
    TSList<BN_EVENT>& events = this->m_events[index];
    bool disconnected = false;
    bool serviceDisconnected = false;

    for (BN_EVENT* event = events.Head(); event; event = events.Next(event)) {
        if (event->m_id == BN_EVENT_SERVICE_DISCONNECTED) {
            BattlenetUI::SetDisconnectedFromBattlenet(true);
            disconnected = true;
            serviceDisconnected = true;
            break;
        }

        if (event->m_id == BN_EVENT_SERVICE_FAILED) {
            BattlenetUI::SetDisconnectedFromBattlenet(true);
            this->m_loggedOn = false;

            if (!IsInOrEnteringWorld()) {
                disconnected = true;
                break;
            }
        }
    }

    if (!disconnected) {
        return;
    }

    for (BN_EVENT* event = events.Head(); event;) {
        BN_EVENT* next = events.Next(event);
        free(event->m_data);
        events.DeleteNode(event);
        event = next;
    }

    if (CGlueMgr::m_loginState == LOGIN_STATE_DOWNLOADFILE) {
        return;
    }

    if (!this->m_online) {
        this->m_logonStatus = LOGON_STATUS_FAILED;
    }

    if (serviceDisconnected) {
        this->m_loginResponse->UpdateLoginStatus(LOGIN_STATE_DISCONNECTED, LOGIN_OK, nullptr, 0);
    } else {
        int32_t result = this->m_logonResult;

        if (!result) {
            result = BattlenetLogin::LOGON_RESULT::LOGON_RESULT_UNKNOWN_105;
        }

        this->LogonResultBN(result);
    }

    this->m_loggedOn = false;
    this->m_online = false;

    Battlenet::TumorManager* manager = this->CreateTumorManager();
    this->DestroyTumorManager();
    g_tumorManager = manager;
    BattlenetUI::Init();
}

void BattlenetLogin::HandleInvoke(const Battlenet::Event::Larva::Invoke* invoke) {
    if (invoke->tag == 0) {
        if (invoke->m_authentication.tag == 0) {
            const Battlenet::Authentication::ModuleRequest& request = invoke->Get<0, Battlenet::Authentication::Response>().Get<0, Battlenet::Authentication::ModuleRequest>();

            if (!SStrCmpI(request.m_name.m_data, Battlenet::Event::AuthModule::RequestPassword.m_data, STORM_MAX_STR)) {
                this->m_moduleId = request.m_moduleId;
                this->GetLogonMethod();
            } else if (!SStrCmpI(request.m_name.m_data, Battlenet::Event::AuthModule::RequestToken.m_data, STORM_MAX_STR)) {
                this->m_moduleId = request.m_moduleId;
                this->SetTokenInfo(true, request.m_params[0].Get<1, uint32_t>());
            } else if (!SStrCmpI(request.m_name.m_data, Battlenet::Event::AuthModule::RequestMatrixCard.m_data, STORM_MAX_STR)) {
                this->m_moduleId = request.m_moduleId;
                const char* challenges = request.m_params[1].Get<0, BSN::String<256>>().m_data;
                const char* info = request.m_params[0].Get<0, BSN::String<256>>().m_data;
                this->SetAuthModuleMatrixInfo(info, challenges);
            } else if (!SStrCmpI(request.m_name.m_data, Battlenet::Event::AuthModule::RequestVirtualKeypadPIN.m_data, STORM_MAX_STR)) {
                this->m_moduleId = request.m_moduleId;
                this->SetAuthModulePinInfo(request.m_params[0].Get<0, BSN::String<256>>().m_data);
            } else if (!SStrCmpI(request.m_name.m_data, Battlenet::Event::AuthModule::ClearGameAccounts.m_data, STORM_MAX_STR)) {
                this->m_moduleId = request.m_moduleId;
                this->m_gameAccountLock.Enter();
                this->m_gameAccounts.Clear();
                this->m_gameAccountLock.Leave();
            } else if (!SStrCmpI(request.m_name.m_data, Battlenet::Event::AuthModule::AddGameAccount.m_data, STORM_MAX_STR)) {
                this->m_moduleId = request.m_moduleId;
                this->m_gameAccountLock.Enter();

                GameAccount* account = this->m_gameAccounts.New();
                account->m_region = request.m_params[0].Get<1, uint32_t>();
                SStrCopy(account->m_name, request.m_params[1].Get<0, BSN::String<256>>().m_data, sizeof(account->m_name));

                this->m_gameAccountLock.Leave();
            } else if (!SStrCmpI(request.m_name.m_data, Battlenet::Event::AuthModule::RequestGameAccount.m_data, STORM_MAX_STR)) {
                this->m_moduleId = request.m_moduleId;
                this->QueueEvent(BN_EVENT_GAME_ACCOUNTS_UPDATED, nullptr, 0);
            } else if (!SStrCmpI(request.m_name.m_data, Battlenet::Event::AuthModule::RequestSurveyInfo.m_data, STORM_MAX_STR)) {
                this->m_moduleId = request.m_moduleId;
                this->QueueEvent(BN_EVENT_SEND_SURVEY_INFO, nullptr, 0);
            } else if (!SStrCmpI(request.m_name.m_data, Battlenet::Event::AuthModule::ShowSurveyDialog.m_data, STORM_MAX_STR)) {
                this->m_moduleId = request.m_moduleId;
                this->QueueEvent(BN_EVENT_SHOW_SURVEY, nullptr, 0);
            }
        } else if (invoke->m_authentication.tag == 1) {
            if (this->m_serviceState == SERVICE_STATE::SERVICE_STATE_RECOVERED) {
                this->m_application->LogLevel("Ignoring Authentication Success invoke while in Service::RECOVERED state.", 4);
            } else {
                const Battlenet::Authentication::Complete& complete = invoke->Get<0, Battlenet::Authentication::Response>().Get<1, Battlenet::Authentication::Complete>();
                SStrCopy(this->m_username, complete.m_accountName.m_data, STORM_MAX_STR);
                this->m_accountFlags = complete.m_accountFlags;
                this->m_accountFlags2 = complete.m_accountFlags2;
                this->LogonResultBN(BattlenetLogin::LOGON_RESULT::LOGON_RESULT_SUCCESS);
            }
        } else if (invoke->m_authentication.tag == 2 && this->m_serviceState != SERVICE_STATE::SERVICE_STATE_INTERRUPTED) {
            char text[64];
            const Battlenet::Authentication::Failure& failure = invoke->Get<0, Battlenet::Authentication::Response>().Get<2, Battlenet::Authentication::Failure>();

            SStrPrintf(text, 63, "Battle.net Authentication failure code: %d", failure.m_error);
            ConsoleWrite(text, DEFAULT_COLOR);

            if (failure.m_error != BattlenetLogin::LOGON_RESULT::LOGON_RESULT_UNKNOWN_138) {
                this->LogonResultBN(failure.m_error);

                if (this->m_serviceState != SERVICE_STATE::SERVICE_STATE_ESTABLISHED) {
                    this->QueueEvent(BN_EVENT_LOGOFF, nullptr, 0);
                }
            }
        }
    } else if (invoke->tag == 1) {
        this->m_serviceState = invoke->m_service.tag;

        switch (invoke->m_service.tag) {
            case SERVICE_STATE::SERVICE_STATE_LOST:
                this->QueueEvent(BN_EVENT_SERVICE_FAILED, nullptr, 0);
                break;

            case SERVICE_STATE::SERVICE_STATE_FLOODING_ERROR:
                if (!invoke->Get<1, Battlenet::Service::State>().Get<SERVICE_STATE::SERVICE_STATE_FLOODING_ERROR, uint32_t>()) {
                    this->m_serviceState = SERVICE_STATE::SERVICE_STATE_RECOVERED;
                }

                break;

            case SERVICE_STATE::SERVICE_STATE_DISCONNECTED:
                this->QueueEvent(BN_EVENT_SERVICE_DISCONNECTED, nullptr, 0);
                break;

            case SERVICE_STATE::SERVICE_STATE_INTERRUPTED:
                this->QueueEvent(BN_EVENT_SERVICE_LOST, nullptr, 0);
                break;

            case SERVICE_STATE::SERVICE_STATE_RECOVERED:
                this->QueueEvent(BN_EVENT_SERVICE_RECOVERED, nullptr, 0);
                break;

            case SERVICE_STATE::SERVICE_STATE_ESTABLISHED:
                this->QueueEvent(BN_EVENT_RECONNECTED, nullptr, 0);
                break;
        }
    } else if (invoke->tag == 9) {
        if (invoke->m_realm.tag == 0) {
            int32_t tag = invoke->Get<9, Battlenet::Realm::Response>().Get<0, Battlenet::Realm::Update>().m_info.tag;

            if (tag == 0) {
                const Battlenet::Realm::Update& update = invoke->Get<9, Battlenet::Realm::Response>().Get<0, Battlenet::Realm::Update>();
                this->UpdateRealmListData(update.m_region, update.m_battlegroup, update.m_id, &update.m_info.Get<0, Battlenet::Realm::Info>(), update.m_info.Get<0, Battlenet::Realm::Info>().m_flags, false);
            } else if (tag == 1) {
                const Battlenet::Realm::Update& update = invoke->Get<9, Battlenet::Realm::Response>().Get<0, Battlenet::Realm::Update>();
                this->UpdateRealmListData(update.m_region, update.m_battlegroup, update.m_id, nullptr, 0, true);
            }
        } else if (invoke->m_realm.tag == 1) {
            int32_t tag = invoke->Get<9, Battlenet::Realm::Response>().Get<1, Battlenet::Realm::List>().tag;

            if (tag == 0) {
                this->m_realmLock.Enter();
                this->m_realms.Clear();
                this->m_realmListRequested = true;

                uint32_t count = invoke->Get<9, Battlenet::Realm::Response>().Get<1, Battlenet::Realm::List>().Get<0, BSN::Array<Battlenet::Realm::CharacterCount, 64>>().m_count;
                this->m_realmCharacterCountCount = count;

                if (count >= 64) {
                    count = 64;
                }

                this->m_realmCharacterCountCount = count;

                if (this->m_realmCharacterCounts) {
                    for (uint32_t i = 0; i < this->m_realmCharacterCountCount; i++) {
                        const Battlenet::Realm::CharacterCount& characterCount = invoke->Get<9, Battlenet::Realm::Response>().Get<1, Battlenet::Realm::List>().Get<0, BSN::Array<Battlenet::Realm::CharacterCount, 64>>()[i];
                        this->m_realmCharacterCounts[i].m_region = characterCount.m_region;
                        this->m_realmCharacterCounts[i].m_battlegroup = characterCount.m_battlegroup;
                        this->m_realmCharacterCounts[i].m_id = characterCount.m_id;
                        this->m_realmCharacterCounts[i].m_count = characterCount.m_count;
                    }
                }

                this->m_realmLock.Leave();
            } else if (tag == 1) {
                this->QueueEvent(BN_EVENT_REALM_LIST, nullptr, 0);
            }
        } else if (invoke->m_realm.tag == 2) {
            int32_t tag = invoke->Get<9, Battlenet::Realm::Response>().Get<2, Battlenet::Realm::JoinResponse>().tag;

            if (tag == 0) {
                const Battlenet::Realm::JoinInfo& join = invoke->Get<9, Battlenet::Realm::Response>().Get<2, Battlenet::Realm::JoinResponse>().Get<0, Battlenet::Realm::JoinInfo>();

                for (uint32_t i = 0; i < 40; i++) {
                    this->m_sessionKey[i] = join.m_sessionKey[i];
                }

                uint16_t port = (join.m_address.m_port[0] << 8) | join.m_address.m_port[1];
                uint32_t address = (((((join.m_address.m_address[0] << 8) | join.m_address.m_address[1]) << 8) | join.m_address.m_address[2]) << 8) | join.m_address.m_address[3];
                this->m_loginResponse->JoinRealmResult(this->m_joinRealmId, address, port, 0, 0);
            } else if (tag == 1) {
                uint32_t error = invoke->Get<9, Battlenet::Realm::Response>().Get<2, Battlenet::Realm::JoinResponse>().Get<1, uint32_t>();
                this->m_loginResponse->JoinRealmResult(0, 0, 0, 0, error);
            }
        }
    }
}

BattlenetLogin::~BattlenetLogin() {
    this->m_patchInstructionLock.Enter();
    this->m_patchInstructions.Clear();
    this->m_patchInstructionLock.Leave();

    this->m_gameAccountLock.Enter();
    this->m_gameAccounts.Clear();
    this->m_gameAccountLock.Leave();

    this->m_gameAccountSelected = 0;

    this->m_eventLock.Enter();
    this->m_events[0].Clear();
    this->m_events[1].Clear();
    this->m_eventLock.Leave();

    this->m_realmLock.Enter();
    this->m_realms.Clear();
    this->m_realmLock.Leave();

    if (g_tumorManager) {
        BattlenetUI::Uninit();
    }

    this->DestroyTumorManager();

    delete this->m_application;
    delete[] this->m_realmCharacterCounts;

    this->m_realmCharacterCounts = nullptr;

    Battlenet::Teardown();
}

void BattlenetLogin::EventQueueUpdate() {
    uint32_t index = this->m_eventIndex;

    this->m_eventLock.Enter();
    this->m_eventIndex = 1 - this->m_eventIndex;
    this->m_eventLock.Leave();

    this->HandleDisconnectEvents(index);

    TSList<BN_EVENT>& events = this->m_events[index];

    for (BN_EVENT* event = events.Head(); event;) {
        BN_EVENT* next = events.Next(event);

        switch (event->m_id) {
            case BN_EVENT_CONNECTED:
                this->Connected(*static_cast<NETADDR*>(event->m_data));
                break;

            case BN_EVENT_CANT_CONNECT:
                this->CantConnect();
                break;

            case BN_EVENT_DISCONNECTED:
                this->Disconnected();
                break;

            case BN_EVENT_DATA: {
                STORM_ASSERT_FATAL(g_tumorManager);

                uint32_t used;
                Battlenet::SystemClient& client = g_tumorManager->m_tumor;
                client.Recv(this->m_application->m_connection, event->m_data, event->m_size, used);
                break;
            }

            case BN_EVENT_REALM_LIST:
                this->BuildRealmListResult();
                break;

            case BN_EVENT_RECONNECTED:
                this->m_loginResponse->UpdateLoginStatus(LOGIN_STATE_RESPONSE_CONNECTED, LOGIN_OK, nullptr, 0);
                BattlenetUI::SetBattlenetConnectionRecovered();
                break;

            case BN_EVENT_SERVICE_LOST:
                BattlenetUI::SetDisconnectedFromBattlenet(false);
                break;

            case BN_EVENT_SERVICE_RECOVERED:
                BattlenetUI::SetBattlenetConnectionRecovered();
                break;

            case BN_EVENT_GAME_ACCOUNTS_UPDATED:
                FrameScript_SignalEvent(GLUE_EVENT_GAME_ACCOUNTS_UPDATED, nullptr);
                break;

            case BN_EVENT_LOGOFF:
                this->Logoff();
                break;

            case BN_EVENT_SHOW_SURVEY:
                this->m_surveyPending = true;
                this->m_surveyTime = OsGetAsyncTimeMs();
                FrameScript_SignalEvent(GLUE_EVENT_OPEN_STATUS_DIALOG, "%s%s", "CANCEL", FrameScript_GetText("LOGIN_STATE_SURVEY", -1, GENDER_NOT_APPLICABLE));
                break;

            case BN_EVENT_SEND_SURVEY_INFO:
                this->SendSurveyInfoToModule();

            default:
                SErrDisplayAppFatalMessage("", "", 0);
        }

        free(event->m_data);
        events.DeleteNode(event);
        event = next;
    }
}

void BattlenetApplication::RecvEvent(const Battlenet::Event::Header& header, const BSN::EncodedObject* data) {
    if (header.m_eventType == Battlenet::Event::EVENT_TYPE_LARVA) {
        BSN::BSNEncodedObject<Battlenet::Event::Larva::Invoke, Protocol> invoke;
        invoke.WalkAndGet(data);
        this->m_login->HandleInvoke(&invoke.m_data);
    } else if (header.m_eventType == Battlenet::Event::EVENT_TYPE_UPDATE) {
        BSN::BSNEncodedObject<Battlenet::Event::Update::Invoke, Protocol> invoke;
        invoke.WalkAndGet(data);
        this->m_login->HandleUpdateInvoke(&invoke.m_data);
    }
}

void BattlenetLogin::Update() {
    this->EventQueueUpdate();

    if (g_tumorManager) {
        Battlenet::SystemClient& client = g_tumorManager->m_tumor;
        client.Process(OsGetAsyncTimeMs());
    }

    if (this->m_surveyPending && this->m_serviceState != SERVICE_STATE::SERVICE_STATE_LOST && this->m_serviceState != SERVICE_STATE::SERVICE_STATE_INTERRUPTED && OsGetAsyncTimeMs() - this->m_surveyTime > 1000) {
        this->m_surveyPending = false;
        FrameScript_SignalEvent(GLUE_EVENT_CLOSE_STATUS_DIALOG, nullptr);

        if (g_tumorManager) {
            Battlenet::Event::Creep::Invoke invoke;
            Battlenet::Authentication::Request* authentication = invoke.Set<0, Battlenet::Authentication::Request>();
            Battlenet::Authentication::ModuleMessage* message = authentication->Set<2, Battlenet::Authentication::ModuleMessage>();
            message->m_moduleId = this->m_moduleId;
            message->m_name = Battlenet::Event::AuthModule::SurveyDialogComplete;
            g_tumorManager->SendEvent<Battlenet::Event::Creep::Invoke, Protocol>(Battlenet::Event::CREEP, invoke);
        }
    }
}

bool BattlenetLogin::IsConnected() {
    return this->m_serviceState == SERVICE_STATE::SERVICE_STATE_ESTABLISHED || this->m_serviceState == SERVICE_STATE::SERVICE_STATE_RECOVERED || this->m_serviceState == SERVICE_STATE::SERVICE_STATE_FLOODING_ERROR;
}

LOGIN_STATE BattlenetLogin::NextSecurityState(LOGIN_STATE state) {
    return LOGIN_STATE_CHECKINGVERSIONS;
}

const uint8_t* BattlenetLogin::GetKeyMap() {
    return &this->m_pinKeyMap[1];
}

bool BattlenetLogin::IsTrialAccount() {
    return (this->m_accountFlags & ACCOUNT_FLAGS::ACCOUNT_TRIAL) != 0;
}

bool BattlenetLogin::IsProPassAccount() {
    return (this->m_accountFlags & ACCOUNT_FLAGS::ACCOUNT_PRO_PASS) != 0;
}

bool BattlenetLogin::IsGMAccount() {
    return (this->m_accountFlags & ACCOUNT_FLAGS::ACCOUNT_GAME_MASTER) != 0;
}

bool BattlenetLogin::GetMatrixInfo(uint32_t* width, uint32_t* height, uint32_t* minDigits, uint32_t* maxDigits, bool* flipCoords, uint32_t* challengeCount) {
    STORM_ASSERT_FATAL(width && height && minDigits && maxDigits && challengeCount && flipCoords);

    if (!this->m_matrixEnabled) {
        return false;
    }

    *width = this->m_matrixWidth;
    *height = this->m_matrixHeight;
    *minDigits = this->m_matrixMinDigitCount;
    *maxDigits = this->m_matrixMaxDigitCount;
    *flipCoords = this->m_matrixFlipCoords;
    *challengeCount = this->m_matrixChallengeCount;
    return true;
}

bool BattlenetLogin::GetMatrixCoordinates(uint32_t index, uint32_t* x, uint32_t* y) {
    STORM_ASSERT_FATAL(x && y);

    if (!this->m_matrixEnabled || !this->m_matrixData || index >= this->m_matrixChallengeCount) {
        return false;
    }

    uint32_t coordinate = this->m_matrixData[index];
    *x = coordinate % this->m_matrixWidth;
    *y = coordinate / this->m_matrixWidth;

    STORM_ASSERT_FATAL(*y < this->m_matrixHeight);

    return true;
}

uint32_t BattlenetLogin::GetNumGameAccounts() {
    return this->m_gameAccounts.m_count;
}

const char* BattlenetLogin::GetGameAccountName(uint32_t index) {
    if (index < this->m_gameAccounts.m_count) {
        return this->m_gameAccounts.m_data[index].m_name;
    }

    return nullptr;
}

uint32_t BattlenetLogin::GetGameAccountRegion(uint32_t index) {
    if (index < this->m_gameAccounts.m_count) {
        return this->m_gameAccounts.m_data[index].m_region;
    }

    return 0;
}

void BattlenetLogin::GetVersionProof(const uint8_t* versionChallenge) {
    SErrDisplayAppFatalMessage("", "", 0);
}

void BattlenetLogin::SetPinInfo(bool enabled, uint32_t seed, const uint8_t* salt) {
    SErrDisplayAppFatalMessage("", "", 0);
}

void BattlenetLogin::GetPinInfo(bool* enabled, uint8_t** salt, uint8_t** hash) {
    SErrDisplayAppFatalMessage("", "", 0);
}

void BattlenetLogin::SetMatrixInfo(bool enabled, uint8_t width, uint8_t height, uint8_t minDigits, uint8_t maxDigits, bool flipCoords, uint8_t challengeCount, uint64_t seed, const uint8_t* sessionKey, uint32_t sessionKeyLength) {
    SErrDisplayAppFatalMessage("", "", 0);
}

void BattlenetLogin::GetMatrixProof(bool* enabled, const uint8_t** proof) const {
    SErrDisplayAppFatalMessage("", "", 0);
}

void BattlenetLogin::GetTokenInfo(bool* enabled, char* token) {
    SErrDisplayAppFatalMessage("", "", 0);
}

void BattlenetLogin::LogonResult(Grunt::Result result, const uint8_t* sessionKey, uint32_t sessionKeyLength, uint16_t flags) {
    SErrDisplayAppFatalMessage("", "", 0);
}

void BattlenetLogin::ReconnectResult(Grunt::Result result, const uint8_t* sessionKey, uint32_t sessionKeyLength, uint16_t flags) {
    SErrDisplayAppFatalMessage("", "", 0);
}

int32_t BattlenetLogin::GetServerId() {
    return 0;
}

const uint8_t* BattlenetLogin::GetVersionChallenge() {
    SErrDisplayAppFatalMessage("", "", 0);
}

void BattlenetLogin::Reconnect() {
}

int32_t BattlenetLogin::Wait(const char* message, LoginData& loginData) {
    SErrDisplayAppFatalMessage("", "", 0);
}

void BattlenetLogin::ProveVersion(const uint8_t* versionChecksum) {
    SErrDisplayAppFatalMessage("", "", 0);
}

void BattlenetLogin::FileAccept(bool accept, uint64_t offset) {
    SErrDisplayAppFatalMessage("", "", 0);
}

void BattlenetLogin::FileComplete(bool success) {
    SErrDisplayAppFatalMessage("", "", 0);
}

int32_t BattlenetLogin::GetSurveyId() {
    SErrDisplayAppFatalMessage("", "", 0);
}

void BattlenetLogin::SendSurveyData(uint16_t size, uint8_t* data) {
    SErrDisplayAppFatalMessage("", "", 0);
}

void BattlenetLogin::SendSurveyFailed() {
    SErrDisplayAppFatalMessage("", "", 0);
}

LOGIN_SERVER_TYPE BattlenetLogin::GetLoginServerType() {
    return LOGIN_SERVER_TYPE_BATTLENET;
}
