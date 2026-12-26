#include "tools/render-bench/Startup.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include "engine/base/Base.h"
#include "engine/base/Sort.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/blizzard-core/mpq/Types.h"
#include "engine/blizzard-core/streaming/Streaming.h"
#include "engine/console/ConsoleVar.h"
#include "engine/event/Event.h"
#include "engine/graphics/util/GxuLight.h"
#include "engine/models/M2Cache.h"
#include "engine/platform/OsFile.h"
#include "engine/graphics/screen/Scrn.h"
#include "engine/services/AsyncFile.h"
#include "engine/models/ModelBlob.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/storm/storm.h"
#include "engine/storm/stpl.h"
#include "engine/math/crandom.h"
#include "game/app/Client.h"
#include "game/app/ClientCommands.h"
#include "game/app/console/ConsoleClient.h"
#include "game/data/db/DBClient.h"
#include "game/data/records/Startup_StringsRec.h"
#include "game/app/LoadingScreen.h"
#include "engine/memory/HeapUsage.h"
#include "engine/memory/ObjectAlloc.h"
#include "game/world/World.h"
#include "game/world/WorldParam.h"
#include "game/world/shadows/shadow.h"
#include "game/network/download/PatchFiles.h"
#include "game/network/client-services/AccountData.h"
#include "game/ui/social/FriendList.h"

// See Startup.h.

// ---- What the client's executable defines for the client libraries (Client.cpp, LoadingScreen.cpp, BotCheck.cpp): the
// state of a client that never logged in.

CRndSeed g_rndSeed(0);
WOW_LOCALE s_locale;
WowClientDB<Startup_StringsRec> g_startup_StringsDB;
uint8_t s_expansionLevel;
CVar* g_accountListVar;
CVar* g_accountNameVar;
CVar* g_accountUsesTokenVar;
CVar* g_checkAddonVersionVar;
CVar* g_lastCharacterIndexVar;
CVar* g_readContestVar;
CVar* g_readEULAVar;
CVar* g_readScanningVar;
CVar* g_readTerminationWithoutNoticeVar;
CVar* g_readTOSVar;
bool g_hasIsoLocale[NUM_DB_LOCALES];
const char* s_iniLocaleNames[NUM_LOCALES] = { "enUS", "koKR", "frFR", "deDE", "zhCN", "zhTW", "esES", "esMX", "ruRU" };
uint32_t s_localeIds[NUM_LOCALES] = { 'enUS', 'koKR', 'frFR', 'deDE', 'zhCN', 'zhTW', 'esES', 'esMX', 'ruRU' };
char s_localeCode[5];
int32_t s_isPvPRealm;
int32_t s_region;
template <>
CommandManager* StaticSingleton<CommandManager>::m_instance = nullptr;

bool CheckDataFilesExist() {
    return true;
}

uint8_t GetClientExpansionLevel() {
    return s_expansionLevel;
}

uint32_t ClientSetTimer(uint32_t delay, EVENTHANDLERFUNC handler, void* param) {
    return EventSetTimer(delay, handler, param);
}

uint32_t ClientSetTimer(uint32_t delay, EVENTHANDLERGUIDFUNC handler, uint64_t guid, void* param) {
    return EventSetTimer(delay, handler, guid, param);
}

void ClientKillTimer(uint32_t id, EVENTHANDLERFUNC handler, const char* name) {
    EventKillTimer(id, handler, name);
}

void ClientPostClose(STARTUP_STRING_ID reason) {
    EventPostClose();
}

void ClientInitializeGame(uint32_t mapId, C3Vector position) {
}

void ClientDestroyGame(int32_t charSelect, int32_t resumeGlue, int32_t loginError) {
}

void ClientUpdateTaxiBenchmarkMode() {
}

void ListInterfaceArchive(const char* prefix, int32_t (*callback)(const char* fileName, void* param), void* param) {
}

void CheckAndSendBotDetected() {
}

void AdditionalCheck1() {
}

void InitTokenSeed(const uint8_t* key) {
}

void LoadEncryptedModule(const uint8_t* key, uint32_t length, void (*callback)()) {
}

int32_t Packet_SMSG_CHECK_FOR_BOTS(void* param, NETMESSAGE msgId, uint32_t time, CDataStore* msg) {
    return 1;
}

bool LoadingScreenDrawing() {
    return false;
}

void LoadingScreenEnable(int32_t mapID, bool loadingWorld) {
}

void LoadingScreenEnableShipLeg(int32_t entryId, uint32_t leg) {
}

void LoadingScreenDisable() {
}

void LoadingScreenMiniDisable() {
}

void LoadingScreenMiniUpdate(float progress) {
}

