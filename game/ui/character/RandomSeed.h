#ifndef WOW_SOURCE_GAME_GAMECLIENT_RANDOMSEED_H
#define WOW_SOURCE_GAME_GAMECLIENT_RANDOMSEED_H

#include <cstdint>

struct _RandomSeed {
    uint32_t m_mem[256];
    uint32_t m_rsl[256];
    uint32_t m_a;
    uint32_t m_b;
    int32_t m_count;
};

void InitializeRandomSeed(_RandomSeed* seed, uint32_t value);
uint32_t GetRandomValue(uint32_t max, _RandomSeed* seed);

#endif
