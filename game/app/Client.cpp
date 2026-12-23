#include "engine/base/Profile.h"
#include "engine/platform/OsBotDetection.h"
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "game/app/Client.h"
#include "engine/base/Base.h"
#include "engine/base/CmdLine.h"
#include "engine/base/Processor.h"
#include "engine/blizzard-core/util/OggDecompress.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/blizzard-core/mpq/Types.h"
#include "engine/blizzard-core/streaming/Manifests.h"
#include "engine/blizzard-core/streaming/Streaming.h"
#include "engine/blizzard-core/streaming/Tracker.h"
#include "engine/blizzard-core/util/SHA1.h"
#include "engine/blizzard-core/system/Time.h"
#include "engine/console/ConsoleCommand.h"
#include "engine/console/ConsoleVar.h"
#include "engine/console/IConsole.h"
#include "engine/console/Types.h"
#include "engine/event/Event.h"
#include "engine/ui/frames/CSimpleRender.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/ui/xml/FrameXML.h"
#include "engine/ui/xml/XMLTree.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/util/GxuLight.h"
#include "third-party/lua-5.1/src/lua.h"
#include "engine/models/M2Cache.h"
#include "engine/platform/Gui.h"
#include "engine/platform/Input.h"
#include "engine/platform/OsFile.h"
#include "engine/platform/OsIME.h"
#include "engine/platform/Path.h"
#include "engine/platform/System.h"
#include "engine/platform/Time.h"
#include "engine/platform/TimeManager.h"
#include "engine/graphics/screen/Scrn.h"
#include "engine/services/AsyncFile.h"
#include "engine/models/ModelBlob.h"
#include "engine/services/Profile.h"
#include "engine/services/SysMessage.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/storm/storm.h"
#include "engine/math/crandom.h"
#include "game/entities/appearance/CharacterComponent.h"
#include "game/app/console/ConsoleClient.h"
#include "game/app/console/ConsoleDevice.h"
#include "game/data/cache/DBCacheInstances.h"
#include "game/data/db/DBClient.h"
#include "game/data/records/Cfg_ConfigsRec.h"
#include "game/data/records/MapRec.h"
#include "game/data/names/DeclinedWords.h"
#include "game/sound/voice/VoiceChat.h"
#include "game/ui/world-overlay/PlayerName.h"
#include "game/network/warden/WardenClient.h"
#include "game/entities/effects/WTOBJECT.h"
#include "game/world/time/GameTime.h"
#include "game/data/names/ValidateName.h"
#include "game/app/ClientCommands.h"
#include "game/ui/login/CGlueMgr.h"
#include "game/ui/login/GlueMgr.h"
#include "game/app/Hardware.h"
#include "game/app/WowSysMessageOutput.h"
#include "game/app/DebugFeatures.h"
#include "engine/base/CDataStore.h"
#include "engine/math/C3Vector.h"
#include "game/network/Types.h"
#include "game/ecs/Ecs.h"
#include "game/entities/objects/ObjectEcs.h"
#include "game/entities/movement/Movement.h"
#include "game/entities/players/Player_C.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/world/World.h"
#include "game/network/client-services/ClientServices.h"
#include "engine/math/cmath.h"
#include "game/app/LoadingScreen.h"
#include "game/spells/Spell_C.h"
#include "game/spells/SpellVisuals.h"
#include "game/network/connection/NetClient.h"
#include "game/entities/items/Container_C.h"
#include "game/entities/corpses/Corpse_C.h"
#include "game/entities/objects/DynamicObject_C.h"
#include "game/entities/effects/Effect_C.h"
#include "game/entities/game-objects/GameObject_C.h"
#include "game/entities/items/Item_C.h"
#include "game/ui/loot/LootRoll.h"
#include "game/entities/effects/Missile_C.h"
#include "game/entities/movement/Movement_C.h"
#include "game/entities/effects/ObjectEffect.h"
#include "game/entities/players/Player_C.h"
#include "game/ui/trade/Trade_C.h"
#include "game/entities/units/Unit_C.h"
#include "engine/memory/HeapUsage.h"
#include "engine/memory/ObjectAlloc.h"
#include "game/entities/manager/ObjectMgrClient.h"
#include "game/sound/SoundInterface2.h"
#include "game/ui/framework/AddOns.h"
#include "game/ui/character/BarberShop.h"
#include "game/ui/social/BattlenetUI.h"
#include "game/ui/chat/ChatFrame.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/loot/LootFrame.h"
#include "game/ui/group/PartyFrame.h"
#include "game/ui/framework/ScriptEvents.h"
#include "game/ui/support/Tutorial.h"
#include "game/ui/framework/Types.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/ui/addons/BannedAddOns.h"
#include "game/world/camera/Camera.h"
#include "game/ui/input/InputControl.h"
#include "game/ui/world-overlay/SmartScreenRect.h"
#include "game/world/AreaList.h"
#include "game/world/time/FrameTime.h"
#include "game/world/map/CMap.h"
#include "game/world/weather/MapWeather.h"
#include "game/world/shadows/shadow.h"
#include "game/world/World.h"
#include "game/world/WorldParam.h"
#include "game/network/download/PatchFiles.h"
#include "game/network/connection/RealmConnection.h"
#include "game/network/connection/WDataStore.h"
#include "game/network/client-services/AccountData.h"
#include "game/network/client-services/ClientServices.h"
#include "game/ui/social/FriendList.h"
#include "game/app/WowSysMessageOutput.h"
#include "GameVersion.h"
#include "game/app/DebugFeatures.h"
#include "game/extensions/Tables.h"

namespace {

class ForEveryRunOnceWTF {
    public:
    TSGrowableArray<char*> m_files;

    static int32_t AppendFileName(OS_FILE_DATA& data, void* param);
    static int FileNameCompare(const void* a, const void* b);

    void Execute(int32_t (*callback)(const char*));
};

}

static const _ARGLIST s_wowArgList[] = {
    { 0, CMD_RES_800x600, "800x600", nullptr },
    { 0, CMD_RES_1024x768, "1024x768", nullptr },
    { 0, CMD_RES_1280x960, "1280x960", nullptr },
    { 0, CMD_RES_1280x1024, "1280x1024", nullptr },
    { 0, CMD_RES_1600x1200, "1600x1200", nullptr },
    { 0, CMD_16_BIT, "16bit", nullptr },
    { 0, CMD_UP_TO_DATE, "uptodate", nullptr },
    { 0, CMD_NO_SOUND, "nosound", nullptr },
    { 0, CMD_SOUND_CHAOS, "soundchaos", nullptr },
    { 0, CMD_NO_FIX_LAG, "nofixlag", nullptr },
    { 0, CMD_DEPTH_16, "d16", nullptr },
    { 0, CMD_DEPTH_24, "d24", nullptr },
    { 0, CMD_DEPTH_32, "d32", nullptr },
    { 0, CMD_WINDOWED, "windowed", nullptr },
    { 0, CMD_HW_DETECT, "hwdetect", nullptr },
    { 0, CMD_CONSOLE, "console", nullptr },
    { 0x20000, CMD_GX_OVERRIDE, "gxoverride", nullptr },
};

static uint32_t s_startArchivePriority = 0x40;

static ARCHIVEINFO s_archives[NUM_ARCHIVES] = {
    { "alternate.MPQ", ARCHIVE_ALTERNATE, 3, false },
    { "interface.MPQ", ARCHIVE_REQUIRED, 1, false },
    { "misc.MPQ", ARCHIVE_REQUIRED, 1, false },
    { "model.MPQ", ARCHIVE_REQUIRED, 1, false },
    { "texture.MPQ", ARCHIVE_REQUIRED, 1, false },
    { "terrain.MPQ", ARCHIVE_REQUIRED, 1, false },
    { "wmo.MPQ", ARCHIVE_REQUIRED, 1, false },
    { "sound.MPQ", ARCHIVE_REQUIRED, 1, false },
    { "fonts.MPQ", ARCHIVE_REQUIRED, 1, false },
    { "dbc.MPQ", ARCHIVE_REQUIRED, 1, false },
    { "speech.MPQ", ARCHIVE_REQUIRED, 1, false },
    { "expansionloc.MPQ", ARCHIVE_OPTIONAL, 1, false },
    { "lichkingloc.MPQ", ARCHIVE_OPTIONAL, 1, false },
    { "expansionspeech.MPQ", ARCHIVE_OPTIONAL, 1, false },
    { "lichkingspeech.MPQ", ARCHIVE_OPTIONAL, 1, false },
    { "expansion.MPQ", ARCHIVE_OPTIONAL, 3, false },
    { "lichking.MPQ", ARCHIVE_OPTIONAL, 3, false },
    { "common.MPQ", ARCHIVE_REQUIRED, 2, false },
    { "common-2.MPQ", ARCHIVE_OPTIONAL, 2, false },
    { "****\\locale-****.MPQ", ARCHIVE_REQUIRED, 2, false },
    { "****\\speech-****.MPQ", ARCHIVE_REQUIRED, 2, false },
    { "****\\expansion-locale-****.MPQ", ARCHIVE_OPTIONAL, 2, false },
    { "****\\lichking-locale-****.MPQ", ARCHIVE_OPTIONAL, 2, false },
    { "****\\expansion-speech-****.MPQ", ARCHIVE_OPTIONAL, 2, false },
    { "****\\lichking-speech-****.MPQ", ARCHIVE_OPTIONAL, 2, false },
    { "development.MPQ", ARCHIVE_OPTIONAL, 1, false },
    { "streaming.MPQ", ARCHIVE_STREAMING, 1, false },
    { "streamingloc.MPQ", ARCHIVE_STREAMING, 1, false },
};
static const char* s_dataDirectories[3] = { "Data\\", "..\\Data\\", "Data\\" };

WowClientDB<Startup_StringsRec> g_startup_StringsDB;

const char* s_iniLocaleNames[NUM_LOCALES] = { "enUS", "koKR", "frFR", "deDE", "zhCN", "zhTW", "esES", "esMX", "ruRU" };

uint32_t s_localeIds[NUM_LOCALES] = { 'enUS', 'koKR', 'frFR', 'deDE', 'zhCN', 'zhTW', 'esES', 'esMX', 'ruRU' };

int32_t s_region;

uint8_t s_expansionLevel;

static uint32_t s_numPatchArchives;

static uint32_t s_firstBaseArchive;

CRndSeed g_rndSeed(0);

static TSGrowableArray<SArchive*> s_archiveHandles;
#line 253

static char s_iniLocale[5];
static const EGxTexFilter s_textureFilterModes[] = { GxTex_LinearMipNearest, GxTex_LinearMipLinear, GxTex_Anisotropic, GxTex_Anisotropic, GxTex_Anisotropic, GxTex_Anisotropic };

static const uint32_t s_textureMaxAnisotropy[] = { 1, 1, 2, 4, 8, 16 };

static uint32_t s_streamingDiag;

static char s_streamingError[2051];

HEVENTCONTEXT g_clientEventContext;

static STARTUP_STRING_ID s_closeErrorStringId;

static uint32_t s_timeTestError;

static uint32_t s_unk_B2FA10;

static char s_installLocation[1024];

bool g_hasIsoLocale[NUM_DB_LOCALES];

WOW_LOCALE s_locale;

static const char* s_directory;

static float s_spawnRotation;

static uint32_t s_zoneID;

int32_t s_isPvPRealm;

static int32_t s_gameInitialized;

static int32_t s_clientTaxiBenchIsOnTaxi;

static int32_t s_clientTaxiBenchEnabled;

static double s_clientTaxiBenchMinFPS;

static double s_clientTaxiBenchMaxFPS;

static double s_clientTaxiBenchTotalTime;

static uint32_t s_clientTaxiBenchTotalFrames;

static uint32_t s_clientTaxiBenchDelayTime;

static uint64_t s_clientTaxiTimestamp;

uint8_t s_botCheckEnabled;

static uint32_t s_botCheckStartTime;

int32_t s_botCheckDelay;

volatile long s_additionalCheckArmed;

static C3Vector s_spawnPosition;

template <>
CommandManager* StaticSingleton<CommandManager>::m_instance = nullptr;

static int32_t ListArchiveFilter(const char* fileName, void* param) {
    ARCHIVELISTPARAMS* params = static_cast<ARCHIVELISTPARAMS*>(param);

    if (SStrCmpI(fileName, params->m_prefix, params->m_prefixLength)) {
        return 1;
    }

    return params->m_callback(fileName, params->m_param);
}

static void ListArchives(const char* prefix, ARCHIVE_INDEX index, int32_t (*callback)(const char* fileName, void* param), void* param) {
    ARCHIVELISTPARAMS params;
    params.m_prefix = prefix;
    params.m_prefixLength = SStrLen(prefix);
    params.m_callback = callback;
    params.m_param = param;

    for (uint32_t i = 0; i < s_numPatchArchives; i++) {
        SFile::List(s_archiveHandles.m_data[i], ListArchiveFilter, &params);
    }

    SArchive* archive = s_archiveHandles.m_data[index + s_firstBaseArchive];

    if (archive) {
        SFile::List(archive, ListArchiveFilter, &params);
    }
}

CommandManager::~CommandManager() {
    for (uint32_t i = 0; i < this->m_containerCount; i++) {
        this->m_containers[i]->Uninstall();
        delete this->m_containers[i];
    }
}