void LoadingScreenSetScreenTipForRaceData(bool show) {
}

void LoadingScreenSetTip(const char* tip) {
}

void LoadingScreenSetTransparent(bool transparent) {
}

void LoadingScreenSpellUpdateProgress(float progress) {
}

void LoadingScreenWorldCallback(float progress, void* param) {
}

void LoadingScreenAsyncCallback(float progress, void* param) {
}

void LoadingScreenXMLCallback(float progress, void* param) {
}

// ---- Archives

/** One of the client's archives, "****" for the locale. */
struct BenchArchive {
    const char* m_name;
    bool m_required;
};

static const BenchArchive s_benchArchives[] = {
    { "expansion.MPQ", false },
    { "lichking.MPQ", false },
    { "common.MPQ", true },
    { "common-2.MPQ", false },
    { "****\\locale-****.MPQ", true },
    { "****\\speech-****.MPQ", false },
    { "****\\expansion-locale-****.MPQ", false },
    { "****\\lichking-locale-****.MPQ", false },
    { "****\\expansion-speech-****.MPQ", false },
    { "****\\lichking-speech-****.MPQ", false },
};

static TSGrowableArray<SArchive*> s_archives;

static const uint32_t ARCHIVE_FLAGS = System_SFile::ARCHIVE_FLAG_CONVERT_LEGACY_TABLES | System_SFile::ARCHIVE_FLAG_INITIALIZE_TABLES_ON_OPEN;

static void ReplaceLocale(char* path, const char* locale) {
    for (char* token = SStrStr(path, "****"); token; token = SStrStr(path, "****")) {
        memcpy(token, locale, 4);
    }
}

/** The first locale with data installed. */
static bool SelectLocale() {
    for (int32_t i = 0; i < NUM_DB_LOCALES; i++) {
        char path[260];
        SStrPrintf(path, sizeof(path), "%sData\\%s\\locale-%s.MPQ", SFile::m_basePath, g_localeNames[i], g_localeNames[i]);

        if (OsFileExists(path)) {
            SStrCopy(s_localeCode, g_localeNames[i], sizeof(s_localeCode));
            // The enGB data uses the enUS strings.
            s_locale = LOCALE_en_US;

            for (int32_t j = 0; j < NUM_LOCALES; j++) {
                if (!SStrCmpI(s_localeCode, s_iniLocaleNames[j], STORM_MAX_STR)) {
                    s_locale = static_cast<WOW_LOCALE>(j);
                }
            }

            return true;
        }
    }

    return false;
}

struct PatchList {
    const char* m_directory;
    TSGrowableArray<char*>* m_paths;
};

static int32_t AddPatchArchive(OS_FILE_DATA& data, void* param) {
    auto* list = static_cast<PatchList*>(param);
    char path[260];
    SStrPrintf(path, sizeof(path), "%s%s", list->m_directory, data.fileName);
    *list->m_paths->New() = SStrDupA(path, __FILE__, __LINE__);
    return 0;
}

static void ListPatchArchives(const char* directory, const char* pattern, TSGrowableArray<char*>& paths) {
    PatchList list = { directory, &paths };
    OsFileList(directory, pattern, AddPatchArchive, &list, 0);
}

static int32_t ComparePathsDescending(const void* a, const void* b, void* context) {
    return -SStrCmpI(*static_cast<char* const*>(a), *static_cast<char* const*>(b), STORM_MAX_STR);
}

/** As the client's PatchFiles: the named patches sorted by path, then the others. */
static void FindPatchArchives(const char* locale, TSGrowableArray<char*>& paths) {
    char data[260];
    char own[260];
    char directory[260];
    char pattern[260];

    SStrPrintf(data, sizeof(data), "%sData\\", SFile::m_basePath);
    SStrPrintf(directory, sizeof(directory), "%s%s\\", data, locale);
    ListPatchArchives(data, PATCH_ARCHIVE_PATTERN, paths);
    SStrPrintf(own, sizeof(own), "%sx64\\", data);
    ListPatchArchives(own, PATCH_ARCHIVE_PATTERN, paths);
    SStrPrintf(pattern, sizeof(pattern), PATCH_LOCALE_ARCHIVE_PATTERN, locale);
    ListPatchArchives(directory, pattern, paths);
    quicksort(paths.Ptr(), paths.Count(), sizeof(char*), ComparePathsDescending, nullptr);

    ListPatchArchives(data, "patch.MPQ", paths);
    SStrPrintf(pattern, sizeof(pattern), "patch-%s.MPQ", locale);
    ListPatchArchives(directory, pattern, paths);
}

