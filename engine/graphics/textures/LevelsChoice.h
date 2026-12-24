#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

// How much each texture has to do without while video memory is short: numbers in, numbers out, for a test to give it any card.

/**
 * A texture at one look at the memory.
 */
struct LevelsCandidate {
    /// The most levels a texture lacks.
    static constexpr uint32_t MOST_DROPPED = 7;

    /// The bytes it fills without its largest level, its two largest and so on, from [0] with all of them.
    std::array<uint32_t, MOST_DROPPED + 1> bytes = {};
    /// Its largest side with all its levels.
    uint32_t side = 0;
    /// For how many milliseconds no draw has used it.
    uint32_t idle = 0;
    /// It has not been used for long enough to leave.
    bool unused = false;
    /// How many levels it lacks now, and how many LevelsChoice::Choose wants it to lack.
    uint8_t lacks = 0;
    uint8_t wanted = 0;
};

/**
 * Chooses how many of its largest levels each texture has to lack to fit in the room there is.
 *
 * Those not in use leave first, the longest unused before the others, down to KEPT_SIDE. When that is not enough, those in use share
 * the largest side that fits, never under USED_SIDE: they are few, and a smaller one would spoil the picture for little memory. The
 * room may be too small even so.
 */
class LevelsChoice {
    public:
    /// The largest side a texture keeps in any case: what it is drawn with until the others are back.
    static constexpr uint32_t KEPT_SIDE = 64;
    /// The same for a texture in use.
    static constexpr uint32_t USED_SIDE = 256;
    /// Without use for this long, in milliseconds, a texture may leave.
    static constexpr uint32_t UNUSED_MS = 10000;
    /// The same while more is in use than the budget: the system then moves memory out of the card itself, which costs more than a
    /// texture that comes back.
    static constexpr uint32_t UNUSED_OVER_MS = 2500;
    /// Back within this time, it left too early.
    static constexpr uint32_t SOON_MS = 60000;
    /// How many times the time without use may double.
    static constexpr uint8_t MOST_PATIENCE = 4;
    /// The room has to be too small for this long before those in use lose levels, and one look tells of no more than the second.
    static constexpr uint32_t TIGHT_MS = 2000;
    static constexpr uint32_t LOOK_MS = 500;

    static bool IsUnused(uint32_t idle, uint8_t patience, bool isOver) { return idle > (isOver ? UNUSED_OVER_MS : UNUSED_MS) << patience; }
    /// How many levels a texture has above a side.
    static uint32_t LevelsAbove(uint32_t side, uint32_t limit);

    /// Starts a look: the textures are added next, and then chosen from.
    void Begin();
    void Add(const LevelsCandidate& candidate);
    /**
     * Sets LevelsCandidate::wanted of all those added.
     *
     * @param room  the bytes they may fill
     * @param clock  in milliseconds; it may wrap
     * @param hasFocus  without it, those in use keep what they have: the system takes memory from a window that is not in front, and
     *                  gives it back with the focus
     */
    void Choose(uint64_t room, uint32_t clock, bool hasFocus);
    /// There is room for all of them, without a look at each.
    void ChooseAll(uint32_t clock);
    std::span<const LevelsCandidate> Candidates() const { return this->m_candidates; }

    /// Whether those in use lack levels, and what a texture of this side then goes without.
    bool IsLimited() const { return this->m_limit != NO_LIMIT; }
    uint32_t LevelsOf(uint32_t side) const { return this->IsLimited() ? LevelsAbove(side, this->m_limit) : 0; }

    private:
    static constexpr uint32_t NO_LIMIT = UINT32_MAX;

    uint64_t Needed(uint32_t limit) const;
    /// The limit went up too early not long ago: it stays where it is, whatever the room.
    bool Waits(uint32_t clock) const { return this->m_lowered && clock - *this->m_lowered < this->m_wait; }
    uint32_t ChooseLimit(uint64_t room, uint32_t clock, bool hasFocus);
    void SetLimit(uint32_t limit, uint32_t clock);

    std::vector<LevelsCandidate> m_candidates;
    /// The bytes of those in use under a limit of USED_SIDE, twice USED_SIDE and so on, of the others at KEPT_SIDE, and of all when whole.
    std::array<uint64_t, LevelsCandidate::MOST_DROPPED + 1> m_used = {};
    uint64_t m_unused = 0;
    uint64_t m_whole = 0;
    uint32_t m_largest = USED_SIDE;

    /// The largest side of those in use, a power of two.
    uint32_t m_limit = NO_LIMIT;
    /// When it last went up, unless it went down since, and when it last went down.
    std::optional<uint32_t> m_raised;
    std::optional<uint32_t> m_lowered;
    /// How long it then stays down: twice as long each time it had gone up too early.
    uint32_t m_wait = 0;
    /// The last look at which the room was too small for it, and for how long it has been.
    std::optional<uint32_t> m_tightLook;
    uint32_t m_tight = 0;
};
