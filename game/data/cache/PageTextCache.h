#pragma once

#include <cstddef>
#include <cstdint>

class CDataStore;

class PageTextCache {
    public:
    char* m_text;
    uint32_t m_nextPage;

    virtual ~PageTextCache();

    void Pack(CDataStore* msg);
};

class PageTextCache_C : public PageTextCache {
    public:
    static const uint32_t s_cacheVersion = 1;

    void Unpack(CDataStore* msg);
};
