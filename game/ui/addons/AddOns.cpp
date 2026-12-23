#include "game/ui/addons/AddOns.h"
#include <cstdlib>
#include <cstring>
#include <malloc.h>
#include "engine/base/CDataStore.h"
#include "engine/base/Status.h"
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/console/ConsoleVar.h"
#include "engine/ui/script/FrameScript.h"
#include "engine/platform/OsFile.h"
#include "engine/storm/storm.h"
#include "engine/ui/xml/FrameXML.h"
#include "engine/ui/xml/LoadXML.h"
#include "engine/storm/crypto/MD5.h"
#include "third-party/lua-5.1/src/lua.h"
#include "game/app/Client.h"
#include "game/ui/addons/BannedAddOns.h"
#include "game/ui/framework/AddOns.h"
#include "game/network/client-services/ClientServices.h"
#include "third-party/zlib/zlib.h"
#include "game/ui/framework/Types.h"
#include "game/ui/input/UIBindings.h"
#include "game/extensions/Tables.h"

// Interface version this client accepts from .toc files, and the oldest one
// it still treats as compatible (inferred names).
static const uint32_t CODE_INTERFACE_VERSION = 30300;
static const uint32_t MIN_ADDON_INTERFACE_VERSION = 20000;

static const char* s_addOnLoadableTokens[12] = { "LOADABLE", "MISSING", "DISABLED", "BANNED", "CORRUPT", "INSECURE", "DEMAND_LOADED", "INTERFACE_VERSION", "INCOMPATIBLE", "SECURE", "INSECURE", "BANNED" };

static TSList<ADDONSTATELIST> s_addOnStates;

static TSHashTable<UIADDON, HASHKEY_STRI> s_addons;

static TSGrowableArray<const char*> s_addOnInfo;

static uint32_t s_dataInterfaceVersion;

static char s_addOnAccountName[1280];

static bool s_addOnsInitialized;

static void ReadDataInterfaceVersion() {
    void* data;

    if (!SFile::ReadFile(nullptr, "Interface\\FrameXML\\FrameXML.toc", &data, nullptr, 1, 1, nullptr)) {
        return;
    }

    const char* text = static_cast<const char*>(data);

    if (static_cast<uint8_t>(text[0]) == 0xEF && static_cast<uint8_t>(text[1]) == 0xBB && static_cast<uint8_t>(text[2]) == 0xBF) {
        text += 3;
    }

    char line[1024];

    do {
        SStrTokenize(&text, line, sizeof(line), "\r\n", nullptr);

        if (!*text) {
            break;
        }

        if (line[0] == '#' && line[1] == '#') {
            const char* value = &line[2];

            while (*value == ' ') {
                value++;
            }

            if (!SStrCmpI(value, "Interface: ", SStrLen("Interface: "))) {
                while (*value != ' ') {
                    value++;
                }

                while (*value == ' ') {
                    value++;
                }

                s_dataInterfaceVersion = SStrToUnsigned(value);
                break;
            }
        } else if (!line[0]) {
            break;
        }
    } while (*text);

    SFile::Unload(data);
}

uint32_t GetCodeInterfaceVersion() {
    return CODE_INTERFACE_VERSION;
}

uint32_t GetDataInterfaceVersion() {
    if (!s_dataInterfaceVersion) {
        ReadDataInterfaceVersion();
    }

    return s_dataInterfaceVersion;
}

char* AddOnUnloadableToken(UIADDON_LOADABLE_REASON reason, UIADDON_LOADABLE_REASON dependencyReason, char* buffer, uint32_t size) {
    if (reason) {
        SStrCopy(buffer, s_addOnLoadableTokens[reason], size);
    } else {
        SStrPrintf(buffer, size, "DEP_%s", s_addOnLoadableTokens[dependencyReason]);
    }

    return buffer;
}

const char* AddOnSecurityToken(UIADDON_SECURITY security) {
    return s_addOnLoadableTokens[UIADDON_SECURE + security];
}

static int32_t DeleteInterfaceAddOns(OS_FILE_DATA& data, void* param) {
    char path[260];
    SStrPrintf(path, sizeof(path), "%s%s\\%s.toc", "Interface\\AddOns\\", data.fileName, data.fileName);

    if (OsFileExists(path)) {
        SStrPrintf(path, sizeof(path), "%s%s", "Interface\\AddOns\\", data.fileName);

        char oldPath[260];
        SStrPrintf(oldPath, sizeof(oldPath), "%s.old", path);
        OsRemoveDirectoryRecurse(oldPath, 1);
        OsMoveFile(path, oldPath);
        *static_cast<bool*>(param) = true;
    }

    return 0;
}

void DeleteInterfaceFiles() {
    bool deleted = false;
    const char* directories[] = { "Interface\\GlueXML", "Interface\\FrameXML" };

    for (uint32_t i = 0; i < sizeof(directories) / sizeof(directories[0]); i++) {
        const char* directory = directories[i];

        if (OsDirectoryExists(directory)) {
            char oldPath[260];
            SStrPrintf(oldPath, sizeof(oldPath), "%s.old", directory);
            OsRemoveDirectoryRecurse(oldPath, 1);
            OsMoveFile(directory, oldPath);
            deleted = true;
        }
    }

    OsFileList("Interface\\AddOns\\", "Blizzard*", DeleteInterfaceAddOns, &deleted, 0);

    if (deleted) {
        SFile::RebuildHash();
    }
}

static void ReadPublicKey(bool* hasKey, uint8_t* key, const char* path) {
    *hasKey = false;
    memset(key, 0, 256);

    void* data;
    uint32_t size;

    if (!SFile::ReadFile(nullptr, path, &data, &size, 0, 1, nullptr)) {
        return;
    }

    if (size == 257) {
        *hasKey = *static_cast<uint8_t*>(data);
        memcpy(key, static_cast<uint8_t*>(data) + 1, 256);
    }

    SFile::Unload(data);
}

static void WritePublicKey(bool hasKey, const uint8_t* key, const char* path) {
    HOSFILE file = OsCreateFile(path, OS_GENERIC_WRITE, 0, OS_CREATE_ALWAYS, OS_FILE_ATTRIBUTE_NORMAL, OS_FILE_TYPE_ANY);

    if (file == HOSFILE_INVALID) {
        return;
    }

    uint32_t bytes;
    OsWriteFile(file, &hasKey, 1, &bytes);
    OsWriteFile(file, key, 256, &bytes);
    OsCloseFile(file);
}

