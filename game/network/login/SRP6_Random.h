#ifndef WOW_SOURCE_WOWSERVICES_SRP6_RANDOM_H
#define WOW_SOURCE_WOWSERVICES_SRP6_RANDOM_H

#include <cstddef>
#include <cstdint>

class SRP6_Random {
    public:
    uint8_t m_randkey1 [20];
    uint8_t m_randkey2 [20];
    uint8_t m_randpool [20];
    uint32_t m_inpool;

    SRP6_Random(const void* seed, uint32_t seedLength);
    void GenerateRandomBytes(uint8_t* data, uint32_t size);
};

#endif