int32_t Packet_SMSG_NOTIFICATION(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    char text[4096];
    const char* message = text;
    bool show = true;
    bool chat = false;
    msg->GetString(text, sizeof(text));

    if (!SStrCmp(text, "DEBUGACTION: ", 13)) {
        message = &text[13];
    }

    if (*message != '~') {
        CGGameUI::AddErrorMessage(message, 1);
        ConsoleWriteA("%s", ERROR_COLOR, message);
        return 1;
    }

    message++;

    if (*message == '>') {
        show = false;
        message++;
    }

    if (*message == '#') {
        show = false;
        chat = true;
        message++;
    }

    int32_t type = 0;
    int32_t color = ERROR_COLOR;

    // The character after the mark is a chat type and a console colour: one that is neither leaves both as they were,
    // and a text that ends at the mark has nothing after it.
    if (*message == '^' && message[1]) {
        type = message[1] - '0';
        color = type;
        message += 2;

        if (color < 0 || color >= NUM_COLORTYPES) {
            color = ERROR_COLOR;
        }

        if (type < 0 || type >= CHAT_MSG_MAX) {
            type = 0;
        }
    } else if (*message == '^') {
        message++;
    }

    if (show) {
        CGGameUI::AddErrorMessage(message, color == ERROR_COLOR);
    }

    ConsoleWriteA("%s", static_cast<COLOR_T>(color), message);

    if (chat) {
        CGChat::AddChatMessage(message, type, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
    }

    return 1;
}

static void MovementInit() {
    char logFile[260];

    if (!SRegLoadString("World of Warcraft\\Client", "MoveLogFile", 0, logFile, sizeof(logFile)) || !logFile[0]) {
        SRegSaveString("World of Warcraft\\Client", "MoveLogFile", 0, "ClientMovement.txt");
        SStrCopy(logFile, "ClientMovement.txt", sizeof(logFile));
    }

    uint32_t processId = SGetCurrentProcessId();
    char* exten = SStrChrR(logFile, '.');
    STORM_ASSERT(exten);
    SStrPrintf(exten, logFile + sizeof(logFile) - exten, "%04d.txt", processId);
    MovementInitialize(logFile);
    EventRegisterEx(EVENT_ID_IDLE, MovementIdleMoveUnits, nullptr, 2.0f);
}

static int32_t PollNet(const void* data, void* param) {
    PROFILE_ZONE_N("Net poll");
    Ecs::RunPhase(Ecs::PHASE_BEGIN_FRAME);
    RealmConnection::PollNet(nullptr, nullptr);
    WardenClient_Process();
    Ecs::RunPhase(Ecs::PHASE_AFTER_NETWORK);
    return 1;
}

static int32_t EnableCallback(const void* data, void* param) {
    const EVENT_DATA_UPDATE* update = static_cast<const EVENT_DATA_UPDATE*>(data);
    FrameTime::Update(update->m_elapsedSec, update->m_time);
    return 1;
}

static void SetDefaults(OPTION_PAGE page) {
    DefaultSettings* defaults = ConsoleDeviceGetDefaultSettings();

    if (page == OPTION_PAGE_0) {
        if (s_desktopGammaCvar) {
            s_desktopGammaCvar->Set("0", true, false, false, true);
            s_desktopGammaCvar->Update();
        }

        if (s_gammaCvar) {
            s_gammaCvar->Set("1.0", true, false, false, true);
            s_gammaCvar->Update();
        }

        CVar* var = CVar::Lookup("windowResizeLock");

        if (var) {
            var->Set(var->m_defaultValue.m_str, true, false, false, true);
        }
    } else if (page == OPTION_PAGE_1) {
        if (s_cvTextureFilteringMode) {
            s_cvTextureFilteringMode->Set(defaults->trilinear ? "1" : "0", true, false, false, true);
        }
    } else if (page == OPTION_PAGE_2) {
        CVar* var = CVar::Lookup("gxStereoEnabled");

        if (var) {
            var->Set(var->m_defaultValue.m_str, true, false, false, true);
        }

        var = CVar::Lookup("gxStereoConvergence");

        if (var) {
            var->Set(var->m_defaultValue.m_str, true, false, false, true);
        }

        var = CVar::Lookup("gxStereoSeparation");

        if (var) {
            var->Set(var->m_defaultValue.m_str, true, false, false, true);
        }
    }
}

void ZoneDebugDestroy() {
}

static void WowClientDestroy() {
    ValidateNameDestroy();
    DeclinedWordsDestroy();
    SpellVisualsShutdown();
    InputControlDestroy();
    CGlueMgr::Shutdown();
    ShutdownAddOns();
    DestroyBannedAddOns();
    DBCache_ClearHandlers();
    DBCache_Destroy();
    ZoneDebugDestroy();
    CEffect::Destroy();
    CCharacterComponent::Destroy();
    FrameXML_FreeHashNodes();
    FrameXML_ClearFactories();
    ObjectEffectSystem_ShutDown();
    SI2::ShutDown(0);
    FrameScript_Destroy();
    LoadingScreenShutdown();
    WowSysMessageOutput::Shutdown();
    ConsoleCommandUnregister("reloadUI");
    ConsoleCommandUnregister("perf");
    ConsoleCommandUnregister("timingInfo");
    ClientDBShutdown();
    SysMsgShutdown();
}

static bool IsPTRBuild() {
    bool isPTR = false;
    uint32_t size = 0;
    char* data = GetComponentVersionData(&size);

    if (data) {
        XMLTree* tree = XMLTree_Load(data, size);

        if (tree) {
            XMLNode* root = XMLTree_GetRoot(tree)->m_child;

            if (root) {
                XMLNode* product = root->GetChildByName("product");

                if (product && !SStrCmp(product->m_body, "WoWT", STORM_MAX_STR)) {
                    isPTR = true;
                }
            }

            XMLTree_Free(tree);
        }

        delete[] data;
    }

    return isPTR;
}

uint8_t GetClientExpansionLevel() {
    return s_expansionLevel;
}

void SetPaths() {
    SFile::DisableSFileCheckDisk();
    SFile::EnableDirectAccess(0);

    const char* path = CmdLineGetString(CMD_DATA_DIR);
    char buffer[260];

    if (!*path) {
        OsGetExePath(buffer, sizeof(buffer));
        path = buffer;
    }

    OsSetCurrentDirectory(path);
    SFile::SetBasePath(path);
    s_unk_B2FA10 = 0;
    SFile::SetDataPath(s_dataDirectories[0]);
}

const char* GetInstallLocationString() {
    if (!SFile::IsTrial()) {
        return nullptr;
    }

    if (!s_installLocation[0]) {
        if (IsPTRBuild()) {
            SRegLoadString("World of Warcraft\\PTR", "RetailInstallPath", 1, s_installLocation, sizeof(s_installLocation));
            return s_installLocation;
        }

        SRegLoadString("World of Warcraft", "RetailInstallPath", 1, s_installLocation, sizeof(s_installLocation));
    }

    return s_installLocation;
}

static bool BuildDataFileName(int32_t directory, char* buffer, uint32_t size, const char* pattern, const char* localeName) {
    if (directory == 2) {
        if (!GetInstallLocationString()) {
            return false;
        }

        SStrPrintf(buffer, size, "%s%s%s", GetInstallLocationString(), s_dataDirectories[2], pattern);
    } else {
        SStrPrintf(buffer, size, "%s%s", s_dataDirectories[directory], pattern);
    }

    STORM_ASSERT(SStrLen(localeName) == 4);

    for (char* token = SStrStr(buffer, "****"); token; token = SStrStr(buffer, "****")) {
        memcpy(token, localeName, 4);
    }

    return true;
}

bool CheckDataFilesExist() {
    char installPath[1024] = {};
    char dataPath[1024];
    char parentPath[1024];

    BuildDataFileName(0, dataPath, sizeof(dataPath), s_archives[ARCHIVE_INDEX_COMMON].m_name, "----");
    BuildDataFileName(1, parentPath, sizeof(parentPath), s_archives[ARCHIVE_INDEX_COMMON].m_name, "----");

    if (BuildDataFileName(2, installPath, sizeof(installPath), s_archives[ARCHIVE_INDEX_COMMON].m_name, "----")) {
        return OsFileExists(dataPath) || OsFileExists(parentPath) || OsFileExists(installPath);
    }

    return OsFileExists(dataPath) || OsFileExists(parentPath);
}

static void CheckAvailableLocales(char* locale) {
    if (!CheckDataFilesExist()) {
        return;
    }

    for (int32_t i = 0; i < NUM_DB_LOCALES; i++) {
        char path[1024];
        g_hasIsoLocale[i] = false;

        for (int32_t directory = 0; directory < 3; directory++) {
            if (BuildDataFileName(directory, path, sizeof(path), s_archives[ARCHIVE_INDEX_LOCALE].m_name, g_localeNames[i]) && OsFileExists(path)) {
                g_hasIsoLocale[i] = true;
                break;
            }
        }
    }

    int32_t index = LocaleNameToIndex(locale);

    for (int32_t i = 0; i < NUM_DB_LOCALES && !g_hasIsoLocale[index]; i++) {
        index = (index + 1) % NUM_DB_LOCALES;
    }

    SStrCopy(locale, g_localeNames[index], STORM_MAX_STR);
}
int ForEveryRunOnceWTF::FileNameCompare(const void* a, const void* b) {
    return SStrSortUTF8I(*static_cast<char* const*>(a), *static_cast<char* const*>(b), STORM_MAX_STR);
}

static int32_t ClientIdle(const void* data, void* param) {
    PROFILE_ZONE_N("Client idle");
    ClientGameTimeTickHandler(data, param);
    Player_C_ZoneUpdateHandler(data, param);

    return 1;
}

void ClientPostClose(STARTUP_STRING_ID reason) {
    s_closeErrorStringId = reason;
    EventPostClose();
}

static void LogRealmInfo(char* buffer, uint32_t size) {
    REALM_INFO* realm = ClientServices::GetSelectedRealm();

    if (realm && realm->realmName[0] && realm->realmAddress[0]) {
        SStrPack(buffer, "Realm: ", size);
        SStrPack(buffer, realm->realmName, size);
        SStrPack(buffer, " [", size);
        SStrPack(buffer, realm->realmAddress, size);
        SStrPack(buffer, "]", size);
    } else {
        SStrPack(buffer, "Realm: ???", size);
    }

    SStrPack(buffer, "\r\n", size);
}

static void LogObjectInfo(CGObject_C* object, const char* label, char* buffer, uint32_t size) {
    if (!SMemIsValidPointer(object, sizeof(CGObject_C), 0)) {
        return;
    }

    C3Vector position = object->GetPosition();
    WOWGUID guid = object->m_obj->m_guid;

    char line[260];
    SStrPrintf(line, sizeof(line), "%s: %s, %016I64X, (%g,%g,%g)\r\n", label, object->GetObjectName(), guid, position.x, position.y, position.z);
    SStrPack(buffer, line, size);
}

static void SetInstallPath() {
    const char* key = "World of Warcraft";

    if (IsPTRBuild()) {
        key = "World of Warcraft\\PTR";
    }

    if (SFile::IsTrial()) {
        key = "World of Warcraft Trial";
    }

    char path[1560];
    GetExecutablePathUTF8(path, sizeof(path));

    if (!path[0]) {
        return;
    }

    char* slash = SStrChrR(path, '\\');

    if (!slash) {
        return;
    }

    slash[1] = '\0';

    if (SFile::IsTrial()) {
        SRegSaveString(key, "InstallPath", 1, path);
    } else {
        SRegSaveString(key, "InstallPath", 4, path);
    }
}

static void LoadMFIL(const char* file) {
    Blizzard::Time::GetElapsedSinceStart(true);

    if (OsFileExists(file) && file) {
        s_streamingDiag |= 1;
        int32_t initialized = SFile::InitializeStreaming(file);
        OsDeleteFile("WoW.stor");

        if (initialized) {
            s_streamingDiag |= 2;
        } else {
            SStrCopy(s_streamingError, SFile::GetErrorDetails(), 2048);
        }
    }

    if (SFile::IsTrial()) {
        InitOggDecompression();
    }

    SFile::SetStreamingStatus(s_streamingDiag & 1, (s_streamingDiag >> 1) & 1, (s_streamingDiag >> 2) & 1, (s_streamingDiag >> 3) & 1, GAME_BUILD);
}

void StartupReport(bool firstRun) {
    uint32_t speedTest;

    if (!SRegLoadValue("World of Warcraft Trial", "SpeedTest", 1, &speedTest)) {
        speedTest = 0;
    }

    Blizzard::Streaming::FileManifest::SetSpeedTest(speedTest);
    StartupReportSetSpeedTest(speedTest);
    Tracker::SetLocale(CVar::Lookup("locale")->m_stringValue.m_str);
    Tracker::SetBuildnum(GAME_BUILD);
    StartupReportSendTelemetry(true, firstRun);
    World::SetFrameCntCallback(StartupReportFrameCallback);
}

static int32_t LoadNewWorld(const void* data, void* param) {
    // Port: every object is still whole here, and this can be the middle of a packet.
    Ecs::WorldLeave();
    ClientServices::Connection()->CharacterSetInGame(0);
    MovementDestroy();
    EventUnregister(EVENT_ID_IDLE, MovementIdleMoveUnits);
    CMissile::RemoveMissiles();
    Spell_C_StopTargeting();
    CGBarberShop::DisableBarberShop();
    ClntObjMgrDestroy();
    SpellVisualsClear();
    CEffect::Destroy();
    CGWorldFrame::SetScreenEffect(SCREEN_EFFECT_ID_NONE);

    if (CGWorldFrame::GetActive()) {
        CGWorldFrame::GetActive()->UnitClear();
    }

    CGUnit_C::StopMissileTrajectoryTargeting();
    World::UnloadMap();

    if (World::s_weather) {
        World::s_weather->Reset();
    }

    SI2::SetWeatherKitID(-1);
    Spell_C_ClearCooldowns();
    ClntObjMgrInitializeStd(s_zoneID);
    Ecs::WorldEnter(s_zoneID);
    MovementInit();
    CloseAllLootRolls();
    CGPartyInfo::CheckClearLFGSlot();
    AsyncFileReadIngameProgressCallback(nullptr, nullptr);
    AsyncFileReadSetProgressCallback(LoadingScreenAsyncCallback, nullptr);
    World::SetLoadProgressCallback(LoadingScreenWorldCallback, nullptr);
    CWorld::LoadMap(s_directory, &s_spawnPosition, s_zoneID, 1);
    AsyncFileReadSetProgressCallback(nullptr, nullptr);
    World::SetLoadProgressCallback(nullptr, nullptr);

    CGCamera* camera = CGWorldFrame::GetActiveCamera();
    camera->m_position = s_spawnPosition;
    camera->SetFacing(s_spawnRotation, 0.0f, 0.0f);
    camera->SetTarget(nullptr, 0);

    if (param) {
        CDataStore msg;
        msg.Put(static_cast<uint32_t>(MSG_MOVE_WORLDPORT_ACK));
        msg.Finalize();
        ClientServices::Send2(&msg);
    }

    return 1;
}

static int32_t Packet_SMSG_NEW_WORLD(void* param, NETMESSAGE msgID, uint32_t time, CDataStore* msg) {
    STORM_ASSERT(msgID == SMSG_NEW_WORLD);

    msg->Get(s_zoneID);
    msg->Get(s_spawnPosition.x);
    msg->Get(s_spawnPosition.y);
    msg->Get(s_spawnPosition.z);
    msg->Get(s_spawnRotation);

    if (!msg->IsRead()) {
        ConsoleWrite("Bad SMSG_NEW_WORLD\n", DEFAULT_COLOR);
        msg->Reset();
        return 1;
    }

    MapRec* map = g_mapDB.GetRecord(s_zoneID);

    if (!map) {
        ConsoleWrite("Bad SMSG_NEW_WORLD zoneID\n", DEFAULT_COLOR);
        return 0;
    }

    s_directory = map->m_Directory;
    EventSetTimer(0, LoadNewWorld, reinterpret_cast<void*>(1));

    return 1;
}

static int32_t Packet_SMSG_LOGIN_VERIFY_WORLD(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t zoneID;
    C3Vector position = { 0.0f, 0.0f, 0.0f };
    float rotation;

    msg->Get(zoneID);
    msg->Get(position.x);
    msg->Get(position.y);
    msg->Get(position.z);
    msg->Get(rotation);

    if (zoneID == ClntObjMgrGetMapID()) {
        return 1;
    }

    s_spawnRotation = rotation;
    s_spawnPosition = position;
    s_zoneID = zoneID;

    MapRec* map = g_mapDB.GetRecord(zoneID);

    if (!map) {
        ConsoleWrite("Bad SMSG_NEW_WORLD zoneID\n", DEFAULT_COLOR);
        return 0;
    }

    s_directory = map->m_Directory;
    LoadNewWorld(nullptr, nullptr);

    return 1;
}

static void InitializeClient() {
    EventRegister(EVENT_ID_UPDATE, EnableCallback);
    SysMsgInitialize();
    WowSysMessageOutput::Initialize();
    ClientRegisterConsoleCommands();
    ClientDBInitialize();
    LoadingScreenInitialize();
    FrameScript_Initialize(0);
    SI2::Init(0);
#ifdef WOWDECOMP_DEBUG_FEATURES
    SndDebugInitialize();
#endif
    ObjectEffectSystem_Initialize();
    FrameXML_RegisterDefault();
    GlueScriptEventsInitialize();
    ScriptEventsInitialize();
    SpecialUnitEffectsInitialize();
    CCharacterComponent::Initialize();
    ClientServices::Initialize();
    ClientServices::SetMessageHandler(SMSG_TUTORIAL_FLAGS, CGTutorial::OnTutorialFlags, nullptr);

    VoiceChat::Initialize();

    DBCache_RegisterHandlers();
    DBCache_Initialize();
    CWorldParam::Initialize();
    CWorld::Initialize();
    ShadowInit();
    GxuLightInitialize();
    GxuLightSetGridSize(16.665f);
    InputControlInitialize();
    CGlueMgr::Initialize();

    if (GetConsoleMessage()) {
        CGlueMgr::AddChangedOptionWarning(GetConsoleMessage());
        SetConsoleMessage(nullptr);
    }

    if (SFile::IsTrial()) {
        StartDataPreloadThread();
    }

    if (s_expansionLevel == EXPANSION_BURNING_CRUSADE) {
        if (s_cvExpansionMovie->m_intValue == 1) {
            s_cvExpansionMovie->Set("0", true, false, false, true);
            s_cvMovie->Set("0", true, false, false, true);
            CGlueMgr::SetScreen("movie");
        } else {
            CGlueMgr::SetScreen("login");
        }
    } else if (s_cvMovie->m_intValue == 1) {
        s_cvMovie->Set("0", true, false, false, true);
        CGlueMgr::SetScreen("movie");
    } else {
        CGlueMgr::SetScreen("login");
    }

    CGlueMgr::m_pendingTimerAlert = s_timeTestError;
    SpellVisualsInitialize();
    EventRegister(EVENT_ID_POLL, PollNet);
}

static int32_t InitializeEngineCallback(const void* data, void* param) {
    STORM_ASSERT(EventIsContextInteractive());

    BaseInitializeContext();
    HeapUsageInitialize();
    AsyncFileReadRegisterCVars();
    TextureInitialize();
    ModelBlobLoad("world\\model.blob");

    if (SFile::IsStreamingMode()) {
        TextureLoadBlob("world\\liquid.tex");
    }

    ScrnInitialize(0);
    ConsoleScreenInitialize(nullptr);

    s_cvTextureFilteringMode = CVar::Register("textureFilteringMode", "Texture filtering mode", CVAR_FLAGS::CVAR_ARCHIVE, "1", CWorldParam::TextureFilteringCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    s_cvarUIFaster = CVar::Register("UIFaster", "UI acceleration option", CVAR_FLAGS::CVAR_NONE, "3", UIFasterCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    s_cvTextureCacheSize = CVar::Register("textureCacheSize", "Texture cache size in bytes", CVAR_FLAGS::CVAR_ARCHIVE, "32", TextureCacheSizeCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    TextureSetCacheSize(s_cvTextureCacheSize->m_intValue << 20);

    uint32_t m2Flags = GetM2CvarFlags();
    AddConsoleDeviceDefaultCallback(SetDefaults);

    if (ConsoleDeviceHardwareChanged()) {
        for (uint32_t page = OPTION_PAGE_0; page < NUM_OPTION_PAGES; page++) {
            SetDefaults(static_cast<OPTION_PAGE>(page));
        }
    }

    M2Initialize(m2Flags, 0);

    int32_t mode = s_cvTextureFilteringMode->m_intValue;
    TextureSetFilterMode(s_textureFilterModes[mode]);
    TextureSetMaxAnisotropy(s_textureMaxAnisotropy[mode]);

    InitializeClient();

    return 1;
}

static bool OpenArchiveWithRetry(const char* name, int32_t priority, uint32_t slot, const char* locale) {
    for (int32_t directory = 0; directory < 3; directory++) {
        char path[260];

        if (!BuildDataFileName(directory, path, sizeof(path), name, locale)) {
            continue;
        }

        if (SFile::OpenArchive(path, priority, System_SFile::ARCHIVE_FLAG_CONVERT_LEGACY_TABLES | System_SFile::ARCHIVE_FLAG_INITIALIZE_TABLES_ON_OPEN, &s_archiveHandles[slot])) {
            return true;
        }

        s_archiveHandles[slot] = nullptr;

        switch (SErrGetLastError()) {
            case STORM_ERROR_ACCESS_DENIED:
            case STORM_ERROR_HANDLE_EOF:
            case STORM_ERROR_DRIVE_LOCKED:
            case STORM_ERROR_NEGATIVE_SEEK:
            case STORM_ERROR_NOT_ARCHIVE:
            case STORM_ERROR_FILE_CORRUPTED:
                return false;
        }
    }

    return false;
}

static void CloseAllArchives() {
#line 1174
    for (uint32_t i = s_archiveHandles.Count(); i; i--) {
        if (s_archiveHandles[i - 1]) {
            SFile::CloseArchive(s_archiveHandles[i - 1]);
        }
    }
}

static void LogZoneInfo(CGObject_C* object, char* buffer, uint32_t size) {
    C3Vector position = object->GetPosition();
    SStrPack(buffer, "Local Zone: ", size);

    uint32_t areaId = 0;
    CMap::QueryAreaId(object->m_worldObject, areaId);

    char name[260];
    AreaListGetName(areaId, name, sizeof(name), 1);
    SStrPack(buffer, name, size);
    SStrPack(buffer, "\r\n", size);
}

int32_t STORMAPI WowLogHeader(char* buffer, uint32_t bufferchars) {
    SStrPrintf(buffer, bufferchars, "WoWBuild: %d\r\n", GAME_BUILD);

    if (ClntObjMgrIsValid(0)) {
        CGObject_C* player = ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__);

        if (player && SMemIsValidPointer(player, sizeof(CGPlayer_C), 0)) {
            LogRealmInfo(buffer, bufferchars);
            LogZoneInfo(player, buffer, bufferchars);
            LogObjectInfo(player, "Local Player", buffer, bufferchars);

            CGObject_C* object = ClntObjMgrObjectPtr(static_cast<CGPlayer_C*>(player)->m_combat.m_attacking, TYPE_OBJECT, __FILE__, __LINE__);

            if (object) {
                LogObjectInfo(object, "Attacking Target", buffer, bufferchars);
            }

            object = ClntObjMgrObjectPtr(CGGameUI::m_currentObjectTrack, TYPE_OBJECT, __FILE__, __LINE__);

            if (object) {
                LogObjectInfo(object, "Current Object Track", buffer, bufferchars);
            }

            object = ClntObjMgrObjectPtr(CGGameUI::m_interactTarget, TYPE_OBJECT, __FILE__, __LINE__);

            if (object) {
                LogObjectInfo(object, "Interact Target", buffer, bufferchars);
            }

            object = ClntObjMgrObjectPtr(CGGameUI::m_lockedTarget, TYPE_OBJECT, __FILE__, __LINE__);

            if (object) {
                LogObjectInfo(object, "Locked Target", buffer, bufferchars);
            }

            object = ClntObjMgrObjectPtr(CGGameUI::m_lastEnemyTarget, TYPE_OBJECT, __FILE__, __LINE__);

            if (object) {
                LogObjectInfo(object, "Last Enemy Target", buffer, bufferchars);
            }

            object = ClntObjMgrObjectPtr(CGGameUI::GetCursorItem(), TYPE_ITEM, __FILE__, __LINE__);

            if (object) {
                LogObjectInfo(object, "Cursor Item", buffer, bufferchars);
            }

            char line[1024];
            line[0] = '\0';

            SStrPrintf(line, sizeof(line), "Total lua memory: %dKB\n", FrameScript_GetTotalMemoryUsed());
            SStrPack(buffer, line, bufferchars);

            SStrPrintf(line, sizeof(line), "Current Addon: %s\n", lua_tainted);
            SStrPack(buffer, line, bufferchars);

            char function[1024];
            FrameScript_GetCurrentFunction(FrameScript_GetContext(), function, sizeof(function));
            SStrPrintf(line, sizeof(line), "Current Addon function: %s\n", function);
            SStrPack(buffer, line, bufferchars);

            SStrPrintf(line, sizeof(line), "Current Addon object: %s\n", FrameScript_GetCurrentObject(FrameScript_GetContext(), 2));
            SStrPack(buffer, line, bufferchars);

            if (GetNumAddOns()) {
                SStrPack(buffer, "Add Ons: ", bufferchars);

                for (uint32_t i = 0; i < GetNumAddOns(); i++) {
                    const char* name = GetAddOnByIndex(i);

                    if (IsAddOnLoading(name)) {
                        SStrPack(buffer, name, bufferchars);
                        SStrPack(buffer, " ", bufferchars);
                    }
                }

                SStrPack(buffer, "\r\n", bufferchars);
            }
        }
    }

    SStrPack(buffer, "Settings: \r\n", bufferchars);
    CVar::LogAll(buffer, bufferchars, 0, CVAR_FLAGS::CVAR_HIDDEN);
    GxLogCrashInfo(buffer, bufferchars);

    return 1;
}

void ClientInitializeGame(uint32_t mapId, C3Vector position) {
    if (SFile::IsTrial()) {
        SetClientInitialized(0);
    }

    g_theGxDevicePtr->MasterEnableSet(GxMasterEnable_Fog, Gx_Enable);

    if (World::s_weather) {
        World::s_weather->Reset();
    }

    SI2::SetWeatherKitID(-1);

    const REALM_INFO* realm = ClientServices::GetSelectedRealm();
    STORM_ASSERT(realm);

    for (uint32_t i = 0; i < g_cfg_ConfigsDB.GetNumRecords(); i++) {
        Cfg_ConfigsRec* config = g_cfg_ConfigsDB.GetRecordByIndex(i);

        if (config->m_realmType == realm->type) {
            s_isPvPRealm = config->m_playerKillingAllowed != 0;
            break;
        }
    }

    AccountDataInitialize(false);
    ClntObjMgrInitializeShared();
    ClntObjMgrInitializeStd(mapId);
    Ecs::WorldEnter(mapId);
    CGUnit_C::ClientInitialize();
    SI2::InitZoneSoundsHandler();
    SI2::InitZoneIntros();
    LootInitialize();
    CGGameUI::InitializeGame();
    CGWorldFrame::GetActiveCamera()->m_position = position;
    WorldTextInitialize();
    PlayerNameInitialize();
    WeaponTrailsInitialize();
    CGObject_C::Initialize();
    SpellTableInitialize();
    CGUnit_C::Initialize();
    CGGameObject_C::Initialize();
    PlayerClientInitialize();
    CGPlayer_C::Initialize();
    CGItem_C::Initialize();
    CGContainer_C::Initialize();
    CGCorpse_C::Initialize();
    CGDynamicObject_C::Initialize();
    FriendList::Initialize();
    SmartScreenRectClearAllGrids();
    Trade_C_Initialize();
    MovementInit();
    EventRegister(EVENT_ID_IDLE, ClientIdle);
    ClientInitializeGameTime();

    CommandManager* manager = StaticSingleton<CommandManager>::Instance();
    manager->m_rc = ClientServices::Connection();
    GameClientCommands* commands = new (__FILE__, __LINE__) GameClientCommands;
    manager = StaticSingleton<CommandManager>::Instance();
    manager->AddContainer(commands);
    commands->Install();

    ClientServices::SetMessageHandler(SMSG_NOTIFICATION, Packet_SMSG_NOTIFICATION, nullptr);
    ClientServices::SetMessageHandler(SMSG_PLAYED_TIME, Packet_SMSG_PLAYED_TIME, nullptr);
    ClientServices::SetMessageHandler(SMSG_NEW_WORLD, Packet_SMSG_NEW_WORLD, nullptr);
    ClientServices::SetMessageHandler(SMSG_TRANSFER_PENDING, Packet_SMSG_TRANSFER_PENDING, nullptr);
    ClientServices::SetMessageHandler(SMSG_TRANSFER_ABORTED, Packet_SMSG_TRANSFER_ABORTED, nullptr);
    ClientServices::SetMessageHandler(SMSG_LOGIN_VERIFY_WORLD, Packet_SMSG_LOGIN_VERIFY_WORLD, nullptr);
    ClientServices::SetMessageHandler(SMSG_KICK_REASON, CGlueMgr::OnKickReasonMsg, nullptr);

    MapRec* map = g_mapDB.GetRecord(mapId);

    if (!map) {
        DebugLog("Bad zone ID %i", mapId);
    }

    AsyncFileReadIngameProgressCallback(nullptr, nullptr);
    AsyncFileReadSetProgressCallback(LoadingScreenAsyncCallback, nullptr);
    World::SetLoadProgressCallback(LoadingScreenWorldCallback, nullptr);

    if (SFile::IsTrial()) {
        SetClientInitialized(1);
    }

    CWorld::LoadMap(map->m_Directory, &position, mapId, 1);
    AsyncFileReadSetProgressCallback(nullptr, nullptr);
    World::SetLoadProgressCallback(nullptr, nullptr);

    s_botCheckStartTime = OsGetAsyncTimeMs();
    s_botCheckDelay = 1200;
    s_botCheckEnabled = 1;
    BattlenetUI_EnterRealm();
    s_gameInitialized = 1;
}

static void OpenArchives() {
    int32_t availability = CheckDataFilesExist() + 1;

    for (uint32_t i = 0; i < sizeof(s_archives) / sizeof(s_archives[0]); i++) {
        s_archives[i].m_opened = false;
    }

    const char* locale = (availability & 2) ? CVar::Lookup("locale")->m_stringValue.m_str : "----";

    PatchFiles patches(locale, false);

    int32_t priority = 64;
    uint32_t slot = 0;

    // A slot for each patch and for each view it opens on an alternate archive, then one for each archive of the table,
    // and one more for those opened again in streaming mode. The stock client has 64 slots and writes past them with
    // more patches than they hold.
    uint32_t alternates = 0;

    for (uint32_t i = 0; i < sizeof(s_archives) / sizeof(s_archives[0]); i++) {
        if (s_archives[i].m_type == ARCHIVE_ALTERNATE) {
            alternates++;
        }
    }

    uint32_t slots = patches.m_files.Count() * (1 + alternates) + alternates + 2 * NUM_ARCHIVES;
    s_archiveHandles.SetCount(slots > 64 ? slots : 64);

    for (uint32_t i = patches.m_files.Count(); i; i--) {
        if (SFile::OpenArchive(patches.m_files[i - 1], priority, System_SFile::ARCHIVE_FLAG_CONVERT_LEGACY_TABLES | System_SFile::ARCHIVE_FLAG_INITIALIZE_TABLES_ON_OPEN, &s_archiveHandles[slot])) {
            if (SStrStrI(patches.m_files[i - 1], "Start.MPQ")) {
                s_startArchivePriority = priority;
            }

            slot++;
            priority++;
        }
    }

    uint32_t patchCount = slot;

    for (uint32_t i = 0; i < sizeof(s_archives) / sizeof(s_archives[0]); i++) {
        if (s_archives[i].m_type == ARCHIVE_ALTERNATE && OpenArchiveWithRetry(s_archives[i].m_name, priority, slot, locale)) {
            slot++;
            s_archives[i].m_opened = true;
            priority++;
        }
    }

    for (uint32_t patch = 0; patch < patchCount; patch++) {
        SArchive* patchArchive = s_archiveHandles[patch];

        for (uint32_t i = 0; i < sizeof(s_archives) / sizeof(s_archives[0]); i++) {
            if (s_archives[i].m_type != ARCHIVE_ALTERNATE) {
                continue;
            }

            if (!s_archives[i].m_opened && SStrCmpI(locale, "zhCN", STORM_MAX_STR) && SStrCmpI(locale, "enCN", STORM_MAX_STR) && SStrCmpI(locale, "zhTW", STORM_MAX_STR) && SStrCmpI(locale, "enTW", STORM_MAX_STR)) {
                continue;
            }

            char path[256];
            SStrCopy(path, s_archives[i].m_name, sizeof(path));
            path[SStrLen(path) - 4] = '\0';

            if (SFile::OpenPathAsArchive(patchArchive, path, priority, 0, &s_archiveHandles[slot])) {
                slot++;
                priority++;
            }
        }
    }

    s_numPatchArchives = slot;
    int32_t basePriority = 63;
    s_firstBaseArchive = slot;

    for (uint32_t i = 0; i < sizeof(s_archives) / sizeof(s_archives[0]); i++) {
        s_archiveHandles[slot] = nullptr;

        if (s_archives[i].m_type == ARCHIVE_ALTERNATE || s_archives[i].m_type == ARCHIVE_STREAMING) {
            slot++;
            continue;
        }

        bool optional = s_archives[i].m_type == ARCHIVE_OPTIONAL;
        bool available = (availability & s_archives[i].m_availabilityMask) != 0;
        bool allowed = !SFile::IsTrial() || s_archives[i].m_type != ARCHIVE_OPTIONAL;

        if (allowed && available) {
            if (!OpenArchiveWithRetry(s_archives[i].m_name, basePriority, slot, locale) && !optional) {
                char path[260];
                SStrPrintf(path, sizeof(path), "%s%s", s_dataDirectories[0], s_archives[i].m_name);

                for (char* token = SStrStr(path, "****"); token; token = SStrStr(path, "****")) {
                    memcpy(token, locale, 4);
                }

                const char* details = SFile::GetErrorDetails();
                char errorText[256];
                SErrGetErrorStr(SErrGetLastError(), errorText, sizeof(errorText));

                if (s_streamingDiag & 1) {
                    SErrDisplayAppFatal("Failed to read data from the network. Please check your Internet connection and try again.\n\nDebug Details:\n\n%s%sStorm Error Msg:%s", details, s_streamingError, errorText);
                }

                char message[256];
                SStrPrintf(message, sizeof(message), "Failed to open archive %s.", s_archives[i].m_name);

                char title[256];
                SStrCopy(title, "Missing or corrupted data", STORM_MAX_STR);
                OsGuiMessageBox(OsGuiGetWindow(OSGUI_WINDOW_TYPE_FRONT), OSGUI_MESSAGE_STYLE_OK, message, title);
                StormExit(SErrGetLastError());
            }
        }

        slot++;
        basePriority--;
        s_archives[i].m_opened = true;
    }

    if (SFile::IsTrial()) {
        basePriority = 64;
    }

    if (SFile::IsStreamingMode()) {
        for (uint32_t i = 0; i < sizeof(s_archives) / sizeof(s_archives[0]); i++) {
            if (s_archives[i].m_type == ARCHIVE_STREAMING && OpenArchiveWithRetry(s_archives[i].m_name, basePriority, slot, locale)) {
                s_archives[i].m_opened = true;
                slot++;
            }
        }
    }

    s_archiveHandles.SetCount(slot);

    if (s_archiveHandles[s_firstBaseArchive + ARCHIVE_INDEX_LICHKING]) {
        s_expansionLevel = EXPANSION_LICH_KING;
    } else {
        s_expansionLevel = s_archiveHandles[s_firstBaseArchive + ARCHIVE_INDEX_EXPANSION] ? EXPANSION_BURNING_CRUSADE : EXPANSION_CLASSIC;
    }

    void* profile = ProfileCreate();

    if (ProfileReadFile(profile, "Wow.ini")) {
        ProfileGetValue(profile, "WoW Config", "Region", &s_region, 0);

        char language[16];
        char country[16];

        if (ProfileGetValue(profile, "WoW Config", "Language", language, sizeof(language), 0) && ProfileGetValue(profile, "WoW Config", "Country", country, sizeof(country), 0)) {
            SStrPrintf(s_iniLocale, sizeof(s_iniLocale), "%s%s", language, country);

            uint32_t code = 0;

            for (uint32_t i = 0; i < 4 && s_iniLocale[i]; i++) {
                code = (code << 8) + s_iniLocale[i];
            }

            SFile::s_locale = code;
            bool isGB = SStrCmpI("enGB", s_iniLocale, STORM_MAX_STR) == 0;

            for (int32_t i = 0; i < NUM_LOCALES; i++) {
                if (!SStrCmpI(s_iniLocale, s_iniLocaleNames[i], STORM_MAX_STR) || (isGB && !SStrCmpI("enUS", s_iniLocaleNames[i], STORM_MAX_STR))) {
                    s_locale = static_cast<WOW_LOCALE>(i);

                    switch (s_locale) {
                        case LOCALE_ko_KR:
                        case LOCALE_fr_FR:
                        case LOCALE_zh_CN:
                        case LOCALE_zh_TW:
                            FrameScript_SetPluralRule(PLURAL_RULE_1);
                            break;

                        case LOCALE_ru_RU:
                            FrameScript_SetPluralRule(PLURAL_RULE_2);
                            break;

                        default:
                            FrameScript_SetPluralRule(PLURAL_RULE_0);
                            break;
                    }

                    if (availability & 1) {
                        CVar::Lookup("locale")->Set(s_iniLocale, true, false, false, true);
                        locale = s_iniLocale;
                    }

                    break;
                }
            }
        }
    }

    ProfileClose(profile);
    ClientServices::InitLoginServerCVars(1, locale);
}

int32_t ForEveryRunOnceWTF::AppendFileName(OS_FILE_DATA& data, void* param) {
    TSGrowableArray<char*>* files = static_cast<TSGrowableArray<char*>*>(param);
    char** slot = files->New();
    *slot = SStrDupA(data.fileName, __FILE__, __LINE__);

    return 0;
}

void ClientDestroyGame(int32_t charSelect, int32_t resumeGlue, int32_t loginError) {
    if (!s_gameInitialized) {
        return;
    }

    Ecs::WorldLeave();

    s_botCheckEnabled = 0;
    EventUnregister(EVENT_ID_IDLE, ClientIdle);
    ClientServices::ClearMessageHandler(SMSG_NOTIFICATION);
    ClientServices::ClearMessageHandler(SMSG_PLAYED_TIME);
    ClientServices::ClearMessageHandler(SMSG_NEW_WORLD);
    ClientServices::ClearMessageHandler(SMSG_TRANSFER_PENDING);
    ClientServices::ClearMessageHandler(SMSG_TRANSFER_ABORTED);
    ClientServices::ClearMessageHandler(SMSG_CHANNEL_NOTIFY);
    ClientServices::ClearMessageHandler(SMSG_CHANNEL_LIST);
    ClientServices::ClearMessageHandler(SMSG_LOGIN_VERIFY_WORLD);
    ClientServices::ClearMessageHandler(SMSG_KICK_REASON);

    if (StaticSingleton<CommandManager>::m_instance) {
        delete StaticSingleton<CommandManager>::m_instance;
        StaticSingleton<CommandManager>::m_instance = nullptr;
    }

    Trade_C_Destroy();
    FriendList::Destroy();
    AreaListShutdown();
    CGItem_C::Shutdown();
    CGPlayer_C::Shutdown();
    PlayerClientShutdown();
    LootDestroy();
    SpellTableDestroy();
    CGUnit_C::Shutdown();
    CGGameObject_C::Shutdown();
    CGObject_C::Shutdown();
    MovementDestroy();
    LootRollShutdown();
    EventUnregister(EVENT_ID_IDLE, MovementIdleMoveUnits);
    Spell_C_StopTargeting();
    ClntObjMgrDestroy();
    CGUnit_C::PostShutdown();
    SpellVisualsClear();
    CEffect::Destroy();
    CGWorldFrame::SetScreenEffect(SCREEN_EFFECT_ID_NONE);

    if (CGWorldFrame::GetActive()) {
        CGWorldFrame::GetActive()->UnitClear();
    }

    World::UnloadMap();
    WeaponTrailsShutdown();
    PlayerNameShutdown();
    WorldTextShutdown();
    CGGameUI::ShutdownGame();
    ClientDestroyGameTime();
    SI2::ShutdownZoneSoundsHandler();
    SI2::StopAllSounds();
    SI2::FreeZoneIntros();
    SI2::ClearSuppressorSounds();
    ClntObjMgrDestroyShared();
    AccountDataDestroy(false);
    s_gameInitialized = 0;
    LoadingScreenDisable();

    if (s_clientTaxiBenchEnabled) {
        s_clientTaxiBenchEnabled = 0;
        s_clientTaxiBenchIsOnTaxi = 0;
    }

    BattlenetUI_LeaveRealm();

    if (resumeGlue) {
        CGlueMgr::Resume();

        if (loginError) {
            CGlueMgr::m_idleState = IDLE_WORLD_LOGIN;
        }

        CGlueMgr::SetScreen(charSelect ? "charselect" : "login");
    }
}

static int32_t DestroyEngineCallback(const void* data, void* param) {
    STORM_ASSERT(EventIsContextInteractive());

    // Port: the last moment at which the script system, the graphics device and the archives are all there.
    Ecs::ExtensionHostStage(EXT_HOST_STAGE_CLOSING);
    RemoveConsoleDeviceDefaultCallback(SetDefaults);

    {
        ClientDestroyGame(0, 0, 0);
        WowClientDestroy();
        ClientServices::ClearMessageHandler(SMSG_TUTORIAL_FLAGS);
        ClientServices::Destroy();
    }

    ShadowDestroy();
    CWorld::Destroy();
    ConsoleScreenDestroy();
    ScrnDestroy();
    M2Destroy();
    ModelBlobDestroy();
    TextureDestroy();
    AsyncFileReadDestroy();
    GxuLightShutdown();
    HeapUsageDestroy();
    ObjectAllocDestroy();
    BaseDestroyContext();

    return 1;
}

void ForEveryRunOnceWTF::Execute(int32_t (*callback)(const char*)) {
    char basePath[260];
    SFile::GetBasePath(basePath, sizeof(basePath));

    char dir[260];
    SStrPrintf(dir, sizeof(dir), "%sWTF\\", basePath);
    OsFileList(dir, "RunOnce*.wtf", ForEveryRunOnceWTF::AppendFileName, &this->m_files, 1);

    uint32_t count = this->m_files.Count();
    qsort(this->m_files.Ptr(), count, sizeof(char*), ForEveryRunOnceWTF::FileNameCompare);

    for (int32_t i = 0; i < static_cast<int32_t>(count); i++) {
        callback(this->m_files[i]);
        SMemFree(this->m_files[i], __FILE__, __LINE__, 0);
    }
}

bool InitializeGlobal() {
    SCmdRegisterArgList(s_wowArgList, sizeof(s_wowArgList) / sizeof(s_wowArgList[0]));
    CmdLineProcess();
    LoadMFIL("WoW.mfil");

    if (s_unk_B2FA10 != 2) {
        SetInstallPath();
    }

    bool firstRun = false;

    if (SFile::IsTrial()) {
        firstRun = !OsDirectoryExists("WTF/Account");
    }

    ClientServices::LoadCDKey();
    ConsoleInitializeClientCommand();
    CVar::Initialize("Config.wtf");
    CVar::ArchiveCodeRegisteredOnly();

    {
        ForEveryRunOnceWTF runOnce;
        runOnce.Execute(static_cast<int32_t (*)(const char*)>(CVar::Load));
    }

    CVar::Register("dbCompress", "Database compression", CVAR_FLAGS::CVAR_NONE, "-1", nullptr, CATEGORY_DEFAULT, false, nullptr, false);
    CVar* locale = CVar::Register("locale", "Set the game locale", CVAR_FLAGS::CVAR_NONE, "****", LocaleCallback, CATEGORY_DEFAULT, false, nullptr, false);

    if (!SStrCmp(locale->m_stringValue.m_str, "****", STORM_MAX_STR)) {
        locale->Set("enUS", true, false, false, true);
    }

    CVar::Register("useEnglishAudio", "override the locale and use English audio", CVAR_FLAGS::CVAR_NONE, "0", nullptr, CATEGORY_DEFAULT, false, nullptr, false);

    if (SFile::IsTrial()) {
        StartupReport(firstRun);
    }

    char localeName[5];
    SStrCopy(localeName, locale->m_stringValue.m_str, sizeof(localeName));
    CheckAvailableLocales(localeName);
    locale->Set(localeName, true, false, false, true);

    char dataPath[260];
    SStrPrintf(dataPath, sizeof(dataPath), "%s%s", s_dataDirectories[0], locale->m_stringValue.m_str);
    SFile::SetDataPathAlternate(dataPath);
    SFile::RebuildHash();
    // Port: the extension host may still decide what is mounted.
    Ecs::ExtensionHostStage(EXT_HOST_STAGE_ARCHIVES);
    OpenArchives();
#line 1760

    CVar* affinity = CVar::Register("processAffinityMask", "Sets which core(s) WoW may execute on - changes require restart to take effect", CVAR_FLAGS::CVAR_LATCH, "0", ProcessAffinityMaskCallback, CATEGORY_DEBUG, false, nullptr, false);
    CVar* videoOptionsVersion = CVar::Lookup("videoOptionsVersion");

    if (!videoOptionsVersion || videoOptionsVersion->m_intValue < 3) {
        char value[8];
        SStrPrintf(value, sizeof(value), "%u", 0);
        affinity->Set(value, true, false, false, true);
        affinity->Update();
    }

    // Read from the text: the number kept beside it has 32 bits, and a mask has one bit for each of up to 64 processors.
    const char* maskText = affinity->m_stringValue.m_str;
    const uint64_t mask = maskText ? std::strtoull(maskText, nullptr, 10) : 0;

    if (mask) {
        SSetCurrentProcessAffinityMask(mask);
        // The pools are sized from the processors the process has from now on.
        Processor::RefreshLayout();
    }

    const CVar* maxWorkers = CVar::Register("maxWorkers", "Most threads the client starts to share the work of a frame, 0 to follow the processor - changes require restart to take effect", CVAR_FLAGS::CVAR_ARCHIVE, "0", nullptr, CATEGORY_DEBUG, false, nullptr, false);

    if (maxWorkers->m_intValue > 0) {
        Processor::SetWorkerLimit(maxWorkers->m_intValue);
    }

    BaseInitializeGlobal();
    EventInitialize(1, 0);

    CVar* timingTestError = CVar::Register("timingTestError", "Error reported by the timing validation system", CVAR_FLAGS::CVAR_LATCH_READ_ONLY, "0", nullptr, CATEGORY_DEFAULT, false, nullptr, false);
    CVar* timingMethod = CVar::Register("timingMethod", "Desired method for game timing", CVAR_FLAGS::CVAR_LATCH, "0", TimingMethodCallback, CATEGORY_DEFAULT, false, timingTestError, false);
    OsTimeStartup(static_cast<OsTimeManager::TimingMethod>(timingMethod->m_intValue));
    ConsoleCommandRegister("timingInfo", CCommand_TimingInfo, CATEGORY_DEBUG, nullptr);

    s_timeTestError = OsTimeGetTestError();

    if (s_timeTestError != static_cast<uint32_t>(timingTestError->m_intValue)) {
        char buffer[16];
        sprintf(buffer, "%d", s_timeTestError);
        timingTestError->SetReadOnly(false);
        timingTestError->Set(buffer, true, false, false, true);
        timingTestError->Update();
        timingTestError->SetReadOnly(true);
        ConsolePrintf("Timing test error: %d", timingTestError);
    }

    g_startup_StringsDB.Load(__FILE__, __LINE__);

    // Port: archives and settings are read; the graphics device is made just below.
    Ecs::ExtensionHostStage(EXT_HOST_STAGE_ENGINE);
    ConsoleDeviceInitialize(CLIENT_NAME, true, true);

    OsIMEInitialize();
    g_rndSeed.SetSeed(OsGetAsyncTimeMs());
    g_clientEventContext = EventCreateContextEx(1, InitializeEngineCallback, DestroyEngineCallback, 0, 0);

    return true;
}

void BeginCloseGame() {
    SMemSetDebugFlags(0, 8);
    OsIMEDestroy();
    OsTimeShutdown();
    EventDestroy();
    ConsoleDeviceDestroy();

    {
        ForEveryRunOnceWTF runOnce;
        runOnce.Execute(CVar::Delete);
    }

    CVar::Destroy();
    ConsoleCommandDestroy();
    BaseDestroyGlobal();
    CloseAllArchives();
    ShutdownStreamingIfTrial();
    StopStreaming();

    if (s_closeErrorStringId) {
        Startup_StringsRec* title = g_startup_StringsDB.GetRecord(MSG_TITLE_WOW);
        Startup_StringsRec* message = g_startup_StringsDB.GetRecord(s_closeErrorStringId);
        OsGuiMessageBox(nullptr, OSGUI_MESSAGE_STYLE_OK, message ? message->m_message : "Unknown Error", title ? title->m_message : "World of Warcraft");
    }
}

int32_t CommonMain() {
    StormInitialize();
    SErrCatchUnhandledExceptions();
    // Port: the world of entities, before anything that may want a table of it. It needs the allocator only.
    EcsClientInitialize();
    CreateNamedEventA("Blizzard Entertainment World of Warcraft", 0);

    int32_t option = 1;
    StormSetOption(10, &option, sizeof(option));
    option = 1;
    StormSetOption(11, &option, sizeof(option));

    OsSystemEnableCpuLog();
    SetPaths();
    // Port: the optional DLL that loads the extensions, once the current folder is the client's, where its log goes.
    // The tables it may ask for by name are published first.
    ExtensionTables::Publish();
    Ecs::ExtensionHostLoad();

    uint32_t sendErrorLogs = 1;

    if (!SRegLoadValue("World of Warcraft\\Client", "SendErrorLogs", 0, &sendErrorLogs)) {
        sendErrorLogs = 1;
        SRegSaveValue("World of Warcraft\\Client", "SendErrorLogs", 0, 1);
    }

    SErrSetLogTitleString("World of WarCraft (build " GAME_BUILD_STRING ")");
    SErrSetLogCallback(WowLogHeader);

    if (sendErrorLogs) {
        SErrRegisterHandler(SendErrorLog);
    }

    if (InitializeGlobal()) {
        EventDoMessageLoop();
        BeginCloseGame();
    }

    Ecs::ExtensionHostStop();
    Ecs::Shutdown();
    StormDestroy();

    if (SFile::IsTrial()) {
        ShutdownOggDecompression();
    }

    Blizzard::Time::GetElapsedSinceStart(false);

    if (SFile::IsTrial()) {
        StartupReportSendTelemetry(false, false);
    }

    return 0;
}

void ListInterfaceArchive(const char* prefix, int32_t (*callback)(const char* fileName, void* param), void* param) {
    if (s_archiveHandles.m_data[s_firstBaseArchive + ARCHIVE_INDEX_INTERFACE]) {
        ListArchives(prefix, ARCHIVE_INDEX_INTERFACE, callback, param);
    } else {
        ListArchives(prefix, ARCHIVE_INDEX_LOCALE, callback, param);
    }
}

int32_t Packet_SMSG_TRANSFER_PENDING(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t transportEntry = 0;
    uint32_t mapID = 0;
    msg->Get(mapID);
    int32_t transportMap = -1;

    if (!msg->IsRead()) {
        uint32_t value = 0;
        msg->Get(value);
        transportEntry = value;
        value = 0;
        msg->Get(value);
        transportMap = value;
    }

    CGGameUI::ClearClientControls();
    ConsolePrintf("World transfer pending...");

    if (!transportEntry || transportMap == -1) {
        LoadingScreenEnable(mapID, true);
        return 1;
    }

    LoadingScreenEnableShip(transportEntry, transportMap, mapID);
    return 1;
}

int32_t Packet_SMSG_TRANSFER_ABORTED(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    uint32_t mapID;
    uint8_t reason;
    msg->Get(mapID);
    msg->Get(reason);
    MapRec* map = g_mapDB.GetRecord(mapID);

    if (map) {
        const char* text = nullptr;
        char token[64];

        switch (reason) {
            case TRANSFER_ABORT_REASON::TRANSFER_ABORT_ERROR:
                text = FrameScript_GetText("TRANSFER_ABORT_ERROR", -1, GENDER_NOT_APPLICABLE);
                break;
            case TRANSFER_ABORT_REASON::TRANSFER_ABORT_MAX_PLAYERS:
                text = FrameScript_GetFormat("TRANSFER_ABORT_MAX_PLAYERS", -1, GENDER_NOT_APPLICABLE);
                break;
            case TRANSFER_ABORT_REASON::TRANSFER_ABORT_NOT_FOUND:
            case TRANSFER_ABORT_REASON::TRANSFER_ABORT_UNKNOWN_12:
            case TRANSFER_ABORT_REASON::TRANSFER_ABORT_UNKNOWN_13:
            case TRANSFER_ABORT_REASON::TRANSFER_ABORT_UNKNOWN_14:
                text = FrameScript_GetFormat("TRANSFER_ABORT_NOT_FOUND", -1, GENDER_NOT_APPLICABLE);
                break;
            case TRANSFER_ABORT_REASON::TRANSFER_ABORT_TOO_MANY_INSTANCES:
                text = FrameScript_GetFormat("TRANSFER_ABORT_TOO_MANY_INSTANCES", -1, GENDER_NOT_APPLICABLE);
                break;
            case TRANSFER_ABORT_REASON::TRANSFER_ABORT_ZONE_IN_COMBAT:
                text = FrameScript_GetFormat("TRANSFER_ABORT_ZONE_IN_COMBAT", -1, GENDER_NOT_APPLICABLE);
                break;
            case TRANSFER_ABORT_REASON::TRANSFER_ABORT_INSUFFICIENT_EXPANSION: {
                uint8_t expansion;
                msg->Get(expansion);
                SStrPrintf(token, sizeof(token), "TRANSFER_ABORT_INSUF_EXPAN_LVL%d", expansion);
                text = FrameScript_GetFormat(token, -1, GENDER_NOT_APPLICABLE);
                break;
            }
            case TRANSFER_ABORT_REASON::TRANSFER_ABORT_DIFFICULTY: {
                uint8_t difficulty;
                msg->Get(difficulty);
                MapDifficultyRec* entry = GetMapDifficultyEntryByMapIdAndDifficulty(map->m_ID, difficulty, nullptr);

                if (!entry || !(text = entry->m_message) || !*text) {
                    char difficultyToken[64];
                    SStrPrintf(difficultyToken, sizeof(difficultyToken), "TRANSFER_ABORT_DIFFICULTY%d", difficulty + 1);
                    text = FrameScript_GetFormat(difficultyToken, -1, GENDER_NOT_APPLICABLE);
                }

                break;
            }
            case TRANSFER_ABORT_REASON::TRANSFER_ABORT_UNIQUE_MESSAGE: {
                uint8_t message;
                msg->Get(message);
                char messageToken[64];
                SStrPrintf(messageToken, sizeof(messageToken), "TRANSFER_ABORT_UNIQUE_MESSAGE%d", message);
                text = FrameScript_GetFormat(messageToken, -1, GENDER_NOT_APPLICABLE);
                break;
            }
            case TRANSFER_ABORT_REASON::TRANSFER_ABORT_TOO_MANY_REALM_INSTANCES:
                text = FrameScript_GetFormat("TRANSFER_ABORT_TOO_MANY_REALM_INSTANCES", -1, GENDER_NOT_APPLICABLE);
                break;
            case TRANSFER_ABORT_REASON::TRANSFER_ABORT_NEED_GROUP:
                text = FrameScript_GetFormat("TRANSFER_ABORT_NEED_GROUP", -1, GENDER_NOT_APPLICABLE);
                break;
            case TRANSFER_ABORT_REASON::TRANSFER_ABORT_REALM_ONLY:
                text = FrameScript_GetFormat("TRANSFER_ABORT_REALM_ONLY", -1, GENDER_NOT_APPLICABLE);
                break;
            case TRANSFER_ABORT_REASON::TRANSFER_ABORT_MAP_NOT_ALLOWED:
                text = FrameScript_GetFormat("TRANSFER_ABORT_MAP_NOT_ALLOWED", -1, GENDER_NOT_APPLICABLE);
                break;
        }

        if (text && *text) {
            char buffer[1024];
            SStrPrintf(buffer, sizeof(buffer), text, map->m_MapName_lang);
            CGChat::AddChatMessage(buffer, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID{ 0 }, 0, WOWGUID{ 0 }, 0, false, nullptr);
        }
    }

    ConsolePrintf("World transfer aborted...");
    LoadingScreenDisable();
    return 1;
}

int32_t STORMAPI SendErrorLog(uint32_t errorcode, const char* description, const char* filename, int32_t linenumber, const char* errorstring) {
    char path[260];

    if (SErrGetLogLastPath(path, sizeof(path))) {
        char commandLine[520];
        SStrPrintf(commandLine, sizeof(commandLine), "%s %s", "WowError.exe", path);
        SCreateProcess("WowError.exe", commandLine, nullptr, nullptr);
    }

    return 1;
}

static void ClientBeginTaxiBenchmarkMode() {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (!player || !(player->m_player->playerFlags & PLAYER_FLAGS::PLAYER_FLAG_TAXI_BENCHMARK)) {
        return;
    }

    s_clientTaxiBenchEnabled = 1;
    s_clientTaxiBenchMinFPS = 99999.0;
    s_clientTaxiBenchIsOnTaxi = 1;
    s_clientTaxiBenchTotalFrames = 0;
    s_clientTaxiBenchMaxFPS = 0.0;
    s_clientTaxiBenchTotalTime = 0.0;
    s_clientTaxiBenchDelayTime = OsGetAsyncTimeMs() + 5000;
}

static void ClientEndTaxiBenchmarkMode(BOOL silent) {
    if (!s_clientTaxiBenchEnabled) {
        return;
    }

    s_clientTaxiBenchEnabled = 0;
    s_clientTaxiBenchIsOnTaxi = 0;

    if (silent || !s_clientTaxiBenchTotalFrames) {
        return;
    }

    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (!player || player->IsDeadOrGhost()) {
        return;
    }

    char text[3000];
    CGChat::AddChatMessage(FrameScript_GetText("BENCHMARK_TAXI_RESULTS", -1, GENDER_NOT_APPLICABLE), CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
    SStrPrintf(text, sizeof(text), FrameScript_GetFormat("BENCHMARK_TAXI_MIN_FPS", -1, GENDER_NOT_APPLICABLE), s_clientTaxiBenchMinFPS);
    CGChat::AddChatMessage(text, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
    SStrPrintf(text, sizeof(text), FrameScript_GetFormat("BENCHMARK_TAXI_MAX_FPS", -1, GENDER_NOT_APPLICABLE), s_clientTaxiBenchMaxFPS);
    CGChat::AddChatMessage(text, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
    SStrPrintf(text, sizeof(text), FrameScript_GetFormat("BENCHMARK_TAXI_AVERAGE_FPS", -1, GENDER_NOT_APPLICABLE), s_clientTaxiBenchTotalFrames / s_clientTaxiBenchTotalTime);
    CGChat::AddChatMessage(text, CHAT_MSG_SYSTEM, nullptr, 0, nullptr, nullptr, nullptr, WOWGUID(), 0, WOWGUID(), 0, false, nullptr);
}

void ClientUpdateTaxiBenchmarkMode() {
    CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(ClntObjMgrGetActivePlayer(), TYPE_PLAYER, __FILE__, __LINE__));

    if (!player) {
        return;
    }

    if (s_clientTaxiBenchIsOnTaxi) {
        if (!(player->m_unit->unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_ON_TAXI) || !(player->m_player->playerFlags & PLAYER_FLAGS::PLAYER_FLAG_TAXI_BENCHMARK)) {
            ClientEndTaxiBenchmarkMode(0);
        }
    } else if ((player->m_unit->unitFieldFlags & UNIT_FLAGS::UNIT_FLAG_ON_TAXI) && (player->m_player->playerFlags & PLAYER_FLAGS::PLAYER_FLAG_TAXI_BENCHMARK)) {
        ClientBeginTaxiBenchmarkMode();
    }

    if (!s_clientTaxiBenchEnabled) {
        return;
    }

    uint64_t now = OsGetAsyncTimeClocks();
    double elapsed = static_cast<double>(static_cast<int64_t>(now - s_clientTaxiTimestamp)) / static_cast<double>(OsGetAsyncClocksPerSecond());

    if (elapsed <= 0.0) {
        return;
    }

    s_clientTaxiTimestamp = now;

    if (static_cast<int32_t>(OsGetAsyncTimeMs() - s_clientTaxiBenchDelayTime) < 0) {
        return;
    }

    s_clientTaxiBenchTotalFrames++;
    double fps = 1.0 / elapsed;
    s_clientTaxiBenchTotalTime += elapsed;

    if (fps <= s_clientTaxiBenchMinFPS) {
        s_clientTaxiBenchMinFPS = fps;
    }

    if (fps >= s_clientTaxiBenchMaxFPS) {
        s_clientTaxiBenchMaxFPS = fps;
    }
}

void CheckAndSendBotDetected() {
    if (!s_botCheckEnabled) {
        return;
    }

    ClientConnection* connection = ClientServices::Connection();

    if (!s_gameInitialized || !connection) {
        return;
    }

    uint32_t now = OsGetAsyncTimeMs();

    if (now - s_botCheckStartTime < 1000) {
        return;
    }

    s_botCheckStartTime = now;

    if (--s_botCheckDelay > 0) {
        return;
    }

    s_botCheckEnabled = 0;

    uint8_t check1;
    uint8_t check2;
    uint8_t check3;

    if (!GatherAdditionalChecks(&check1, &check2, &check3)) {
        return;
    }

    SHA1 sha;
    sha.Prepare();
    sha.Process(connection->GetSessionKey(), sizeof(LoginData::m_sessionKey));
    sha.Process(&check1, sizeof(check1));
    sha.Process(&check2, sizeof(check2));
    sha.Process(&check3, sizeof(check3));
    sha.Process(connection->GetSessionKey(), sizeof(LoginData::m_sessionKey));
    SHA1::Digest digest;
    sha.Finish(digest);

    WDataStore msg;
    msg.Put(static_cast<uint32_t>(CMSG_BOT_DETECTED));
    msg.Put(check1);
    msg.Put(check2);
    msg.Put(check3);
    msg.PutArray(digest.m_data, sizeof(digest.m_data));
    msg.Finalize();
    ClientServices::Send2(&msg);
}

int32_t Packet_SMSG_PLAYED_TIME(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    int32_t total;
    int32_t level;
    uint8_t show = 0;
    msg->Get(reinterpret_cast<uint32_t&>(total));
    msg->Get(reinterpret_cast<uint32_t&>(level));
    msg->Get(show);

    WOWGUID guid = ClntObjMgrGetActivePlayer();

    if (guid) {
        CGPlayer_C* player = static_cast<CGPlayer_C*>(ClntObjMgrObjectPtr(guid, TYPE_PLAYER, __FILE__, __LINE__));

        if (player) {
            player->SetPlayedTime(total);
        }
    }

    if (show) {
        char text[256];
        ConsolePrintf("Time played:");
        FormatTime(text, sizeof(text), total);
        ConsolePrintf("Total: %s", text);
        FormatTime(text, sizeof(text), level);
        ConsolePrintf("Level: %s", text);
        FrameScript_SignalEvent(SCRIPT_EVENT_TIME_PLAYED_MSG, "%d%d", total, level);
    }

    return 1;
}

void ClientKillTimer(uint32_t id, EVENTHANDLERFUNC handler, const char* name) {
    EventKillTimer(id, handler, name);
}

void* Client_MemAlloc(uint32_t bytes) {
    return SMemAlloc(bytes, __FILE__, __LINE__, 0);
}

void Client_MemFree(void* ptr) {
    SMemFree(ptr, __FILE__, __LINE__, 0);
}

void SendBotDetected2(uint32_t msgId, uint32_t code) {
    WDataStore msg;
    msg.Put(msgId);
    msg.Put(code);
    msg.Finalize();
    ClientServices::Send2(&msg);
}

uint32_t ClientSetTimer(uint32_t delay, EVENTHANDLERFUNC handler, void* param) {
    return EventSetTimer(delay, handler, param);
}

uint32_t ClientSetTimer(uint32_t delay, EVENTHANDLERGUIDFUNC handler, uint64_t guid, void* param) {
    return EventSetTimer(delay, handler, guid, param);
}

static const char* s_filterNames[] = { "general", "world", "ui", "animation", "models", "objects", "sound", "movement", "network" };

static CVar* s_M2ForceAdditiveParticleSortVar;

static CVar* s_M2BatchParticlesVar;
static CVar* s_M2GpuParticlesVar;

static CVar* s_M2BatchDoodadsVar;

static CVar* s_M2UseThreadsVar;

static CVar* s_M2UseClipPlanesVar;

static CVar* s_M2UseZFillVar;

static CVar* s_M2FasterDebugVar;

static CVar* s_M2FasterVar;

CVar* s_desktopGammaCvar;

CVar* s_gammaCvar;

static CVar* s_cvErrorFilter;

static CVar* s_cvErrorLevelMax;

static CVar* s_cvErrorLevelMin;

static CVar* s_cvShowErrors;

static CVar* s_cvErrors;

static CVar* s_cvMouseSpeed;

static CVar* s_cvScreenshotQuality;

static CVar* s_cvScreenshotFormat;

CVar* g_readContestVar;

CVar* g_readScanningVar;

CVar* g_readTerminationWithoutNoticeVar;

CVar* g_readEULAVar;

CVar* g_readTOSVar;

CVar* g_lastCharacterIndexVar;

CVar* g_checkAddonVersionVar;

static CVar* s_cvMovieSubtitle;

CVar* s_cvExpansionMovie;

CVar* s_cvMovie;

CVar* g_accountUsesTokenVar;

CVar* g_accountListVar;

CVar* g_accountNameVar;

CVar* s_cvarUIFaster;

CVar* s_cvTextureCacheSize;

CVar* s_cvTextureFilteringMode;

static CVar* s_cvAsyncThreadSleep;

static CVar* s_cvAsyncHandlerTimeout;

char s_localeCode[5];

static bool MouseSpeedCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    OsInputSetMouseSpeed(SStrToFloat(value));
    return true;
}

static bool ErrorDisplayCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    int32_t enable = SStrToInt(value);

    if (enable) {
        WowSysMessageOutput::Enable();
        ConsoleWrite("Error display enabled", DEFAULT_COLOR);
    } else {
        WowSysMessageOutput::Disable();
        ConsoleWrite("Error display disabled", DEFAULT_COLOR);
    }

    SysMsgEnable(enable);

    return true;
}

static bool ErrorDisplayShowCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    int32_t show = SStrToInt(value);

    if (show) {
        WowSysMessageOutput::Show();
        ConsoleWrite("Error display shown", DEFAULT_COLOR);
    } else {
        WowSysMessageOutput::Hide();
        ConsoleWrite("Error display hidden", DEFAULT_COLOR);
    }

    SysMsgEnable(show);

    return true;
}

static void DisplayErrorLevelStatus() {
    uint32_t minLevel = SysMsgGetMinDisplayLevel();
    uint32_t maxLevel = SysMsgGetMaxDisplayLevel();

    if (minLevel == STATUS_INFO && maxLevel == STATUS_FATAL) {
        ConsoleWrite("Displaying all system messages", DEFAULT_COLOR);
        return;
    }

    char status[80];
    SStrCopy(status, "Displaying ", sizeof(status));

    if (minLevel == maxLevel) {
        SStrPack(status, "only ", STORM_MAX_STR);
    }

    switch (minLevel) {
        case STATUS_INFO:
            SStrPack(status, "informational messages", STORM_MAX_STR);
            break;

        case STATUS_WARNING:
            SStrPack(status, "warnings", STORM_MAX_STR);
            break;

        case STATUS_ERROR:
            SStrPack(status, "errors", STORM_MAX_STR);
            break;

        case STATUS_FATAL:
            SStrPack(status, "fatal errors", STORM_MAX_STR);
            break;

        default:
            break;
    }

    if (minLevel != maxLevel) {
        switch (maxLevel) {
            case STATUS_WARNING:
                SStrPack(status, " through warnings", STORM_MAX_STR);
                break;

            case STATUS_ERROR:
                SStrPack(status, " through errors", STORM_MAX_STR);
                break;

            case STATUS_FATAL:
                SStrPack(status, " through fatal errors", STORM_MAX_STR);
                break;
        }
    }

    ConsoleWrite(status, DEFAULT_COLOR);
}

static bool ErrorDisplayMinLevelCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    uint32_t level = SStrToInt(value);

    if (level > 3) {
        ConsoleWriteA("%i is not valid, valid values are 0 - %i", DEFAULT_COLOR, level, 3);
        return false;
    }

    SysMsgSetMinDisplayLevel(level);
    DisplayErrorLevelStatus();

    return true;
}

static bool ErrorDisplayMaxLevelCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    uint32_t level = SStrToInt(value);

    if (level > 3) {
        ConsoleWriteA("%i is not valid, valid values are 0 - %i", DEFAULT_COLOR, level, 3);
        return false;
    }

    SysMsgSetMaxDisplayLevel(level);
    DisplayErrorLevelStatus();

    return true;
}