static void ReadURL(const char* path, char** url) {
    void* data;

    if (!SFile::ReadFile(nullptr, path, &data, nullptr, 1, 1, nullptr)) {
        return;
    }

    char* value = SStrChr(static_cast<char*>(data), '=');

    if (value) {
        *url = SStrDupA(value + 1, __FILE__, __LINE__);

        for (char* end = *url + SStrLen(*url) - 1; end >= *url; end--) {
            if (*end != '\r' && *end != '\n' && *end != ' ') {
                break;
            }

            *end = '\0';
        }
    }

    SFile::Unload(data);
}

UIADDON::METADATA::~METADATA() {
    if (this->m_value) {
        SMemFree(this->m_value, __FILE__, __LINE__, 0);
    }
}

ADDONSTATELIST::~ADDONSTATELIST() {
    if (this->m_name) {
        SMemFree(this->m_name, __FILE__, __LINE__, 0);
    }

    this->m_states.Clear();
}

static void WriteURL(const char* path, const char* url) {
    if (!url || !*url) {
        OsDeleteFile(path);
        return;
    }

    HOSFILE file = OsCreateFile(path, OS_GENERIC_WRITE, 0, OS_CREATE_ALWAYS, OS_FILE_ATTRIBUTE_NORMAL, OS_FILE_TYPE_ANY);

    if (file == HOSFILE_INVALID) {
        return;
    }

    char text[1024];
    SStrPrintf(text, sizeof(text), "[InternetShortcut]\r\nURL=%s\r\n", url);

    uint32_t bytes;
    OsWriteFile(file, text, SStrLen(text), &bytes);
    OsCloseFile(file);
}

void UIADDON::LoadPublicKey() {
    char path[260];
    SStrPrintf(path, sizeof(path), "Interface\\AddOns\\%s\\%s.pub", this->m_key.m_str, this->m_key.m_str);
    ReadPublicKey(&this->m_hasPublicKey, this->m_publicKey, path);
}

void UIADDON::SavePublicKey() {
    const char* name = this->m_key.m_str;

    char path[260];
    SStrPrintf(path, sizeof(path), "Interface\\AddOns\\%s", name);

    if (!OsDirectoryExists(path)) {
        OsCreateDirectory(path, 1);
    }

    uint32_t length = SStrLen(path);
    SStrPrintf(&path[length], sizeof(path) - length, "\\%s.pub", name);
    WritePublicKey(this->m_hasPublicKey, this->m_publicKey, path);
}

void UIADDON::LoadURL() {
    char path[260];
    SStrPrintf(path, sizeof(path), "Interface\\AddOns\\%s\\%s.url", this->m_key.m_str, this->m_key.m_str);
    ReadURL(path, &this->m_url);
}

uint32_t GetNumAddOns() {
    return s_addOnInfo.Count();
}

const char* GetAddOnByIndex(uint32_t index) {
    if (index < s_addOnInfo.Count()) {
        return s_addOnInfo[index];
    }

    return nullptr;
}

void GetAddOnInfoRequest(CDataStore* msg) {
    if (!s_addons.m_fulllist.Head()) {
        return;
    }

    LoadBannedAddOns();

    CDataStore info;
    uint32_t count = 0;
    info.Put(static_cast<uint32_t>(0));

    for (UIADDON* addon = s_addons.m_fulllist.Head(); addon; addon = s_addons.m_fulllist.Next(addon)) {
        if (!addon->m_secure) {
            continue;
        }

        info.PutString(addon->m_key.m_str);
        info.Put(static_cast<uint8_t>(addon->m_hasPublicKey));
        info.Put(addon->m_hasPublicKey ? SCrcCompute(addon->m_publicKey, sizeof(addon->m_publicKey), nullptr, 7) : 0u);
        info.Put(addon->m_url && *addon->m_url ? SCrcCompute(addon->m_url, SStrLen(addon->m_url), nullptr, 7) : 0u);
        count++;
    }

    info.Set(0, count);
    info.Put(static_cast<uint32_t>(GetLatestBannedAddOnTimestamp()));

    uint32_t size = info.m_size;
    info.Finalize();
    msg->Put(info.m_size);

    void* data;
    info.GetDataInSitu(data, size);

    uint32_t compressedSize = compressBound(size);
    uint8_t* allocated = nullptr;
    uint8_t* buffer;

    if (compressedSize <= 0x2000) {
        buffer = static_cast<uint8_t*>(alloca(compressedSize));
    } else {
        allocated = static_cast<uint8_t*>(SMemAlloc(compressedSize, __FILE__, __LINE__, 0));
        buffer = allocated;
    }

    zlib_compress(buffer, &compressedSize, static_cast<const uint8_t*>(data), size, -1);
    msg->PutData(buffer, compressedSize);

    if (allocated) {
        SMemFree(allocated, __FILE__, __LINE__, 0);
    }
}

UIADDON::UIADDON() {
    this->m_loading = false;
    this->m_loaded = false;
    this->m_interfaceVersion = 0;
    this->m_revision = 0;
    this->m_secure = false;
    this->m_blizzard = false;
    this->m_signed = false;
    this->m_loadOnDemand = false;
    this->m_checkingLoadable = false;
    this->m_url = nullptr;
    this->m_numFiles = 0;
    this->m_status = UIADDON_SECURITY_INSECURE;
    this->m_enabledByDefault = true;
    this->m_outOfDate = false;
    this->m_hasPublicKey = false;
}

UIADDON::~UIADDON() {
    if (this->m_url) {
        SMemFree(this->m_url, __FILE__, __LINE__, 0);
    }

    for (uint32_t i = 0; i < this->m_optionalDeps.Count(); i++) {
        SMemFree(this->m_optionalDeps[i], __FILE__, __LINE__, 0);
    }

    this->m_optionalDeps.Clear();

    for (uint32_t i = 0; i < this->m_requiredDeps.Count(); i++) {
        SMemFree(this->m_requiredDeps[i], __FILE__, __LINE__, 0);
    }

    this->m_requiredDeps.Clear();

    for (uint32_t i = 0; i < this->m_loadWith.Count(); i++) {
        SMemFree(this->m_loadWith[i], __FILE__, __LINE__, 0);
    }

    this->m_loadWith.Clear();

    for (uint32_t i = 0; i < this->m_loadManagers.Count(); i++) {
        SMemFree(this->m_loadManagers[i], __FILE__, __LINE__, 0);
    }

    this->m_loadManagers.Clear();

    for (uint32_t i = 0; i < this->m_savedVariables.Count(); i++) {
        SMemFree(this->m_savedVariables[i], __FILE__, __LINE__, 0);
    }

    this->m_savedVariables.Clear();

    for (uint32_t i = 0; i < this->m_savedVariablesPerCharacter.Count(); i++) {
        SMemFree(this->m_savedVariablesPerCharacter[i], __FILE__, __LINE__, 0);
    }

    this->m_savedVariablesPerCharacter.Clear();
    this->m_loadWithMe.Clear();
    this->m_metadata.Clear();
}

