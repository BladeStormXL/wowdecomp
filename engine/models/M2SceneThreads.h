#pragma once

#include <cstdint>
#include "engine/base/Jobs.h"
#include "engine/models/M2Cache.h"
#include "engine/models/M2Scene.h"

/** Runs a loop on the threads of Jobs, or on this one when the player turned them off for the models. */
template <class F>
void CM2Scene::ForModels(uint32_t count, uint32_t grain, F&& func) {
    if (this->m_cache->m_flags & CM2Cache::CACHE_FLAGS::CACHE_ANIMATION_THREADS) {
        Jobs::For(count, grain, func);
    } else if (count) {
        func(0, count);
    }
}
