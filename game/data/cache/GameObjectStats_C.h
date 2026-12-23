#pragma once

#include <cstddef>
#include <cstdint>
#include "game/data/cache/GameObjectStats.h"

class CDataStore;

class GameObjectStats_C : public GameObjectStats {
    public:
    static const uint32_t s_cacheVersion = 1;

    void Unpack(CDataStore* msg);
};