const char* GetAddOnName(const char* name) {
    UIADDON* addon = s_addons.Ptr(name);

    if (addon) {
        return addon->m_key.m_str;
    }

    return nullptr;
}

const char* GetAddOnTitle(const char* name) {
    UIADDON* addon = s_addons.Ptr(name);

    if (addon) {
        UIADDON::METADATA* metadata = addon->m_metadata.Ptr("Title");

        if (metadata) {
            return metadata->m_value;
        }
    }

    return nullptr;
}

const char* GetAddOnNotes(const char* name) {
    UIADDON* addon = s_addons.Ptr(name);

    if (addon) {
        UIADDON::METADATA* metadata = addon->m_metadata.Ptr("Notes");

        if (metadata) {
            return metadata->m_value;
        }
    }

    return nullptr;
}

const char* GetAddOnMetadata(const char* name, const char* key) {
    UIADDON* addon = s_addons.Ptr(name);

    if (addon) {
        UIADDON::METADATA* metadata = addon->m_metadata.Ptr(key);

        if (metadata) {
            return metadata->m_value;
        }
    }

    return nullptr;
}

TSGrowableArray<char*>* GetAddonDeps(const char* name) {
    UIADDON* addon = s_addons.Ptr(name);

    if (addon) {
        return &addon->m_requiredDeps;
    }

    return nullptr;
}

static int32_t ComputeAddOnEnableState(const char* name) {
    UIADDON* addon = s_addons.Ptr(name);

    if (!addon) {
        return ADDON_ENABLE_STATE_DISABLED;
    }

    uint32_t total = 0;
    uint32_t enabled = 0;

    for (ADDONSTATELIST* list = s_addOnStates.Head(); list; list = s_addOnStates.Next(list)) {
        ADDONSTATE* state = list->m_states.Ptr(name);

        if (state) {
            total++;

            if (state->m_enabled) {
                enabled++;
            }
        }
    }

    if (!total) {
        return addon->m_enabledByDefault ? ADDON_ENABLE_STATE_ALL : ADDON_ENABLE_STATE_DISABLED;
    }

    if (!enabled) {
        return ADDON_ENABLE_STATE_DISABLED;
    }

    return enabled < total ? ADDON_ENABLE_STATE_SOME : ADDON_ENABLE_STATE_ALL;
}

bool IsAddOnLoadOnDemand(const char* name) {
    UIADDON* addon = s_addons.Ptr(name);

    if (addon) {
        return addon->m_loadOnDemand;
    }

    return false;
}

bool IsAddOnLoading(const char* name) {
    UIADDON* addon = s_addons.Ptr(name);

    if (addon) {
        return addon->m_loading;
    }

    return false;
}

bool IsAddOnLoaded(const char* name) {
    UIADDON* addon = s_addons.Ptr(name);

    if (addon) {
        return addon->m_loaded;
    }

    return false;
}

void ClearAddOnEnableState(const char* character) {
    ADDONSTATELIST* list = s_addOnStates.Head();

    while (!TSList<ADDONSTATELIST, TSGetLink<ADDONSTATELIST> >::IsEnd(list)) {
        ADDONSTATELIST* next = s_addOnStates.RawNext(list);

        if (!character || !SStrCmpI(character, list->m_name, STORM_MAX_STR)) {
            s_addOnStates.DeleteNode(list);

            if (character) {
                break;
            }
        }

        list = next;
    }
}

void ShutdownAddOns() {
    if (!s_addOnsInitialized) {
        return;
    }

    s_addons.InternalClear(0);
    s_addOnInfo.Clear();
    s_addOnStates.Clear();
    s_addOnsInitialized = false;
}

static int32_t QSortAddOns(const void* a, const void* b) {
    const char* name1 = *static_cast<const char* const*>(a);
    const char* name2 = *static_cast<const char* const*>(b);

    const char* title1 = nullptr;
    UIADDON* addon1 = s_addons.Ptr(name1);

    if (addon1) {
        UIADDON::METADATA* title = addon1->m_metadata.Ptr("Title");
        title1 = title ? title->m_value : nullptr;
    }

    const char* title2 = nullptr;
    UIADDON* addon2 = s_addons.Ptr(name2);

    if (addon2) {
        UIADDON::METADATA* title = addon2->m_metadata.Ptr("Title");
        title2 = title ? title->m_value : nullptr;
    }

    if (!title1) {
        title1 = name1;
    }

    if (!title2) {
        title2 = name2;
    }

    return SStrCmpI(title1, title2, STORM_MAX_STR);
}