static void PrintFilterMask() {
    uint32_t filter = SysMsgGetFilter();

    if (filter == SYSMSG_FILTER_ALL) {
        ConsoleWrite("Now filtering: all messages", DEFAULT_COLOR);
        return;
    }

    char names[80] = {};

    for (uint32_t i = 0; i < sizeof(s_filterNames) / sizeof(s_filterNames[0]); i++) {
        if ((1 << i) & filter) {
            SStrPack(names, s_filterNames[i], sizeof(names));
            SStrPack(names, " ", sizeof(names));
        }
    }

    ConsolePrintf("Now filtering: %s", names);
}

static int32_t ErrorDisplaySetFilter(const char* filter) {
    int32_t except = 0;
    uint32_t mask = 0;
    char separators[] = "\t\r\n\" ";
    char token[64];

    SStrTokenize(&filter, token, sizeof(token), separators, nullptr);

    while (token[0]) {
        uint32_t i;

        for (i = 0; i < sizeof(s_filterNames) / sizeof(s_filterNames[0]); i++) {
            if (!SStrCmpI(token, s_filterNames[i], STORM_MAX_STR)) {
                uint32_t bit = 1 << i;

                if (except) {
                    mask &= ~bit;
                } else {
                    mask |= bit;
                }

                break;
            }
        }

        if (i == sizeof(s_filterNames) / sizeof(s_filterNames[0])) {
            if (!SStrCmpI(token, "all", STORM_MAX_STR)) {
                mask = (except != 0) - 1;
            } else {
                if (!SStrCmpI(token, "except", STORM_MAX_STR)) {
                    ConsolePrintf("Unknown filter %s", token);
                    ConsoleWrite("Filters: general world ui animation models objects sound movement all", DEFAULT_COLOR);
                    ConsoleWrite("         use \"except\" to invert mask", DEFAULT_COLOR);
                    ConsoleWrite("         i.e.: all except objects", DEFAULT_COLOR);
                    return 0;
                }

                except = 1;
            }
        }

        SStrTokenize(&filter, token, sizeof(token), separators, nullptr);
    }

    SysMsgSetFilter(mask);

    return 1;
}

