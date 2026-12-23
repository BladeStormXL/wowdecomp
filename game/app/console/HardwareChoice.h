#ifndef GAME_APP_CONSOLE_HARDWARE_CHOICE_H
#define GAME_APP_CONSOLE_HARDWARE_CHOICE_H

#include <cstdint>
#include <vector>

/**
 * The choices of a first start that depend on the computer, apart from what reads the computer, so that they can be
 * checked with the values of any other one.
 */
namespace HardwareChoice {
    /**
     * @param rates the refresh rates the screen has at the size asked for
     * @return the rate nearest to the one asked for, the higher of two as near; 0 when the screen gives none
     */
    inline uint32_t NearestRefreshRate(const std::vector<uint32_t>& rates, uint32_t asked) {
        uint32_t nearest = 0;
        uint32_t nearestGap = UINT32_MAX;

        for (const uint32_t rate : rates) {
            const uint32_t gap = rate > asked ? rate - asked : asked - rate;

            if (gap < nearestGap || (gap == nearestGap && rate > nearest)) {
                nearest = rate;
                nearestGap = gap;
            }
        }

        return nearest;
    }

    /**
     * Whether the first settings are the low ones of the two the processor chooses between. The name of a processor
     * gives the speed it is sold at, which says little: a recent laptop sold at 1.1 GHz runs at three times that. Only a
     * computer with fewer than four processors, none sold at more than 1.5 GHz, is slow; an unknown speed is not.
     *
     * @param megahertz the speed the processor is sold at, 0 when unknown
     */
    inline bool IsSlowProcessor(uint32_t processors, uint32_t megahertz) {
        return processors < 4 && megahertz != 0 && megahertz <= 1500;
    }
}

#endif