void SetAddOnInfoRequest(CDataStore* msg) {
    for (UIADDON* addon = s_addons.m_fulllist.Head(); addon; addon = s_addons.m_fulllist.Next(addon)) {
        if (!addon->m_secure) {
            continue;
        }

        uint8_t state;
        msg->Get(state);
        msg->Get(reinterpret_cast<uint8_t&>(addon->m_hasPublicKey));

        if (addon->m_hasPublicKey) {
            uint8_t hasKeyData;
            msg->Get(hasKeyData);

            if (hasKeyData) {
                msg->GetData(addon->m_publicKey, sizeof(addon->m_publicKey));
                addon->SavePublicKey();
            }

            uint32_t revision;
            msg->Get(revision);

            if (revision > addon->m_revision) {
                addon->m_outOfDate = true;
            }
        }

        uint8_t hasUrl;
        msg->Get(hasUrl);

        if (hasUrl) {
            char url[256];
            msg->GetString(url, sizeof(url));

            if (addon->m_url) {
                SMemFree(addon->m_url, __FILE__, __LINE__, 0);
            }

            addon->m_url = SStrDupA(url, __FILE__, __LINE__);

            char path[260];
            SStrPrintf(path, sizeof(path), "Interface\\AddOns\\%s\\%s.url", addon->m_key.m_str, addon->m_key.m_str);
            WriteURL(path, addon->m_url);
        }

        addon->m_status = UIADDON_SECURITY_INSECURE;
        addon->m_signed = false;

        if (state == ADDON_INFO_STATE_BLIZZARD) {
            addon->m_blizzard = true;
        } else {
            addon->m_blizzard = false;

            if (state == ADDON_INFO_STATE_BANNED) {
                addon->m_status = UIADDON_SECURITY_BANNED;
                continue;
            }
        }

        const char* name = addon->m_key.m_str;
        char toc[260];
        char bindings[260];
        SStrPrintf(toc, sizeof(toc), "Interface\\AddOns\\%s\\%s.toc", name, name);
        SStrPrintf(bindings, sizeof(bindings), "Interface\\AddOns\\%s\\Bindings.xml", name);

        int32_t result = FrameXML_CheckSignature(toc, bindings, addon->m_hasPublicKey ? addon->m_publicKey : nullptr, addon->m_digest);

        if (result == XML_SIGNATURE_MODIFIED) {
            addon->m_signed = true;
        } else if (result == XML_SIGNATURE_VALID) {
            addon->m_status = UIADDON_SECURITY_SECURE;
        }
    }

    uint32_t count = msg->heldCount<uint32_t>(44);

    for (uint32_t i = 0; i < count; i++) {
        BannedAddOnCache cache;
        cache.m_id = msg->read<decltype(cache.m_id)>();
        msg->GetData(cache.m_nameMd5, sizeof(cache.m_nameMd5));
        msg->GetData(cache.m_versionMd5, sizeof(cache.m_versionMd5));
        cache.m_lastModified = msg->read<uint32_t>();
        cache.m_flags = msg->read<decltype(cache.m_flags)>();

        BannedAddOnCache* registered = RegisterBannedAddOn(cache.m_id, nullptr, nullptr);

        if (registered) {
            *registered = cache;
        }
    }

    SaveBannedAddOns();

    for (UIADDON* addon = s_addons.m_fulllist.Head(); addon; addon = s_addons.m_fulllist.Next(addon)) {
        const char* name = addon->m_key.m_str;
        UIADDON::METADATA* version = addon->m_metadata.Ptr("Version");

        if (IsBannedAddOn(name, version ? version->m_value : nullptr)) {
            addon->m_status = UIADDON_SECURITY_BANNED;
        }
    }

    DestroyBannedAddOns();

    s_addOnInfo.SetCount(0);

    for (UIADDON* addon = s_addons.m_fulllist.Head(); addon; addon = s_addons.m_fulllist.Next(addon)) {
        if (!addon->m_blizzard) {
            *s_addOnInfo.New() = addon->m_key.m_str;
        }
    }

    qsort(s_addOnInfo.m_data, s_addOnInfo.Count(), sizeof(const char*), QSortAddOns);
}

int32_t GetAddOnEnableState(const char* name, const char* character, bool compute) {
    UIADDON* addon = s_addons.Ptr(name);

    if (!addon) {
        return ADDON_ENABLE_STATE_DISABLED;
    }

    uint32_t total = 0;
    uint32_t enabled = 0;

    for (ADDONSTATELIST* list = s_addOnStates.Head(); list; list = s_addOnStates.Next(list)) {
        if (character && SStrCmpI(list->m_name, character, STORM_MAX_STR)) {
            continue;
        }

        bool state = false;
        ADDONSTATE* addonState = list->m_states.Ptr(name);

        if (addonState) {
            state = addonState->m_enabled;
        } else if (compute) {
            switch (ComputeAddOnEnableState(name)) {
                case ADDON_ENABLE_STATE_DISABLED:
                    state = false;
                    break;

                case ADDON_ENABLE_STATE_SOME:
                    state = addon->m_enabledByDefault;
                    break;

                case ADDON_ENABLE_STATE_ALL:
                    state = true;
                    break;
            }
        } else {
            state = addon->m_enabledByDefault;
        }

        total++;

        if (state) {
            enabled++;
        }

        if (character) {
            break;
        }
    }

    if (!total) {
        return addon->m_enabledByDefault ? ADDON_ENABLE_STATE_ALL : ADDON_ENABLE_STATE_DISABLED;
    }

    if (!enabled) {
        return ADDON_ENABLE_STATE_DISABLED;
    }

    return enabled < total ? ADDON_ENABLE_STATE_SOME : ADDON_ENABLE_STATE_ALL;
}

bool IsAddOnLoadable(const char* name, bool demandLoad, UIADDON_LOADABLE_REASON& reason, UIADDON_LOADABLE_REASON& dependencyReason, const char* character) {
    UIADDON* addon = s_addons.Ptr(name);

    if (!addon) {
        reason = UIADDON_MISSING;
        return false;
    }

    if (addon->m_checkingLoadable) {
        return true;
    }

    if (!GetAddOnEnableState(name, character, true)) {
        reason = UIADDON_DISABLED;
        return false;
    }

    if (addon->m_status == UIADDON_SECURITY_BANNED) {
        reason = UIADDON_BANNED;
        return false;
    }

    if (addon->m_signed) {
        reason = UIADDON_CORRUPT;
        return false;
    }

    if (addon->m_interfaceVersion < MIN_ADDON_INTERFACE_VERSION) {
        reason = UIADDON_INCOMPATIBLE;
        return false;
    }

    if (addon->m_interfaceVersion != CODE_INTERFACE_VERSION) {
        reason = UIADDON_INTERFACE_VERSION;

        if (g_checkAddonVersionVar->m_intValue) {
            return false;
        }
    }

    reason = UIADDON_LOADABLE;

    bool loadable = true;
    addon->m_checkingLoadable = true;

    for (uint32_t i = 0; i < addon->m_requiredDeps.Count(); i++) {
        if (!IsAddOnLoading(addon->m_requiredDeps[i]) && !IsAddOnLoadable(addon->m_requiredDeps[i], true, dependencyReason, dependencyReason, character)) {
            loadable = false;
            break;
        }
    }

    addon->m_checkingLoadable = false;

    if (!loadable) {
        return false;
    }

    if (!demandLoad && addon->m_loadOnDemand) {
        reason = UIADDON_DEMAND_LOADED;
        return false;
    }

    return true;
}

