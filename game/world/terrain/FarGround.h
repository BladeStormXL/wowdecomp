#pragma once

#include <array>
#include <span>
#include "engine/math/CImVector.h"
#include "game/world/map/MapDefs.h"

class CMapAreaLow;

/**
 * Keeps the colours of the ground past the far clip, where nothing but the fogs of the view is seen (PlaceFogDraw::FarColour).
 *
 * The buffer of an area is kept, and looked at each frame at a few places of the area: once a colour there is no longer the one it was made
 * with, by what a screen can show, the area waits to be made again. A few are each frame, those that are most off first, so that a camera
 * that moves costs the same in every frame. One that is far off, after a jump or with another light, does not wait.
 *
 * A fog whose height moves may show between these places alone: the area waits then too, once its slopes are off by as much (HeightChange).
 */
namespace FarGround {

/// The colour of each vertex of an area, in the order of its buffer.
using Colours = std::array<CImVector, LOW_DETAIL_VERTEX_COUNT>;

/// Before the areas of a view are drawn, with all of them, while PlaceFogDraw::IsOpen.
void Update(std::span<CMapAreaLow* const> areas);
/// Those of now. For any thread.
void FindColours(const CMapAreaLow& area, Colours& colours);

} // namespace FarGround
