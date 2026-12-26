#pragma once

#include <cstdint>

/**
 * What becomes of the grass on the card when there is no memory for it: for how long nothing is asked for again, and how many plants are kept
 * from then on. It counts and knows nothing else; the times are in milliseconds and may start again at 0.
 */
class GrassRoom {
public:
    /// The plants that are kept as long as none is refused: more than all around the eye has at the highest settings, 7 MB on the card.
    static constexpr uint32_t MOST_PLANTS = 1u << 18;
    /// How long nothing is asked for after a first refusal, or once plants went to make room: the card is done with them after a few frames.
    static constexpr uint32_t SHORT_HOLD = 100;
    /// The same when it refuses again and nothing could go: twice as long each time, up to the last.
    static constexpr uint32_t FIRST_HOLD = 30000;
    static constexpr uint32_t LONGEST_HOLD = 600000;

    /// Whether nothing is to be asked for now.
    bool IsHeld(uint32_t now);
    /// Whether what is held is the view itself: not even the plants that are there can be drawn. As IsHeld found it.
    bool IsViewHeld() const { return this->m_isViewHeld; }
    /// The plants to keep at most, those of the view with them. Once some were refused it is less than the card had then, so that those out of
    /// view go before the next refusal, but always more than a view that leaves room for others has.
    uint32_t MostPlants(uint32_t inView) const;

    /// The card has no room for more than the plants that are kept. isAnyGone: others were let go for it.
    void RefusePlants(uint32_t now, uint32_t kept, bool isAnyGone);
    /// It has none for what draws the view.
    void RefuseView(uint32_t now);
    /// Plants went during a hold: it ends soon.
    void Shorten(uint32_t now);
    /// A view was drawn: its next refusal is a first one again. isWhole: with all its plants, so that the next refusal of plants is one too.
    void Accept(uint32_t now, bool isWhole);
    /// The card has nothing of the former memory any more, so what is known about its size is void.
    void ForgetLimit() { this->m_limit = 0; }

private:
    void Hold(uint32_t now, bool isLong);

    /// The plants the card had when it refused others. 0: it never did.
    uint32_t m_limit = 0;
    uint32_t m_heldUntil = 0;
    /// The last long hold, 0 for none since all was right.
    uint32_t m_heldFor = 0;
    bool m_isHeld = false;
    bool m_isViewHeld = false;
    /// Refused since they were last accepted.
    bool m_arePlantsRefused = false;
    bool m_isViewRefused = false;
};
