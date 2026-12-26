#include "engine/graphics/device/ScreenFogLevel.h"

#include <algorithm>
#include <array>

namespace Modern = ModernPrograms;

namespace {

/// The most a level has of each.
struct Level {
    uint32_t gridWidth;
    uint32_t gridHeight;
    Modern::FogScreenFilter filter;
    bool blends;
    bool bodyShadows;
};

/// By graphicsComputeEffects. The number of slices is that of Modern::FogSlices.
constexpr std::array<Level, 5> LEVELS = { {
    { 160, 90, Modern::FogScreenFilter::Linear, false, false },
    { 160, 90, Modern::FogScreenFilter::Linear, false, false },
    { 160, 90, Modern::FogScreenFilter::CubicAcross, true, true },
    { 240, 135, Modern::FogScreenFilter::CubicFifth, true, true },
    { 240, 135, Modern::FogScreenFilter::CubicFifth, true, true },
} };

} // namespace

Modern::FogSettings FogAtLevel(const Modern::FogSettings& wished, uint32_t level) {
    Modern::FogSettings settings = wished;
    settings.graphicsComputeEffects = std::min(wished.graphicsComputeEffects, level);
    const Level& most = LEVELS[std::min<size_t>(settings.graphicsComputeEffects, LEVELS.size() - 1)];
    settings.gridWidth = std::min(settings.gridWidth, most.gridWidth);
    settings.gridHeight = std::min(settings.gridHeight, most.gridHeight);
    settings.screenFilter = std::min(settings.screenFilter, most.filter);
    settings.blend = most.blends ? settings.blend : Modern::FogBlend::Off;
    settings.bodyShadows = settings.bodyShadows && most.bodyShadows;
    return settings;
}

void ScreenFogLevel::Ask(const Modern::FogSettings& wished, uint32_t width, uint32_t height) {
    if (wished == this->m_wished && width == this->m_width && height == this->m_height) {
        return;
    }

    this->m_wished = wished;
    this->m_width = width;
    this->m_height = height;
    this->Forget();
}

void ScreenFogLevel::Forget() {
    this->m_level = this->m_most = this->m_wished.graphicsComputeEffects;
    this->m_wait = {};
}

uint32_t ScreenFogLevel::HighestWithin(const ScreenFogMemory& memory, uint32_t percent) const {
    const uint64_t others = memory.used - std::min(memory.used, memory.held);
    uint32_t level = this->m_most;

    while (level > 0 && memory.budget && others + Modern::FogPictureBytes(this->SettingsAt(level), this->m_width, this->m_height) > memory.budget / 100 * percent) {
        level--;
    }

    return level;
}

uint32_t ScreenFogLevel::Higher(const ScreenFogMemory& memory) const {
    return memory.isShort ? this->m_level : std::max(this->m_level, this->HighestWithin(memory, 80));
}

void ScreenFogLevel::Take(uint32_t level, Time now) {
    this->m_level = std::min(level, this->m_wished.graphicsComputeEffects);
    this->m_wait = this->IsLess() ? std::clamp(this->m_wait * 2, FIRST_WAIT, LONGEST_WAIT) : std::chrono::milliseconds();
    this->m_next = now + this->m_wait;
}

void ScreenFogLevel::Refuse(Time now) {
    this->m_most = this->m_level > 0 ? this->m_level - 1 : 0;
    this->Take(this->m_most, now);
}