bool StartupOpenData(const char* basePath) {
    SFile::DisableSFileCheckDisk();
    SFile::EnableDirectAccess(0);
    SFile::SetBasePath(basePath);
    SFile::SetDataPath("Data\\");
    CVar::Register("dbCompress", "Database compression", CVAR_FLAGS::CVAR_NONE, "-1", nullptr, CATEGORY_DEFAULT, false, nullptr, false);
    CVar* localeVar = CVar::Register("locale", "Set the game locale", CVAR_FLAGS::CVAR_NONE, "enUS", nullptr, CATEGORY_DEFAULT, false, nullptr, false);

    if (!SelectLocale()) {
        return false;
    }

    localeVar->Set(s_localeCode, true, false, false, true);

    char dataPath[260];
    SStrPrintf(dataPath, sizeof(dataPath), "Data\\%s", s_localeCode);
    SFile::SetDataPathAlternate(dataPath);
    SFile::RebuildHash();

    // The patches are above the other archives, the later ones higher (the client's priorities, from 64).
    TSGrowableArray<char*> patches;
    FindPatchArchives(s_localeCode, patches);
    int32_t priority = 64;

    for (uint32_t i = patches.Count(); i; i--) {
        SArchive* archive = nullptr;

        if (SFile::OpenArchive(patches[i - 1], priority, ARCHIVE_FLAGS, &archive)) {
            *s_archives.New() = archive;
            priority++;
        }

        SMemFree(patches[i - 1], __FILE__, __LINE__, 0);
    }

    priority = 63;

    for (const BenchArchive& benchArchive : s_benchArchives) {
        char path[260];
        SStrPrintf(path, sizeof(path), "%sData\\%s", SFile::m_basePath, benchArchive.m_name);
        ReplaceLocale(path, s_localeCode);
        SArchive* archive = nullptr;

        if (SFile::OpenArchive(path, priority, ARCHIVE_FLAGS, &archive)) {
            *s_archives.New() = archive;
        } else if (benchArchive.m_required) {
            return false;
        }

        priority--;
    }

    s_expansionLevel = EXPANSION_LICH_KING;
    return true;
}

/**
 * Calls found with each file and folder of a folder of the disk, its name in lower case after the prefix.
 *
 * @param folder    with its closing backslash
 * @param deep      the files of the folders in it too, and then no folder
 */
template <typename Found>
static void ListFolder(const std::string& folder, const std::string& prefix, bool deep, const Found& found) {
    WIN32_FIND_DATAA entry;
    const HANDLE find = FindFirstFileA((folder + "*").c_str(), &entry);

    if (find == INVALID_HANDLE_VALUE) {
        return;
    }

    do {
        std::string name = entry.cFileName;
        const bool isFolder = (entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;

        if (name == "." || name == "..") {
            continue;
        }

        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char letter) { return static_cast<char>(tolower(letter)); });

        if (deep && isFolder) {
            ListFolder(folder + name + "\\", prefix + name + "\\", true, found);
        } else {
            found(prefix + name, isFolder);
        }
    } while (FindNextFileA(find, &entry));

    FindClose(find);
}

void StartupListFiles(const char* extension, std::vector<std::string>& names) {
    const size_t extensionLength = strlen(extension);

    for (uint32_t i = 0; i < s_archives.Count(); i++) {
        SFileImpl* file = nullptr;

        if (!SFile::OpenEx(s_archives[i], "(listfile)", 0, &file)) {
            continue;
        }

        std::string text(SFileGetFileSize(file, nullptr), 0);

        if (!text.empty() && !SFileReadFile(file, text.data(), static_cast<uint32_t>(text.size()), nullptr, nullptr, 0)) {
            text.clear();
        }

        SFileCloseFile(file);

        for (size_t start = 0; start < text.size();) {
            const size_t end = std::min(text.find_first_of("\r\n;", start), text.size());
            std::string name = text.substr(start, end - start);
            start = end + 1;
            std::transform(name.begin(), name.end(), name.begin(), [](unsigned char letter) { return static_cast<char>(tolower(letter)); });

            if (name.size() > extensionLength && !name.compare(name.size() - extensionLength, extensionLength, extension)) {
                names.push_back(name);
            }
        }
    }

    // An archive may be a folder of loose files: it has no list, its files are found on the disk.
    const std::string data = std::string(SFile::m_basePath) + "Data\\";

    for (const std::string& parent : { data, data + s_localeCode + "\\" }) {
        ListFolder(parent, "", false, [&](const std::string& archive, bool isFolder) {
            if (!isFolder || archive.size() < 4 || _stricmp(archive.c_str() + archive.size() - 4, ".mpq")) {
                return;
            }

            ListFolder(parent + archive + "\\", "", true, [&](const std::string& name, bool) {
                if (name.size() > extensionLength && !name.compare(name.size() - extensionLength, extensionLength, extension)) {
                    names.push_back(name);
                }
            });
        });
    }

    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());
}

