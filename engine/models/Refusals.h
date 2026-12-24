#pragma once

#include <cstdint>
#include <cstdlib>

/// Debug feature: the n an environment variable says, 0 without it. Reading it is slow: once a pass, not once a model.
inline uint32_t RefusedEvery([[maybe_unused]] const char* variable) {
#ifdef WOWDECOMP_DEBUG_FEATURES
    const char* const value = getenv(variable);
    return value ? strtoul(value, nullptr, 10) : 0;
#else
    return 0;
#endif
}

/// Whether a number is refused when each n-th is; none for 0.
inline bool IsNthRefused(uint32_t every, uint32_t number) {
    return every && number % every == every - 1;
}

/**
 * Debug feature: refuses each n-th of what is counted, where an environment variable says n. These ways out are otherwise taken only
 * for some textures, or when the memory of the card is full.
 */
inline bool IsRefused(const char* variable, uint32_t number) {
    return IsNthRefused(RefusedEvery(variable), number);
}