static bool ErrorDisplayFilterCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    if (!ErrorDisplaySetFilter(value)) {
        return false;
    }

    PrintFilterMask();

    return true;
}

static bool GammaCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    float gamma = SStrToFloat(value);

    if (gamma < 0.001f) {
        gamma = 1.0f;
    }

    if (!s_desktopGammaCvar || s_desktopGammaCvar->m_intValue) {
        return true;
    }

    g_theGxDevicePtr->DeviceSetGamma(gamma);

    return true;
}

static bool DesktopGammaCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    // WoWFix335 windowed-mode-gamma-fix: desktopGamma ignored, original applies the desktop ramp when set
    SStrToInt(value);

    float gamma = s_gammaCvar ? s_gammaCvar->m_floatValue : 1.0f;

    if (gamma < 0.001f) {
        gamma = 1.0f;
    }

    g_theGxDevicePtr->DeviceSetGamma(gamma);

    return true;
}

static bool ScreenshotFormatCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    ScrnSetScreenshotFormat(value);
    return true;
}

static bool ScreenshotQualityCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    ScrnSetScreenshotQuality(SStrToInt(value));
    return true;
}

static uint32_t GetM2FasterModifierMask(int32_t faster, int32_t debug) {
    uint32_t mask = CM2Cache::CACHE_FLAGS::CACHE_NONE;

    switch (faster) {
        case 0:
            if (!debug) {
                return CM2Cache::CACHE_FLAGS::CACHE_NONE;
            }

            switch (debug % 10) {
                case 1:
                    mask = CM2Cache::CACHE_FLAGS::CACHE_OPT_TIER1;
                    break;

                case 2:
                    mask = CM2Cache::CACHE_FLAGS::CACHE_OPT_TIER2;
                    break;

                case 3:
                    mask = CM2Cache::CACHE_FLAGS::CACHE_OPT_TIER3_MASK;
                    break;
            }

            if (debug / 100 % 10 && EventIsKeyDown(KEY_LCONTROL)) {
                return CM2Cache::CACHE_FLAGS::CACHE_NONE;
            }

            return mask;

        case 1:
            return CM2Cache::CACHE_FLAGS::CACHE_OPT_TIER3_MASK;

        case 2:
        case 3:
            return CM2Cache::CACHE_FLAGS::CACHE_OPT_TIER1;

        default:
            return mask;
    }
}

