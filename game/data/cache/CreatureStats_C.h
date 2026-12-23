#pragma once

#include <cstddef>
#include <cstdint>
#include "game/data/cache/CreatureStats.h"

class CreatureStats_C : public CreatureStats {
    public:
    static const uint32_t s_cacheVersion = 1;

    ~CreatureStats_C() override;
};
