#pragma once

#include <cstddef>
#include <cstdint>

class CDataStore;

class ItemNameCache_C {
    public:
    static const uint32_t s_cacheVersion = 1;

    char* m_name;
    uint32_t m_inventoryType;

    ~ItemNameCache_C();
    void Pack(CDataStore* msg);
    void Unpack(CDataStore* msg);
};
