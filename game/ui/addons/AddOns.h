#ifndef WOW_SOURCE_UIUTIL_ADDONS_H
#define WOW_SOURCE_UIUTIL_ADDONS_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/stpl.h"
#include "game/ui/input/Types.h"

class CDataStore;

// GetAddOnEnableState result (GlueXML AddonList.lua: "disabled, enabled for some, enabled for all").
enum ADDON_ENABLE_STATE : int32_t {
    ADDON_ENABLE_STATE_DISABLED = 0,
    ADDON_ENABLE_STATE_SOME = 1,
    ADDON_ENABLE_STATE_ALL = 2,
};

struct UIADDON : public TSHashObject<UIADDON, HASHKEY_STRI> {
    struct METADATA : public TSHashObject<UIADDON::METADATA, HASHKEY_STRI> {
        char* m_value;

        ~METADATA();
    };

    bool m_loading;
    bool m_loaded;
    uint8_t unused_001A[2];
    uint32_t m_interfaceVersion;
    uint32_t m_revision;
    UIADDON_SECURITY m_status;
    bool m_secure;
    bool m_blizzard;
    bool m_signed;
    bool m_enabledByDefault;
    bool m_loadOnDemand;
    bool m_checkingLoadable;
    uint8_t unused_002E[2];
    char* m_url;
    uint32_t m_numFiles;
    TSGrowableArray<char*> m_optionalDeps;
    TSGrowableArray<char*> m_requiredDeps;
    TSGrowableArray<char*> m_loadWith;
    TSGrowableArray<char*> m_loadManagers;
    TSGrowableArray<char*> m_savedVariables;
    TSGrowableArray<char*> m_savedVariablesPerCharacter;
    TSGrowableArray<UIADDON*> m_loadWithMe;
    TSHashTable<UIADDON::METADATA, HASHKEY_STRI> m_metadata;
    bool m_outOfDate;
    bool m_hasPublicKey;
    uint8_t m_publicKey [256];
    uint8_t m_digest[18];

    UIADDON();
    ~UIADDON();
    void LoadPublicKey();
    void LoadURL();
    void SavePublicKey();
    void SetMetadata(const char* key, const char* value);
};

struct ADDONSTATE : public TSHashObject<ADDONSTATE, HASHKEY_STRI> {
    bool m_enabled;
};

struct ADDONSTATELIST : public TSLinkedNode<ADDONSTATELIST> {
    char* m_name;
    bool m_dirty;
    uint8_t unused_000D[3];
    TSHashTable<ADDONSTATE, HASHKEY_STRI> m_states;

    ~ADDONSTATELIST();
};

void DeleteInterfaceFiles();
void GetAddOnInfoRequest(CDataStore* msg);
void SetAddOnInfoRequest(CDataStore* msg);

#endif
