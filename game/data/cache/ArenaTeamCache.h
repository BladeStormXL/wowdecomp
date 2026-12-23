#ifndef WOW_SOURCE_OBJECT_ARENATEAMCACHE_H
#define WOW_SOURCE_OBJECT_ARENATEAMCACHE_H

#include <cstddef>
#include <cstdint>

class CDataStore;

class ArenaTeamCache {
    public:
    static const uint32_t s_cacheVersion = 1;

    int32_t m_id;
    char m_name[96];
    uint32_t m_type;
    uint32_t m_backgroundColor;
    uint32_t m_emblemStyle;
    uint32_t m_emblemColor;
    uint32_t m_borderStyle;
    uint32_t m_borderColor;

    void Pack(CDataStore* msg);
    void Unpack(CDataStore* msg);
};

#endif