static bool M2FasterChanged(CVar* var, const char* oldValue, const char* value, void* arg) {
    int32_t faster = SStrToInt(value);

    if (s_M2FasterDebugVar) {
        M2SetGlobalOptFlags(GetM2FasterModifierMask(faster, s_M2FasterDebugVar->m_intValue));
    } else {
        M2SetGlobalOptFlags(GetM2FasterModifierMask(faster, 0));
    }

    return true;
}

static bool M2DebugFasterChanged(CVar* var, const char* oldValue, const char* value, void* arg) {
    int32_t faster = s_M2FasterVar ? s_M2FasterVar->m_intValue : 0;
    M2SetGlobalOptFlags(GetM2FasterModifierMask(faster, SStrToInt(value)));
    return true;
}

bool UIFasterCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    uint32_t faster = SStrToInt(value);

    if (faster > 3) {
        return false;
    }

    if (faster & 1) {
        Hardware* hardware = ConsoleGetHardware();

        if (hardware) {
            if (!hardware->videoHw && hardware->videoDevice.vendorID == GX_PCI_VENDOR_INTEL) {
                faster &= ~1u;
                ConsoleWrite("Texture atlas disabled.", DEFAULT_COLOR);
            }

            const VideoHardwareRec* video = hardware->videoHw;

            if (video && video->m_atlasdisable) {
                faster &= ~1u;
                ConsoleWrite("Texture atlas disabled.", DEFAULT_COLOR);
            }
        }
    }

    TextureEnableAtlas(faster & 1);
    CSimpleRender::s_mergeEnable = (faster >> 1) & 1;

    return true;
}