uint32_t LoadAddOnFileCount() {
    uint32_t count = 0;

    for (UIADDON* addon = s_addons.m_fulllist.Head(); addon; addon = s_addons.m_fulllist.Next(addon)) {
        if (addon->m_loadOnDemand) {
            continue;
        }

        UIADDON_LOADABLE_REASON reason;
        UIADDON_LOADABLE_REASON dependencyReason;
        bool managed = false;

        for (uint32_t i = 0; i < addon->m_loadManagers.Count(); i++) {
            if (IsAddOnLoadable(addon->m_loadManagers[i], false, reason, dependencyReason, ClientServices::GetCharacterName())) {
                managed = true;
                break;
            }
        }

        if (!managed && IsAddOnLoadable(addon->m_key.m_str, false, reason, dependencyReason, ClientServices::GetCharacterName())) {
            count += addon->m_numFiles;
        }
    }

    return count;
}

void UIADDON::SetMetadata(const char* key, const char* value) {
    UIADDON::METADATA* metadata = this->m_metadata.Ptr(key);

    if (!metadata) {
        metadata = this->m_metadata.New(key, 0, 0);
    }

    if (metadata->m_value) {
        SMemFree(metadata->m_value, __FILE__, __LINE__, 0);
    }

    metadata->m_value = SStrDupA(value, __FILE__, __LINE__);
}

static void LoadAddOnMetadata(UIADDON* addon, const char* line) {
    const char* end = line;
    const char* locale = nullptr;

    while (*end) {
        if (*end == '-') {
            locale = end + 1;
        } else if (*end == ':') {
            break;
        }

        end++;
    }

    const char* keyEnd = end;

    if (locale) {
        uint32_t i;

        for (i = 0; i < 9; i++) {
            if (!SStrCmpI(locale, s_iniLocaleNames[i], 4)) {
                break;
            }
        }

        if (i < 9) {
            if (i != s_locale) {
                return;
            }

            keyEnd = locale - 1;
        }
    }

    while (keyEnd > line && keyEnd[-1] == ' ') {
        keyEnd--;
    }

    while (*end == ':' || *end == ' ') {
        end++;
    }

    uint32_t len = keyEnd - line;
    STORM_ASSERT(len > 0);
    char* key = static_cast<char*>(alloca(len + 1));
    memcpy(key, line, len);
    key[len] = '\0';

    addon->SetMetadata(key, end);
}

bool LoadAddOn(const char* name, bool demandLoad, CStatus* status) {
    UIADDON* addon = s_addons.Ptr(name);

    if (!addon) {
        return false;
    }

    if (addon->m_loading) {
        return true;
    }

    const char* addonName = addon->m_key.m_str;
    UIADDON_LOADABLE_REASON reason;
    UIADDON_LOADABLE_REASON dependencyReason;

    if (!IsAddOnLoadable(addonName, demandLoad, reason, dependencyReason, ClientServices::GetCharacterName())) {
        return false;
    }

    addon->m_loading = true;

    for (uint32_t i = 0; i < addon->m_optionalDeps.Count(); i++) {
        LoadAddOn(addon->m_optionalDeps[i], true, status);
    }

    for (uint32_t i = 0; i < addon->m_requiredDeps.Count(); i++) {
        if (!LoadAddOn(addon->m_requiredDeps[i], true, status)) {
            addon->m_loading = false;
            return false;
        }
    }

    {
        FrameScript_GetContext();
        const char* savedTaint = lua_tainted;

        if (++lua_taintexpected && !lua_taintedclosure) {
            lua_tainted = addon->m_status != UIADDON_SECURITY_SECURE ? addonName : nullptr;
        }

        const char* savedTag = lua_gctag;
        lua_gctag = addon->m_status != UIADDON_SECURITY_SECURE ? addonName : nullptr;

        CStatus addonStatus;
        MD5_CTX md5;
        MD5Init(&md5);

        char path[260];
        SStrPrintf(path, sizeof(path), "Interface\\AddOns\\%s\\%s.toc", addonName, addonName);
        lua_State* L = FrameScript_GetContext();
        lua_createtable(L, 0, 0);
        ExtensionTables::InterfaceLoad(EXT_INTERFACE_ADDON, false, path, addonName);
        FrameXML_CreateFrames(path, addonName, &md5, &addonStatus);
        ExtensionTables::InterfaceLoad(EXT_INTERFACE_ADDON, true, path, addonName);
        lua_settop(L, -2);

        SStrPrintf(path, sizeof(path), "Interface\\AddOns\\%s\\Bindings.xml", addonName);

        if (SFile::FileExistsEx(path, 1)) {
            CGUIBindings::s_bindings->Load(path, &md5, &addonStatus);
        }

        SStrPrintf(path, sizeof(path), "WTF\\Account\\%s\\SavedVariables\\%s.lua", s_addOnAccountName, addonName);

        if (SFile::FileExistsEx(path, 1)) {
            FrameScript_LoadVariables(path, &addonStatus);
        }

        SStrPrintf(path, sizeof(path), "WTF\\Account\\%s\\%s\\%s\\SavedVariables\\%s.lua", s_addOnAccountName, ClientServices::GetSelectedRealmName(), ClientServices::GetCharacterName(), addonName);

        if (SFile::FileExistsEx(path, 1)) {
            FrameScript_LoadVariables(path, &addonStatus);
        }

        if (FrameXML_GetDebugLevel() > 0 || addonStatus.m_highestSeverity > STATUS_INFO) {
            addonStatus.Prepend(STATUS_INFO, "Loading add-on %s", addonName);
        }

        status->Add(addonStatus);

        uint8_t digest[16];
        MD5Final(digest, &md5);

        if (addon->m_status == UIADDON_SECURITY_SECURE && memcmp(addon->m_digest, digest, sizeof(digest))) {
            ClientPostClose(MSG_FRAMEXML_UI_CORRUPT);
        }

        lua_gctag = savedTag;

        if (lua_taintexpected && !lua_taintedclosure) {
            lua_tainted = savedTaint;
        }

        if (--lua_taintexpected <= 0) {
            lua_taintexpected = 0;
        }
    }

    addon->m_loaded = true;
    FrameScript_SignalEvent(SCRIPT_EVENT_ADDON_LOADED, "%s", addonName);

    for (uint32_t i = 0; i < addon->m_loadWithMe.Count(); i++) {
        LoadAddOn(addon->m_loadWithMe[i]->m_key.m_str, demandLoad, status);
    }

    return true;
}

void LoadAddOns(CStatus* status) {
    for (UIADDON* addon = s_addons.m_fulllist.Head(); addon; addon = s_addons.m_fulllist.Next(addon)) {
        for (uint32_t i = 0; i < addon->m_loadManagers.Count(); i++) {
            if (LoadAddOn(addon->m_loadManagers[i], false, status)) {
                addon->m_loadOnDemand = true;
                break;
            }
        }

        if (!addon->m_loadOnDemand) {
            LoadAddOn(addon->m_key.m_str, false, status);
        }
    }
}

