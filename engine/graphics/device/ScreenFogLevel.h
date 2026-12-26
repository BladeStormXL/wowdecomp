#pragma once

#include <chrono>
#include <cstdint>
#include "engine/graphics/device/modern-programs/ScreenFog.h"

/**
 * The settings of the lit fog at a level of graphicsComputeEffects: the slices, and with fewer of them wider cells, a plainer filter and
 * at the lowest nothing that costs more than the fog itself.
 *
 * @param wished  what the player asks for. What a level would raise stays as it is
 */
ModernPrograms::FogSettings FogAtLevel(const ModernPrograms::FogSettings& wished, uint32_t level);

/** What the card has for the pictures of the fog. */
struct ScreenFogMemory {
    uint64_t used = 0;
    /// 0 when the card does not say: it is asked for the pictures then.
    uint64_t budget = 0;
    /// What the pictures of now take of `used`: they go before others come.
    uint64_t held = 0;
    /// The client gives memory back until a good part of the budget is free again.
    bool isShort = false;
};

/**
 * Chooses the level the lit fog is drawn at: the one that is asked for, or the highest below it whose pictures have room. With less than
 * what is asked for it looks again after a while, each time after a longer one, and never goes down by itself once the pictures are there.
 * It does not go up into the memory others are giving back.
 */
class ScreenFogLevel {
    public:
    using Time = std::chrono::steady_clock::time_point;

    /// The first wait before it looks for more again, and the longest: each is twice the one before.
    static constexpr std::chrono::milliseconds FIRST_WAIT = std::chrono::seconds(1);
    static constexpr std::chrono::milliseconds LONGEST_WAIT = std::chrono::seconds(30);

    /// What is wished for. Another wish or screen starts at the top again.
    void Ask(const ModernPrograms::FogSettings& wished, uint32_t width, uint32_t height);
    /// The next view starts at the top again.
    void Forget();

    /// The settings at the level that is taken now. Without fog when there is no room for any.
    ModernPrograms::FogSettings Settings() const { return this->SettingsAt(this->m_level); }
    ModernPrograms::FogSettings SettingsAt(uint32_t level) const { return FogAtLevel(this->m_wished, level); }
    uint32_t Level() const { return this->m_level; }
    bool IsLess() const { return this->m_level < this->m_wished.graphicsComputeEffects; }
    /// The highest level up to the one that is wished for whose pictures have room, 0 for none.
    uint32_t Fitting(const ScreenFogMemory& memory) const { return this->HighestWithin(memory, 90); }
    /// The same for who goes up: the level of now while the memory is short, or where a higher one would leave less free than ends a shortage.
    uint32_t Higher(const ScreenFogMemory& memory) const;
    /// Whether to look for a higher level again.
    bool IsTime(Time now) const { return this->IsLess() && now >= this->m_next; }
    /// Takes a level. Below the one that is wished for the wait starts, longer than the one before.
    void Take(uint32_t level, Time now);
    /// The pictures of the level that is taken could not be made though they looked to have room: the next below, and no more until Forget.
    void Refuse(Time now);

    private:
    /// With the pictures of the level no more than this part of the budget is in use.
    uint32_t HighestWithin(const ScreenFogMemory& memory, uint32_t percent) const;

    ModernPrograms::FogSettings m_wished;
    uint32_t m_width = 0;
    uint32_t m_height = 0;
    uint32_t m_level = 0;
    /// The highest that was not refused.
    uint32_t m_most = 0;
    std::chrono::milliseconds m_wait = {};
    Time m_next;
};