bool ProcessAffinityMaskCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    const uint64_t maxMask = Processor::GetAffinityMaskLimit(Processor::GetGroupProcessorCount());
    const uint64_t mask = std::strtoull(value, nullptr, 10);

    if (mask > maxMask) {
        ConsolePrintf("Specified mask %016llx is greater than the maximum allowable value of %016llx", static_cast<unsigned long long>(mask), static_cast<unsigned long long>(maxMask));
        return false;
    }

    return true;
}

bool TextureCacheSizeCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    int32_t size = SStrToInt(value) << 20;
    int32_t maxSize = TextureCacheGetMaxSize();
    char message[256];

    if (size < 0 || size > maxSize) {
        SStrPrintf(message, sizeof(message), "Texture cache size (%d meg) greater than maximum allowed for your system (%d meg).", size >> 20, maxSize >> 20);
        ConsoleWrite(message, DEFAULT_COLOR);
        return false;
    }

    SStrPrintf(message, sizeof(message), "Texture cache size set to %d meg.", size >> 20);
    ConsoleWrite(message, DEFAULT_COLOR);
    TextureSetCacheSize(size);

    return true;
}

static bool BatchDoodadsCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    uint32_t enable = SStrToInt(value);
    uint32_t flags = M2GetCacheFlags();

    if (enable) {
        M2SetCacheFlags(flags | CM2Cache::CACHE_FLAGS::CACHE_BATCH_DOODADS);
        ConsoleWrite("Doodad batching enabled.", DEFAULT_COLOR);
    } else {
        M2SetCacheFlags(flags & ~CM2Cache::CACHE_FLAGS::CACHE_BATCH_DOODADS);
        ConsoleWrite("Doodad batching disabled.", DEFAULT_COLOR);
    }

    return true;
}

