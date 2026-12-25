#pragma once

#include <cstdint>
#include <vector>
#include "engine/math/C3Vector.h"
#include "game/entities/objects/WGUID.h"

struct SpellVisualEventRow;
struct SpellVisualKitModelAttachRow;
struct SpellVisualMissileRow;
struct SpellVisualRow;

/**
 * What the newer visuals of a unit have still to do: the box of its entity for them, beside the one of its effects.
 * A unit has none while nothing waits. It points at the rows of the tables and holds no effect: the models are in the
 * list of effects of the object they are on, and a missile finds its own there by its tag. The box goes with the
 * entity, and what waited in it then never happens.
 */
struct RunningNewerVisuals {
    /// A start or an end put off: by the delay of an event, or by the delay of one model of a kit.
    struct Later {
        uint32_t due = 0; ///< on the clock of the frames, in milliseconds
        bool end = false;
        const SpellVisualRow* visual = nullptr;
        const SpellVisualEventRow* event = nullptr;
        const SpellVisualKitModelAttachRow* attach = nullptr; ///< this model alone, null: the whole kit
        uint32_t spellId = 0;
        WOWGUID caster{};
        WOWGUID target{};
        bool hasPlace = false;
        C3Vector place;
        WOWGUID transport{};
    };

    /// Whom the spell reached when a missile lands.
    struct Struck {
        WOWGUID guid{};
        bool missed = false;
        bool reflected = false; ///< missed, and sent back at the caster
        int32_t reason = 0;     ///< MISS_REASON, when it was missed
    };

    /// A missile in flight from this unit.
    struct Flight {
        uint32_t tag = 0; ///< the tag of the effect that is its model, 0: it has none
        const SpellVisualRow* visual = nullptr;
        const SpellVisualMissileRow* missile = nullptr;
        uint32_t spellId = 0;
        WOWGUID target{}; ///< whom it follows, none: it flies to a place
        C3Vector from;
        C3Vector to;
        uint32_t start = 0;
        uint32_t duration = 0;
        bool leads = false;         ///< the first missile of a set: what happens on arrival happens with it
        bool flightOfCast = false;  ///< it starts and ends what the cast shows once for its flight
        bool impactOfCast = false;  ///< its impact shows what the cast shows once for its impact
        std::vector<Struck> struck; ///< on whom it has an impact
    };

    /// A channel of this unit: whom it started on, for its end.
    struct Channel {
        uint32_t spellId = 0;
        WOWGUID target{};
    };

    std::vector<Later> later;
    std::vector<Flight> flights;
    std::vector<Channel> channels;

    bool HoldsNone() const {
        return this->later.empty() && this->flights.empty() && this->channels.empty();
    }
};
