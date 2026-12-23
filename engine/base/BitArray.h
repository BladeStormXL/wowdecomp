#pragma once

#include <cstdint>

class CBitArray {
    public:
    char* m_array;
    uint32_t m_size;
    bool m_ownsArray;

    CBitArray();
    ~CBitArray();
    int32_t Get(uint32_t bitIdx) const;
    void Set(uint32_t bitIdx, bool value);
    void SetRawData(char* data, uint32_t size, bool owned);
};
