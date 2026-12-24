#pragma once

#include <array>
#include <cstdint>
#include <span>
#include "engine/graphics/device/modern-programs/Ground.h"

namespace DayNight {

struct LightState;

} // namespace DayNight

/** The fogs of a place, the one with the largest share first: what ModernPrograms::GroundFrame::fogs takes. */
struct GroundFogList {
    std::array<ModernPrograms::GroundFog, ModernPrograms::GROUND_MIXED_FOGS> fogs;
    /// At least 1.
    uint32_t count = 0;

    /// Points into the list: the list has to live as long as it is read.
    std::span<const ModernPrograms::GroundFog> View() const& { return std::span(this->fogs).first(this->count); }
    std::span<const ModernPrograms::GroundFog> View() const&& = delete;
};

/**
 * The fogs the light of a place gives to the ground: one for each light of the newer tables that covers it, with the
 * columns of its rows and its share as weight, and one older fog, made from the blended fog of the state, for the
 * share the covers do not have and for the covers whose rows give no density. Those would draw nothing by their own
 * columns, while the state has a line for them. Past four fogs those with the largest shares are kept.
 *
 * The older fog is alone where the covers do not tell the light: on a map of the 3.3.5 tables, in a liquid that has a
 * light of its own, under a set that takes the place of the light, and where no cover has rows and a share. It is alone
 * too where no cover has a density, then with the colours of the covers.
 *
 * The programs take the five colours of a mix from the first fog. Its colours are therefore those of the whole place,
 * each blended over all covers by their shares; with one cover and nothing beside it they are those of its rows. The
 * other fogs keep their own colours. A cover without a density counts in the colours like the others: they do not jump
 * when a density goes to 0, though the fog then changes at once from its curve to the line. All other values, the
 * strength and the cone of the sun too, are each fog's own.
 *
 * A storm is in the colours of the state and not in the covers: where the covers have the whole place, these are the fogs
 * of clear weather.
 *
 * It keeps nothing and allocates nothing, and the result has no number that is not finite, whatever the state holds.
 */
GroundFogList MakeGroundFogs(const DayNight::LightState& state);