static bool GpuParticlesCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    const bool enable = SStrToInt(value) != 0;
    const uint32_t flags = M2GetCacheFlags() & ~CM2Cache::CACHE_FLAGS::CACHE_GPU_PARTICLES;
    M2SetCacheFlags(flags | (enable ? CM2Cache::CACHE_FLAGS::CACHE_GPU_PARTICLES : 0u));
    ConsoleWrite(enable ? "Particles on the graphics card enabled." : "Particles on the graphics card disabled.", DEFAULT_COLOR);
    return true;
}

static bool BatchParticlesCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    uint32_t enable = SStrToInt(value);
    uint32_t flags = M2GetCacheFlags();

    if (enable) {
        M2SetCacheFlags(flags | CM2Cache::CACHE_FLAGS::CACHE_BATCH_PARTICLES);
        ConsoleWrite("Particle batching enabled.", DEFAULT_COLOR);
    } else {
        M2SetCacheFlags(flags & ~CM2Cache::CACHE_FLAGS::CACHE_BATCH_PARTICLES);
        ConsoleWrite("Particle batching disabled.", DEFAULT_COLOR);
    }

    return true;
}

static bool ForceAdditiveParticleSortCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    uint32_t enable = SStrToInt(value);
    uint32_t flags = M2GetCacheFlags();

    if (enable) {
        M2SetCacheFlags(flags | CM2Cache::CACHE_FLAGS::CACHE_FORCE_ADDITIVE_PARTICLE_SORT);
        ConsoleWrite("Sorting all particles as though they were additive.", DEFAULT_COLOR);
    } else {
        M2SetCacheFlags(flags & ~CM2Cache::CACHE_FLAGS::CACHE_FORCE_ADDITIVE_PARTICLE_SORT);
        ConsoleWrite("Sorting particles normally.", DEFAULT_COLOR);
    }

    return true;
}

static bool AsyncFileReadThreadSleepCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    return static_cast<uint32_t>(SStrToInt(value)) <= 100;
}

static bool AsyncFileReadHandlerTimeoutCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    return static_cast<uint32_t>(SStrToInt(value) - 20) <= 230;
}

bool TimingMethodCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    uint32_t method = atol(value);

    if (method > 2) {
        ConsolePrintf("'%s' is not a valid timing method. Valid methods are:", value);

        for (int32_t i = 0; i <= 2; i++) {
            ConsolePrintf("  %d - %s", i, GetTimingMethodName(static_cast<OsTimeManager::TimingMethod>(i)));
        }

        return false;
    }

    if (oldValue && method != static_cast<uint32_t>(atol(oldValue))) {
        CVar* testError = static_cast<CVar*>(arg);

        if (testError->m_intValue) {
            testError->SetReadOnly(false);
            testError->Set("0", true, false, false, true);
            testError->SetReadOnly(true);
        }
    }

    return true;
}

bool LocaleCallback(CVar* var, const char* oldValue, const char* value, void* arg) {
    SStrCopy(s_localeCode, value, sizeof(s_localeCode));

    return true;
}

void ClientRegisterConsoleCommands() {
    ConsoleCommandRegister("reloadUI", CCommand_ReloadUI, CATEGORY_GRAPHICS, nullptr);
    ConsoleCommandRegister("perf", CCommand_Perf, CATEGORY_DEBUG, nullptr);

    g_accountNameVar = CVar::Register("accountName", "Saved account name", CVAR_FLAGS::CVAR_HIDDEN, "", nullptr, CATEGORY_GAME, false, nullptr, false);
    g_accountListVar = CVar::Register("accountList", "List of wow accounts for saved Blizzard account", CVAR_FLAGS::CVAR_NONE, "", nullptr, CATEGORY_GAME, false, nullptr, false);
    g_accountUsesTokenVar = CVar::Register("g_accountUsesToken", "Saved whether uses authenticator", CVAR_FLAGS::CVAR_NONE, "0", nullptr, CATEGORY_GAME, false, nullptr, false);
    s_cvMovie = CVar::Register("movie", "Show movie on startup", CVAR_FLAGS::CVAR_NONE, "1", nullptr, CATEGORY_GAME, false, nullptr, false);
    s_cvExpansionMovie = CVar::Register("expansionMovie", "Show expansion movie on startup", CVAR_FLAGS::CVAR_NONE, "1", nullptr, CATEGORY_GAME, false, nullptr, false);
    s_cvMovieSubtitle = CVar::Register("movieSubtitle", "Show movie subtitles", CVAR_FLAGS::CVAR_NONE, "0", nullptr, CATEGORY_GAME, false, nullptr, false);
    g_checkAddonVersionVar = CVar::Register("checkAddonVersion", "Check interface addon version number", CVAR_FLAGS::CVAR_NONE, "1", nullptr, CATEGORY_GAME, false, nullptr, false);

    char mouseSpeed[32];
    SStrPrintf(mouseSpeed, sizeof(mouseSpeed), "%1.1f", OsInputGetMouseSpeed());
    s_cvMouseSpeed = CVar::Register("mouseSpeed", nullptr, CVAR_FLAGS::CVAR_NONE, mouseSpeed, MouseSpeedCallback, CATEGORY_GAME, false, nullptr, false);

    s_cvErrors = CVar::Register("Errors", nullptr, CVAR_FLAGS::CVAR_NONE, "0", ErrorDisplayCallback, CATEGORY_DEBUG, false, nullptr, false);
    s_cvShowErrors = CVar::Register("ShowErrors", nullptr, CVAR_FLAGS::CVAR_NONE, "1", ErrorDisplayShowCallback, CATEGORY_DEBUG, false, nullptr, false);
    s_cvErrorLevelMin = CVar::Register("ErrorLevelMin", nullptr, CVAR_FLAGS::CVAR_NONE, "2", ErrorDisplayMinLevelCallback, CATEGORY_DEBUG, false, nullptr, false);
    s_cvErrorLevelMax = CVar::Register("ErrorLevelMax", nullptr, CVAR_FLAGS::CVAR_NONE, "3", ErrorDisplayMaxLevelCallback, CATEGORY_DEBUG, false, nullptr, false);
    s_cvErrorFilter = CVar::Register("ErrorFilter", nullptr, CVAR_FLAGS::CVAR_NONE, "all", ErrorDisplayFilterCallback, CATEGORY_DEBUG, false, nullptr, false);
    s_desktopGammaCvar = CVar::Register("DesktopGamma", nullptr, CVAR_FLAGS::CVAR_NONE, "0", DesktopGammaCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    s_gammaCvar = CVar::Register("Gamma", nullptr, CVAR_FLAGS::CVAR_NONE, "1.0", GammaCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    g_lastCharacterIndexVar = CVar::Register("lastCharacterIndex", "Last character selected", CVAR_FLAGS::CVAR_NONE, "0", nullptr, CATEGORY_GAME, false, nullptr, false);
    g_readTOSVar = CVar::Register("readTOS", "Status of the TOS", CVAR_FLAGS::CVAR_NONE, "0", nullptr, CATEGORY_GAME, false, nullptr, false);
    g_readEULAVar = CVar::Register("readEULA", "Status of the EULA", CVAR_FLAGS::CVAR_NONE, "0", nullptr, CATEGORY_GAME, false, nullptr, false);
#ifdef WOWDECOMP_DEBUG_FEATURES
    ClientDebugRegisterConsoleCommands();
#endif
    g_readTerminationWithoutNoticeVar = CVar::Register("readTerminationWithoutNotice", "Status of the Termination without Notice notice", CVAR_FLAGS::CVAR_NONE, "0", nullptr, CATEGORY_GAME, false, nullptr, false);
    g_readScanningVar = CVar::Register("readScanning", "Status of the Scanning notice", CVAR_FLAGS::CVAR_NONE, "0", nullptr, CATEGORY_GAME, false, nullptr, false);
    g_readContestVar = CVar::Register("readContest", "Status of the Contest notice", CVAR_FLAGS::CVAR_NONE, "0", nullptr, CATEGORY_GAME, false, nullptr, false);
    s_cvScreenshotFormat = CVar::Register("screenshotFormat", "Set the format of screenshots", CVAR_FLAGS::CVAR_ARCHIVE, "jpeg", ScreenshotFormatCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    s_cvScreenshotQuality = CVar::Register("screenshotQuality", "Set the quality of screenshots (1 - 10)", CVAR_FLAGS::CVAR_ARCHIVE, "3", ScreenshotQualityCallback, CATEGORY_GRAPHICS, false, nullptr, false);

    CVar* showToolsUI = CVar::Register("showToolsUI", "Display the launcher when starting the game", CVAR_FLAGS::CVAR_NONE, "-1", nullptr, CATEGORY_GAME, false, nullptr, false);

    if (static_cast<uint32_t>(showToolsUI->m_intValue) >= 2) {
        showToolsUI->Set("1", true, false, false, true);
    }

    if (SFile::IsTrial()) {
        CVar* converted = CVar::Register("converted", "Trial to Retail", CVAR_FLAGS::CVAR_NONE, "0", nullptr, CATEGORY_GAME, false, nullptr, false);
        StreamingSetEnabled(converted->m_intValue != 0);
    }

    CVar::Register("accounttype", "Account Type", CVAR_FLAGS::CVAR_NONE, "", nullptr, CATEGORY_GAME, false, nullptr, false);
}

void AsyncFileReadRegisterCVars() {
    s_cvAsyncThreadSleep = CVar::Register("asyncThreadSleep", "Engine option: Async read thread sleep", CVAR_FLAGS::CVAR_ARCHIVE, "0", AsyncFileReadThreadSleepCallback, CATEGORY_DEBUG, false, nullptr, false);
    s_cvAsyncHandlerTimeout = CVar::Register("asyncHandlerTimeout", "Engine option: Async read main thread timeout", CVAR_FLAGS::CVAR_ARCHIVE, "100", AsyncFileReadHandlerTimeoutCallback, CATEGORY_DEBUG, false, nullptr, false);
    AsyncFileReadInitialize(s_cvAsyncThreadSleep->m_intValue, s_cvAsyncHandlerTimeout->m_intValue);
}

uint32_t GetM2CvarFlags() {
    s_M2UseZFillVar = CVar::Register("M2UseZFill", "z-fill transparent objects", CVAR_FLAGS::CVAR_NONE, "1", nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
    s_M2UseClipPlanesVar = CVar::Register("M2UseClipPlanes", "use clip planes for sorting transparent objects", CVAR_FLAGS::CVAR_NONE, "1", nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
    s_M2UseThreadsVar = CVar::Register("M2UseThreads", "multithread model animations", CVAR_FLAGS::CVAR_NONE, "1", nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
    s_M2BatchDoodadsVar = CVar::Register("M2BatchDoodads", "combine doodads to reduce batch count", CVAR_FLAGS::CVAR_NONE, "1", BatchDoodadsCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    s_M2BatchParticlesVar = CVar::Register("M2BatchParticles", "combine particle emitters to reduce batch count", CVAR_FLAGS::CVAR_NONE, "1", BatchParticlesCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    s_M2GpuParticlesVar = CVar::Register("M2GpuParticles", "make the quads of particles on the graphics card", CVAR_FLAGS::CVAR_NONE, "0", GpuParticlesCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    s_M2ForceAdditiveParticleSortVar = CVar::Register("M2ForceAdditiveParticleSort", "force all particles to sort as though they were additive", CVAR_FLAGS::CVAR_NONE, "0", ForceAdditiveParticleSortCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    s_M2FasterVar = CVar::Register("M2Faster", "end user control of scene optimization mode - (0-3)", CVAR_FLAGS::CVAR_NONE, "1", M2FasterChanged, CATEGORY_GRAPHICS, false, nullptr, false);
    s_M2FasterDebugVar = CVar::Register("M2FasterDebug", "programmer control of scene optimization mode", CVAR_FLAGS::CVAR_NONE, "0", M2DebugFasterChanged, CATEGORY_GRAPHICS, false, nullptr, false);

    uint32_t flags = s_M2UseZFillVar->m_intValue != 0;

    if (s_M2UseClipPlanesVar->m_intValue) {
        flags |= CM2Cache::CACHE_FLAGS::CACHE_CLIP_PLANES;
    }

    if (s_M2UseThreadsVar->m_intValue) {
        flags |= CM2Cache::CACHE_FLAGS::CACHE_ANIMATION_THREADS;
    }

    if (s_M2BatchDoodadsVar->m_intValue) {
        flags |= CM2Cache::CACHE_FLAGS::CACHE_BATCH_DOODADS;
    }

    if (s_M2BatchParticlesVar->m_intValue) {
        flags |= CM2Cache::CACHE_FLAGS::CACHE_BATCH_PARTICLES;
    }

    if (s_M2GpuParticlesVar->m_intValue) {
        flags |= CM2Cache::CACHE_FLAGS::CACHE_GPU_PARTICLES;
    }

    if (s_M2ForceAdditiveParticleSortVar->m_intValue) {
        flags |= CM2Cache::CACHE_FLAGS::CACHE_FORCE_ADDITIVE_PARTICLE_SORT;
    }

    return flags | CM2Cache::CACHE_FLAGS::CACHE_GPU_SHADERS;
}

int32_t CCommand_ReloadUI(const char* command, const char* arguments) {
    CGlueMgr::m_reload = 1;
    CGGameUI::Reload();
    return 1;
}

int32_t CCommand_Perf(const char* command, const char* arguments) {
    return 1;
}

int32_t CCommand_TimingInfo(const char* command, const char* arguments) {
    int32_t desired = CVar::LookupRegistered("timingMethod")->m_intValue;
    OsTimeManager::TimingMethod selected = OsTimeGetTimingMethod();
    int32_t testError = CVar::LookupRegistered("timingTestError")->m_intValue;

    ConsolePrintf("Timing method desired: %d - %s", desired, GetTimingMethodName(static_cast<OsTimeManager::TimingMethod>(desired)));
    ConsolePrintf("Timing method selected: %d - %s", selected, GetTimingMethodName(selected));
    ConsolePrintf("Timing test error: %d", testError);

    return 1;
}

