#pragma once

#include <cstdint>
#include <cstdlib>

/**
 * Debug feature: refuses each n-th of what is counted, where an environment variable says n. These ways out are otherwise taken only
 * for some textures, or when the memory of the card is full.
 */
inline bool IsRefused([[maybe_unused]] const char* variable, [[maybe_unused]] uint32_t number) {
#ifdef WOWDECOMP_DEBUG_FEATURES
    const char* const value = getenv(variable);
    const uint32_t every = value ? strtoul(value, nullptr, 10) : 0;
    return every && number % every == every - 1;
#else
    return false;
#endif
}
