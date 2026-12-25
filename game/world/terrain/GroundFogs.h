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
 * The fogs the light of a place gives to the ground: one for each light of the newer tables that covers it, from its two
 * rows around the time of day and with its share as weight, and one older fog, made from the blended fog of the state.
 * The older fog has the share the covers lack, and the part of the time in which the rows of a cover give no density:
 * those would draw nothing by their own columns, while the state has a line for them.
 *
 * The older fog is alone where the covers do not tell the light: on a map of the 3.3.5 tables, in a liquid that has a
 * light of its own, under a set that takes the place of the light, and where no cover has rows and a share. It is alone
 * too where no cover has a density, then with the colours of the covers.
 *
 * Past four fogs those with the largest shares are kept: when the fourth and the fifth share cross, one fog replaces the
 * other at once.
 *
 * The programs take the five colours of a mix from the first fog, so its colours are those of the whole place: the near,
 * the far and the two low colours of all covers by their shares, the colour of the sun by share times strength. With one
 * cover and nothing beside it they are those of its rows. The other fogs keep their own colours, and all other values,
 * the strength and the cone of the sun too, are each fog's own.
 *
 * The lights of the state that are not covers enter by what the shares lack: the state has the colour of all lights
 * together, and what the covers do not explain of it goes into the four colours by that part. A storm is not in the covers
 * either and enters the same way, so where the covers have the whole place its colours do not show.
 *
 * A row that has a far colour and a distance of 0 for it shows that colour almost from the eye on.
 *
 * It keeps nothing and allocates nothing, and the result has no number that is not finite, whatever the state holds. A
 * time between the rows that is not from 0 to 1 is taken as the nearer end, one that is no number as 0; a cover with one
 * row has it at all times, and one without rows is left out.
 *
 * @param farClip    in yards. The older fog ends there when its own end is farther, and its start is a part of that end.
 *                   One that is not above 0 and finite leaves the end as it is.
 */
GroundFogList MakeGroundFogs(const DayNight::LightState& state, float farClip);

/**
 * The fogs of a place with one more fog over all of them, as that of the room the camera is in: each fog of the place keeps what the
 * other one leaves of its share, and the colours of the first one, which the programs take for all, go to those of the other by its share.
 * So nothing jumps while the share grows from 0 to 1, but where the other one takes the last of four places: the smallest fog goes then.
 *
 * @param place  what MakeGroundFogs gives: the shares have a sum of 1 but for what past four fogs was left out
 * @param other  an older fog, of one colour. Its weight is not read
 * @param share  of the other one. From 1 on it is alone, and at 0 or less, or for what is no number, the place is
 */
GroundFogList MixGroundFogs(const GroundFogList& place, const ModernPrograms::GroundFog& other, float share);
