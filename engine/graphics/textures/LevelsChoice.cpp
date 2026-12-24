#include "engine/graphics/textures/LevelsChoice.h"
#include <algorithm>
#include <bit>

uint32_t LevelsChoice::LevelsAbove(uint32_t side, uint32_t limit) {
    uint32_t levels = 0;

    while (levels < LevelsCandidate::MOST_DROPPED && side >> levels > limit) {
        levels++;
    }

    return levels;
}

void LevelsChoice::Begin() {
    this->m_candidates.clear();
    this->m_used = {};
    this->m_unused = 0;
    this->m_whole = 0;
    this->m_largest = USED_SIDE;
}

void LevelsChoice::Add(const LevelsCandidate& candidate) {
    this->m_candidates.push_back(candidate);
    this->m_whole += candidate.bytes[0];
    this->m_largest = std::max(this->m_largest, candidate.side);

    if (candidate.unused) {
        this->m_unused += candidate.bytes[LevelsAbove(candidate.side, KEPT_SIDE)];
        return;
    }

    for (uint32_t i = 0; i < this->m_used.size(); i++) {
        this->m_used[i] += candidate.bytes[LevelsAbove(candidate.side, USED_SIDE << i)];
    }
}

uint64_t LevelsChoice::Needed(uint32_t limit) const {
    const uint32_t step = static_cast<uint32_t>(std::bit_width(limit / USED_SIDE)) - 1;
    return this->m_used[std::min<size_t>(step, this->m_used.size() - 1)] + this->m_unused;
}

uint32_t LevelsChoice::ChooseLimit(uint64_t room, uint32_t clock, bool hasFocus) {
    const uint32_t largest = std::bit_ceil(this->m_largest);
    const uint32_t current = std::min(this->m_limit, largest);
    uint32_t limit = this->Waits(clock) ? current : largest;

    // A larger limit has to leave a part of the room free, or it would be lowered again at once.
    while (limit > USED_SIDE && this->Needed(limit) > (limit > current ? room / 10 * 9 : room)) {
        limit /= 2;
    }

    if (limit >= current || !hasFocus) {
        this->m_tightLook.reset();
        this->m_tight = 0;
        limit = std::max(limit, current);
    } else {
        if (this->m_tightLook) {
            this->m_tight += std::min(clock - *this->m_tightLook, LOOK_MS);
        }

        this->m_tightLook = clock;
        limit = this->m_tight < TIGHT_MS ? current : limit;
    }

    if (limit != current) {
        this->SetLimit(limit == largest ? NO_LIMIT : limit, clock);
    }

    return limit;
}

void LevelsChoice::SetLimit(uint32_t limit, uint32_t clock) {
    if (limit < this->m_limit) {
        if (this->m_raised && clock - *this->m_raised < SOON_MS) {
            this->m_wait = std::clamp(this->m_wait * 2, UNUSED_MS, SOON_MS);
        } else if (!this->m_lowered || clock - *this->m_lowered > SOON_MS) {
            this->m_wait = 0;
        }

        // It counts once, however many steps follow.
        this->m_raised.reset();
        this->m_lowered = clock;
    } else if (limit > this->m_limit) {
        this->m_raised = clock;
    }

    this->m_limit = limit;
}

void LevelsChoice::ChooseAll(uint32_t clock) {
    this->m_tightLook.reset();
    this->m_tight = 0;
    this->SetLimit(NO_LIMIT, clock);

    for (LevelsCandidate& candidate : this->m_candidates) {
        candidate.wanted = 0;
    }
}

void LevelsChoice::Choose(uint64_t room, uint32_t clock, bool hasFocus) {
    /// Those not in use, by the seconds since their last use: closer than that no look tells.
    constexpr uint32_t AGES = 256;

    if (this->m_whole <= room / 10 * 9 && !this->Waits(clock)) {
        this->ChooseAll(clock);
        return;
    }

    const uint32_t limit = this->ChooseLimit(room, clock, hasFocus);
    std::array<uint64_t, AGES> ages = {};
    const auto age = [](const LevelsCandidate& candidate) { return std::min(candidate.idle / 1000, AGES - 1); };
    // What it keeps when it does not leave, and what that takes beside the levels all keep. What left does not come back before it is used.
    const auto stays = [&](const LevelsCandidate& candidate) { return std::max<uint32_t>(LevelsAbove(candidate.side, limit), candidate.lacks); };
    const auto more = [&](const LevelsCandidate& candidate) -> uint64_t {
        const uint32_t kept = candidate.bytes[LevelsAbove(candidate.side, KEPT_SIDE)];
        return std::max(candidate.bytes[stays(candidate)], kept) - kept;
    };

    for (const LevelsCandidate& candidate : this->m_candidates) {
        if (candidate.unused) {
            ages[age(candidate)] += more(candidate);
        }
    }

    const uint64_t needed = this->Needed(limit);
    uint64_t free = room - std::min(room, needed);
    uint32_t oldest = 0;

    // Those of one age stay together, but for the age only a part of which fits.
    while (oldest < AGES && ages[oldest] <= free) {
        free -= ages[oldest++];
    }

    for (LevelsCandidate& candidate : this->m_candidates) {
        uint32_t wanted = LevelsAbove(candidate.side, limit);

        if (candidate.unused) {
            const uint64_t bytes = age(candidate) == oldest ? more(candidate) : 0;
            const bool fits = age(candidate) <= oldest && bytes <= free;
            free -= fits ? bytes : 0;
            wanted = fits ? stays(candidate) : LevelsAbove(candidate.side, KEPT_SIDE);
        }

        candidate.wanted = static_cast<uint8_t>(wanted);
    }
}