static void LoadAddOnInfo(const char* name) {
    if (s_addons.Ptr(name)) {
        return;
    }

    char path[260];
    SStrPrintf(path, sizeof(path), "Interface\\AddOns\\%s\\%s.toc", name, name);

    void* data;

    if (!SFile::ReadFile(nullptr, path, &data, nullptr, 1, 1, nullptr)) {
        return;
    }

    const char* toc = static_cast<const char*>(data);

    if (static_cast<uint8_t>(toc[0]) == 0xEF && static_cast<uint8_t>(toc[1]) == 0xBB && static_cast<uint8_t>(toc[2]) == 0xBF) {
        toc += 3;
    }

    UIADDON* addon = s_addons.New(name, 0, 0);
    addon->SetMetadata("Title", name);
    addon->m_numFiles = FrameXML_GuessNumFiles(toc);

    char line[1024];

    while (true) {
        SStrTokenize(&toc, line, sizeof(line), "\r\n", nullptr);

        if (line[0] == '#' && line[1] == '#') {
            char* p = &line[2];

            while (*p == ' ') {
                p++;
            }

            if (!SStrCmpI(p, "Interface:", SStrLen("Interface:"))) {
                if (*p != ':') {
                    do {
                        p++;
                    } while (*p != ':');

                    p++;
                }

                while (*p == ':' || *p == ' ') {
                    p++;
                }

                addon->m_interfaceVersion = SStrToUnsigned(p);
            } else if (!SStrCmpI(p, "Title", 5) || !SStrCmpI(p, "Notes", 5) || !SStrCmpI(p, "Author", 6) || !SStrCmpI(p, "Version", 7) || !SStrCmpI(p, "X-", 2)) {
                LoadAddOnMetadata(addon, p);
            } else if (!SStrCmpI(p, "Revision:", SStrLen("Revision:"))) {
                if (*p != ':') {
                    do {
                        p++;
                    } while (*p != ':');

                    p++;
                }

                while (*p == ':' || *p == ' ') {
                    p++;
                }

                addon->m_revision = SStrToUnsigned(p);
            } else if (!SStrCmpI(p, "OptionalDep", SStrLen("OptionalDep"))) {
                while (*p && *p != ':') {
                    p++;
                }

                if (*p == ':') {
                    const char* list = p + 1;
                    char token[260];

                    do {
                        SStrTokenize(&list, token, sizeof(token), " ,", nullptr);

                        if (!token[0]) {
                            break;
                        }

                        *addon->m_optionalDeps.New() = SStrDupA(token, __FILE__, __LINE__);
                    } while (*list);
                }
            } else if (!SStrCmpI(p, "RequiredDep", SStrLen("RequiredDep")) || !SStrCmpI(p, "Dep", SStrLen("Dep"))) {
                while (*p && *p != ':') {
                    p++;
                }

                if (*p == ':') {
                    const char* list = p + 1;
                    char token[260];

                    do {
                        SStrTokenize(&list, token, sizeof(token), " ,", nullptr);

                        if (!token[0]) {
                            break;
                        }

                        *addon->m_requiredDeps.New() = SStrDupA(token, __FILE__, __LINE__);
                    } while (*list);
                }
            } else if (!SStrCmpI(p, "LoadWith:", SStrLen("LoadWith:"))) {
                while (*p && *p != ':') {
                    p++;
                }

                if (*p == ':') {
                    const char* list = p + 1;
                    char token[260];

                    do {
                        SStrTokenize(&list, token, sizeof(token), " ,", nullptr);

                        if (!token[0]) {
                            break;
                        }

                        *addon->m_loadWith.New() = SStrDupA(token, __FILE__, __LINE__);
                    } while (*list);
                }
            } else if (!SStrCmpI(p, "LoadManagers:", SStrLen("LoadManagers:"))) {
                while (*p && *p != ':') {
                    p++;
                }

                if (*p == ':') {
                    const char* list = p + 1;
                    char token[260];

                    do {
                        SStrTokenize(&list, token, sizeof(token), " ,", nullptr);

                        if (!token[0]) {
                            break;
                        }

                        *addon->m_loadManagers.New() = SStrDupA(token, __FILE__, __LINE__);
                    } while (*list);
                }
            } else if (!SStrCmpI(p, "SavedVariables:", SStrLen("SavedVariables:"))) {
                while (*p != ':') {
                    p++;
                }

                const char* list = p + 1;
                char token[260];

                do {
                    SStrTokenize(&list, token, sizeof(token), " ,", nullptr);

                    if (!token[0]) {
                        break;
                    }

                    *addon->m_savedVariables.New() = SStrDupA(token, __FILE__, __LINE__);
                } while (*list);
            } else if (!SStrCmpI(p, "SavedVariablesPerCharacter:", SStrLen("SavedVariablesPerCharacter:"))) {
                while (*p != ':') {
                    p++;
                }

                const char* list = p + 1;
                char token[260];

                do {
                    SStrTokenize(&list, token, sizeof(token), " ,", nullptr);

                    if (!token[0]) {
                        break;
                    }

                    *addon->m_savedVariablesPerCharacter.New() = SStrDupA(token, __FILE__, __LINE__);
                } while (*list);
            } else if (!SStrCmpI(p, "DefaultState:", SStrLen("DefaultState:"))) {
                if (*p != ':') {
                    do {
                        p++;
                    } while (*p != ':');

                    p++;
                }

                while (*p == ':' || *p == ' ') {
                    p++;
                }

                if (!SStrCmpI(p, "enabled", STORM_MAX_STR)) {
                    addon->m_enabledByDefault = true;
                }

                if (!SStrCmpI(p, "disabled", STORM_MAX_STR)) {
                    addon->m_enabledByDefault = false;
                }
            } else if (!SStrCmpI(p, "LoadOnDemand:", SStrLen("LoadOnDemand:"))) {
                if (*p != ':') {
                    do {
                        p++;
                    } while (*p != ':');

                    p++;
                }

                while (*p == ':' || *p == ' ') {
                    p++;
                }

                addon->m_loadOnDemand = StringToBOOL(p) != 0;
            } else if (!SStrCmpI(p, "Secure:", SStrLen("Secure:"))) {
                if (*p != ':') {
                    do {
                        p++;
                    } while (*p != ':');

                    p++;
                }

                while (*p == ':' || *p == ' ') {
                    p++;
                }

                addon->m_secure = StringToBOOL(p) != 0;
            }
        }

        if (!line[0] || !*toc) {
            break;
        }
    }

    SFile::Unload(data);

    if (addon->m_secure) {
        addon->LoadPublicKey();
        addon->LoadURL();
    }
}

