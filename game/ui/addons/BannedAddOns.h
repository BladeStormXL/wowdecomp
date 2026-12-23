#ifndef WOW_SOURCE_UIUTIL_BANNEDADDONS_H
#define WOW_SOURCE_UIUTIL_BANNEDADDONS_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/stpl.h"

class BannedAddOnCache {
    public:
    int32_t m_id;
    uint8_t m_nameMd5[16];
    uint8_t m_versionMd5[16];
    int32_t m_lastModified;
    int32_t m_flags; // BANNED_ADDON_FLAGS

    BannedAddOnCache();
    BannedAddOnCache& operator=(const BannedAddOnCache& source);
};

struct _BANNEDADDON : public TSHashObject<_BANNEDADDON, HASHKEY_NONE> {
    BannedAddOnCache m_cache;
    int32_t m_fromDB;
};

struct _BANNEDADDONLOADNODE : public TSLinkedNode<_BANNEDADDONLOADNODE> {
    BannedAddOnCache m_cache;
};

void DestroyBannedAddOns();
BannedAddOnCache* FindBannedAddOn(const char* name, const char* version);
int32_t GetLatestBannedAddOnTimestamp();
bool IsBannedAddOn(const char* name, const char* version);
int32_t LoadBannedAddOns();
BannedAddOnCache* RegisterBannedAddOn(int32_t id, const int32_t* lastModified, int32_t* updated);
int32_t SaveBannedAddOns();

#endif
