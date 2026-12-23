#ifndef WOW_SOURCE_GAME_GAMECLIENT_PETNAMECACHE_H
#define WOW_SOURCE_GAME_GAMECLIENT_PETNAMECACHE_H

#include <cstddef>
#include <cstdint>
#include "game/data/names/Types.h"

class CDataStore;

class PetNameCache {
    public:
    static const uint32_t s_cacheVersion = 1;

    struct DeclinedNames {
        char m_names[NUM_DECLENSIONS][96];
    };

    char m_name[80];
    PetNameCache::DeclinedNames* m_declinedNames;
    uint32_t m_petNumber;
    uint32_t m_timestamp;

    PetNameCache();
    ~PetNameCache();
    PetNameCache& operator=(const PetNameCache& source);
    void Pack(CDataStore* msg);
    void Unpack(CDataStore* msg);
};

#endif