static int32_t EnumAddOnsArchive(const char* fileName, void* param) {
    const char* extension = SStrChrR(const_cast<char*>(fileName), '.');

    if (!extension || SStrCmpI(extension, ".toc", STORM_MAX_STR)) {
        return 1;
    }

    char name[260];
    SStrCopy(name, fileName + SStrLen("Interface\\AddOns\\"), sizeof(name));

    for (char* p = name; *p; p++) {
        if (*p == '\\' || *p == '/') {
            *p = '\0';
            break;
        }
    }

    LoadAddOnInfo(name);

    return 1;
}

static int32_t EnumAddOnsDisk(OS_FILE_DATA& data, void* param) {
    if ((data.flags & OS_FILE_ATTRIBUTE_DIRECTORY) && data.fileName[0] != '.') {
        LoadAddOnInfo(data.fileName);
    }

    return 0;
}

void InitializeAddOns() {
    ListInterfaceArchive("Interface\\AddOns\\", EnumAddOnsArchive, nullptr);
    OsFileList("Interface\\AddOns\\", "*", EnumAddOnsDisk, nullptr, 0);

    for (UIADDON* addon = s_addons.m_fulllist.Head(); addon; addon = s_addons.m_fulllist.Next(addon)) {
        for (uint32_t i = 0; i < addon->m_loadWith.Count(); i++) {
            UIADDON* target = s_addons.Ptr(addon->m_loadWith[i]);

            if (target) {
                *target->m_loadWithMe.New() = addon;
            }
        }
    }
}

void InitializeAddOns(const char* accountName) {
    ShutdownAddOns();
    SStrCopy(s_addOnAccountName, accountName, sizeof(s_addOnAccountName));
    InitializeAddOns();
    s_addOnsInitialized = true;
}

void SetAddOnEnableState(const char* name, const char* character, int32_t state) {
    bool enabled = state != 0;

    for (ADDONSTATELIST* list = s_addOnStates.Head(); list; list = s_addOnStates.Next(list)) {
        if (character && SStrCmpI(list->m_name, character, STORM_MAX_STR)) {
            continue;
        }

        ADDONSTATE* addonState = list->m_states.Ptr(name);

        if (addonState) {
            if (enabled != addonState->m_enabled) {
                addonState->m_enabled = enabled;
                list->m_dirty = true;
            }
        } else {
            addonState = list->m_states.New(name, 0, 0);
            addonState->m_enabled = enabled;
            list->m_dirty = true;
        }

        if (character) {
            break;
        }
    }
}

void LoadAddOnEnableState(const char* character) {
    if (!character) {
        for (ADDONSTATELIST* list = s_addOnStates.Head(); !TSList<ADDONSTATELIST, TSGetLink<ADDONSTATELIST> >::IsEnd(list); list = s_addOnStates.RawNext(list)) {
            LoadAddOnEnableState(list->m_name);
        }

        return;
    }

    ADDONSTATELIST* list = s_addOnStates.Head();

    while (!TSList<ADDONSTATELIST, TSGetLink<ADDONSTATELIST> >::IsEnd(list)) {
        if (!SStrCmpI(character, list->m_name, STORM_MAX_STR)) {
            list->m_dirty = false;
            list->m_states.InternalClear(0);
            break;
        }

        list = s_addOnStates.RawNext(list);
    }

    if (TSList<ADDONSTATELIST, TSGetLink<ADDONSTATELIST> >::IsEnd(list)) {
        list = s_addOnStates.NewNode(TSLIST_LINK_BEFORE, 0, SMEM_FLAG_ZEROMEMORY);
        list->m_name = SStrDupA(character, __FILE__, __LINE__);
    }

    char path[260];
    SStrPrintf(path, sizeof(path), "WTF\\Account\\%s\\%s\\%s\\AddOns.txt", s_addOnAccountName, ClientServices::GetSelectedRealmName(), character);

    void* data;

    if (!SFile::ReadFile(nullptr, path, &data, nullptr, 1, 1, nullptr)) {
        SStrPrintf(path, sizeof(path), "WTF\\Account\\%s\\AddOns.txt", s_addOnAccountName);

        if (!SFile::ReadFile(nullptr, path, &data, nullptr, 1, 1, nullptr)) {
            return;
        }

        list->m_dirty = true;
    }

    const char* cursor = static_cast<const char*>(data);
    char line[1024];

    while (true) {
        SStrTokenize(&cursor, line, sizeof(line), "\r\n\"", nullptr);

        if (!*cursor) {
            break;
        }

        char* separator = line;

        while (*separator && *separator != ':') {
            separator++;
        }

        if (*separator == ':') {
            *separator = '\0';

            const char* value = separator + 1;

            while (*value == ' ') {
                value++;
            }

            if (*value) {
                bool enabled = SStrCmpI(value, "disabled", STORM_MAX_STR) != 0;
                ADDONSTATE* state = list->m_states.Ptr(line);

                if (!state) {
                    state = list->m_states.New(line, 0, 0);
                }

                state->m_enabled = enabled;
            }
        }

        if (!line[0] || !*cursor) {
            break;
        }
    }

    SFile::Unload(data);
}

