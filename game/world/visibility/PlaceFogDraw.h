#pragma once

#include <optional>
#include "engine/math/C3Vector.h"
#include "engine/math/CImVector.h"
#include "game/world/terrain/FogHeights.h"

/**
 * Has what is drawn with a fog by the depth alone take the fogs of the view (ViewFogs.h) on the maps of CMap::DrawsNewer: the particles and
 * the ribbons of the models, each by the place it has, and the ground and the buildings past the far clip. The ground and the models near
 * them have the same fogs, so what stands side by side fades alike.
 *
 * With the setting modernPlaceFogs at 0, on other maps and where the client draws no fog, all of it has the fog of the client by depth.
 */
namespace PlaceFogDraw {

/** Once, with the other settings of the world. */
void Register();
/** Before the first draw of a view, after DayNight::UpdateFog: reads the fogs of the view and gives them to the scene of the models. */
void Open();
/// Whether FarColour has a colour in this view.
bool IsOpen();
/**
 * The colour of something so far that only the fog is seen of it: that of the fogs at its place. It has no colour of its own to show through.
 *
 * @param place  in the world
 */
CImVector FarColour(const C3Vector& place);
/// The same before it is rounded: red, green, blue. Both are for any thread.
C3Vector FarTone(const C3Vector& place);
/// The heights at which the fogs of FarColour change.
const FogHeights& Heights();

} // namespace PlaceFogDraw