void StartupCloseData() {
    for (uint32_t i = s_archives.Count(); i; i--) {
        SFile::CloseArchive(s_archives[i - 1]);
    }

    s_archives.SetCount(0);
    ShutdownStreamingIfTrial();
    StopStreaming();
}

// ---- Services

// The client's texture filtering modes (textureFilteringMode 0 to 5).
static const EGxTexFilter s_textureFilterModes[] = { GxTex_LinearMipNearest, GxTex_LinearMipLinear, GxTex_Anisotropic, GxTex_Anisotropic, GxTex_Anisotropic, GxTex_Anisotropic };
static const uint32_t s_textureMaxAnisotropy[] = { 1, 1, 2, 4, 8, 16 };

// The client's model cvars (GetM2CvarFlags), without the callbacks that change them while running, but for the particles.
static uint32_t GetModelCacheFlags() {
    auto flag = [](const char* name, const char* help, const char* value) {
        return CVar::Register(name, help, CVAR_FLAGS::CVAR_NONE, value, nullptr, CATEGORY_GRAPHICS, false, nullptr, false)->m_intValue != 0;
    };

    uint32_t flags = flag("M2UseZFill", "z-fill transparent objects", "1") ? 1 : 0;

    if (flag("M2UseClipPlanes", "use clip planes for sorting transparent objects", "1")) {
        flags |= CM2Cache::CACHE_FLAGS::CACHE_CLIP_PLANES;
    }

    if (flag("M2UseThreads", "multithread model animations", "1")) {
        flags |= CM2Cache::CACHE_FLAGS::CACHE_ANIMATION_THREADS;
    }

    if (flag("M2BatchDoodads", "combine doodads to reduce batch count", "1")) {
        flags |= CM2Cache::CACHE_FLAGS::CACHE_BATCH_DOODADS;
    }

    if (flag("M2BatchParticles", "combine particle emitters to reduce batch count", "1")) {
        flags |= CM2Cache::CACHE_FLAGS::CACHE_BATCH_PARTICLES;
    }

    if (M2RegisterGpuParticles()->m_intValue) {
        flags |= CM2Cache::CACHE_FLAGS::CACHE_GPU_PARTICLES;
    }

    if (M2RegisterGroupModels()->m_intValue) {
        flags |= CM2Cache::CACHE_FLAGS::CACHE_GROUP_MODELS;
    }

    if (flag("M2ForceAdditiveParticleSort", "force all particles to sort as though they were additive", "0")) {
        flags |= CM2Cache::CACHE_FLAGS::CACHE_FORCE_ADDITIVE_PARTICLE_SORT;
    }

    return flags | CM2Cache::CACHE_FLAGS::CACHE_GPU_SHADERS;
}

// The client's InitializeEngineCallback before InitializeClient.
void StartupInitializeServices() {
    STORM_ASSERT(EventIsContextInteractive());

    BaseInitializeContext();
    HeapUsageInitialize();
    AsyncFileReadInitialize(0, 100);
    TextureInitialize();
    ModelBlobLoad("world\\model.blob");

    if (SFile::IsStreamingMode()) {
        TextureLoadBlob("world\\liquid.tex");
    }

    ScrnInitialize(0);
    ConsoleScreenInitialize(nullptr);

    CVar* filtering = CVar::Register("textureFilteringMode", "Texture filtering mode", CVAR_FLAGS::CVAR_ARCHIVE, "1", CWorldParam::TextureFilteringCallback, CATEGORY_GRAPHICS, false, nullptr, false);
    CVar* cacheSize = CVar::Register("textureCacheSize", "Texture cache size in bytes", CVAR_FLAGS::CVAR_ARCHIVE, "32", nullptr, CATEGORY_GRAPHICS, false, nullptr, false);
    TextureSetCacheSize(cacheSize->m_intValue << 20);

    M2Initialize(GetModelCacheFlags(), 0);

    uint32_t mode = static_cast<uint32_t>(filtering->m_intValue);
    if (mode >= sizeof(s_textureFilterModes) / sizeof(s_textureFilterModes[0])) {
        mode = 1;
    }

    TextureSetFilterMode(s_textureFilterModes[mode]);
    TextureSetMaxAnisotropy(s_textureMaxAnisotropy[mode]);
}

// The client's DestroyEngineCallback after the game is destroyed.
void StartupDestroyServices() {
    STORM_ASSERT(EventIsContextInteractive());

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
}