void UnloadAddOns() {
    BOOL changed = 0;
    char path[260];
    SStrPrintf(path, sizeof(path), "WTF\\Account\\%s\\SavedVariables", s_addOnAccountName);

    if (!OsDirectoryExists(path)) {
        OsCreateDirectory(path, 1);
    }

    SStrPrintf(path, sizeof(path), "WTF\\Account\\%s\\%s\\%s\\SavedVariables", s_addOnAccountName, ClientServices::GetSelectedRealmName(), ClientServices::GetCharacterName());

    if (!OsDirectoryExists(path)) {
        OsCreateDirectory(path, 1);
    }

    for (UIADDON* addon = s_addons.m_fulllist.Head(); addon; addon = s_addons.Next(addon)) {
        if (!addon->m_loading) {
            continue;
        }

        SStrPrintf(path, sizeof(path), "WTF\\Account\\%s\\SavedVariables\\%s.lua", s_addOnAccountName, addon->m_key.m_str);

        if (addon->m_savedVariables.Count()) {
            if (OsFileExists(path)) {
                char backup[260];
                SStrCopy(backup, path, sizeof(backup));
                SStrPack(backup, ".bak", sizeof(backup));
                OsMoveFile(path, backup);
            } else {
                changed = 1;
            }

            HOSFILE file = OsCreateFile(path, OS_GENERIC_WRITE, 0, OS_CREATE_ALWAYS, OS_FILE_ATTRIBUTE_NORMAL, OS_FILE_TYPE_ANY);

            if (file != HOSFILE_INVALID) {
                FrameScript_GetContext();
                const char* savedTaint = lua_tainted;

                if (++lua_taintexpected && !lua_taintedclosure) {
                    lua_tainted = nullptr;
                }

                for (uint32_t i = 0; i < addon->m_savedVariables.Count(); i++) {
                    const char* name = addon->m_savedVariables.m_data[i];

                    if (!name || !*name) {
                        continue;
                    }

                    const char* c = name;

                    while (*c < 0 || (*c >= '0' && *c <= '9') || (*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || *c == '_') {
                        if (!*++c) {
                            FrameScript_PrintVariable(file, name);
                            break;
                        }
                    }
                }

                uint32_t written;
                OsWriteFile(file, "\r\n", 2, &written);
                OsCloseFile(file);

                if (lua_taintexpected && !lua_taintedclosure) {
                    lua_tainted = savedTaint;
                }

                if (--lua_taintexpected <= 0) {
                    lua_taintexpected = 0;
                }
            }
        } else if (OsFileExists(path)) {
            OsDeleteFile(path);
            changed = 1;
        }

        SStrPrintf(path, sizeof(path), "WTF\\Account\\%s\\%s\\%s\\SavedVariables\\%s.lua", s_addOnAccountName, ClientServices::GetSelectedRealmName(), ClientServices::GetCharacterName(), addon->m_key.m_str);

        if (addon->m_savedVariablesPerCharacter.Count()) {
            if (OsFileExists(path)) {
                char backup[260];
                SStrCopy(backup, path, sizeof(backup));
                SStrPack(backup, ".bak", sizeof(backup));
                OsMoveFile(path, backup);
            } else {
                changed = 1;
            }

            HOSFILE file = OsCreateFile(path, OS_GENERIC_WRITE, 0, OS_CREATE_ALWAYS, OS_FILE_ATTRIBUTE_NORMAL, OS_FILE_TYPE_ANY);

            if (file != HOSFILE_INVALID) {
                FrameScript_GetContext();
                const char* savedTaint = lua_tainted;

                if (++lua_taintexpected && !lua_taintedclosure) {
                    lua_tainted = nullptr;
                }

                for (uint32_t i = 0; i < addon->m_savedVariablesPerCharacter.Count(); i++) {
                    const char* name = addon->m_savedVariablesPerCharacter.m_data[i];

                    if (!name || !*name) {
                        continue;
                    }

                    const char* c = name;

                    while (*c < 0 || (*c >= '0' && *c <= '9') || (*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || *c == '_') {
                        if (!*++c) {
                            FrameScript_PrintVariable(file, name);
                            break;
                        }
                    }
                }

                uint32_t written;
                OsWriteFile(file, "\r\n", 2, &written);
                OsCloseFile(file);

                if (lua_taintexpected && !lua_taintedclosure) {
                    lua_tainted = savedTaint;
                }

                if (--lua_taintexpected <= 0) {
                    lua_taintexpected = 0;
                }
            }
        } else {
            if (OsFileExists(path)) {
                OsDeleteFile(path);
                changed = 1;
            }

            SStrPrintf(path, sizeof(path), "WTF\\Account\\%s\\%s\\SavedVariables\\%s.lua", s_addOnAccountName, ClientServices::GetCharacterName(), addon->m_key.m_str);

            if (OsFileExists(path)) {
                OsDeleteFile(path);
                changed = 1;
            }
        }

        addon->m_loading = false;
        addon->m_loaded = false;
    }

    if (changed) {
        SFile::RebuildHash();
    }
}

UIADDON_SECURITY GetAddOnSecurity(const char* name) {
    UIADDON* addon = s_addons.Ptr(name);

    if (addon) {
        return addon->m_status;
    }

    return UIADDON_SECURITY_INSECURE;
}

void SaveAddOnEnableState() {
    int32_t created = 0;

    for (ADDONSTATELIST* list = s_addOnStates.Head(); list; list = s_addOnStates.Next(list)) {
        if (!list->m_dirty) {
            continue;
        }

        list->m_dirty = false;
        char path[260];
        SStrPrintf(path, sizeof(path), "WTF\\Account\\%s\\%s\\%s", s_addOnAccountName, ClientServices::GetSelectedRealmName(), list->m_name);

        if (!OsDirectoryExists(path)) {
            OsCreateDirectory(path, 1);
        }

        SStrPack(path, "\\AddOns.txt", sizeof(path));

        if (!created) {
            created = !OsFileExists(path);
        }

        HOSFILE file = OsCreateFile(path, OS_GENERIC_WRITE, 0, OS_CREATE_ALWAYS, OS_FILE_ATTRIBUTE_NORMAL, OS_FILE_TYPE_ANY);

        if (file == HOSFILE_INVALID) {
            continue;
        }

        for (ADDONSTATE* state = list->m_states.m_fulllist.Head(); state; state = list->m_states.Next(state)) {
            char line[1024];
            SStrPrintf(line, sizeof(line), "%s: %s\r\n", state->m_key.m_str, state->m_enabled ? "enabled" : "disabled");
            uint32_t written;
            OsWriteFile(file, line, SStrLen(line), &written);
        }

        OsCloseFile(file);
    }

    if (created) {
        SFile::RebuildHash();
    }
}

bool IsAddonVersionCheckEnabled() {
    return g_checkAddonVersionVar->m_intValue != 0;
}

void SetAddonVersionCheck(BOOL enable) {
    if (enable) {
        g_checkAddonVersionVar->Set("1", true, false, false, true);
    } else {
        g_checkAddonVersionVar->Set("0", true, false, false, true);
    }
}

const char* GetAddOnURL(const char* name) {
    UIADDON* addon = s_addons.Ptr(name);

    if (!addon) {
        return nullptr;
    }

    const char* url = addon->m_url;

    if (!url || !*url || addon->m_status == UIADDON_SECURITY_BANNED) {
        return nullptr;
    }

    return url;
}

bool IsAddOnUpdateAvailable(const char* name) {
    UIADDON* addon = s_addons.Ptr(name);
    return addon ? addon->m_outOfDate : false;
}
