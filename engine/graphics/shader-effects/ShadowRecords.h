#pragma once

#include <cstdint>
#include "engine/graphics/device/BuildingRenderer.h"

class C44Matrix;
class WorldRenderer;

/** The shadows a frame has, for LightGpu::shadow. 0 for none: WorldPipeline::shadow is then better left out. */
struct ShadowNumbers {
    /// For what the sun lights.
    uint32_t outside = 0;
    /// For what is lit as inside a building: only what moves gives a shadow there, and not on what is above the player.
    uint32_t inside = 0;
};

/**
 * Gives the programs of the world the shadow maps the client has drawn for this frame (CShadowCache), as they are given to the
 * game's own programs. On the main thread, once the maps are drawn: they are the same for the whole frame.
 *
 * There is no shadow with the lowest setting, nor while the maps have to be made again.
 *
 * @param view  that of the draws, ViewGpu::toView: from the space the objects are placed in to that of the camera
 */
ShadowNumbers AddShadowRecords(WorldRenderer& renderer, const C44Matrix& view);

/**
 * The maps of the outside, for programs with a rule of their own. As above, there may be none. The one of the inside is not among them.
 *
 * @param view  as above
 */
BuildingSunMaps FindSunMaps(const C44Matrix& view);
/// Whether FindSunMaps gives any now.
bool HasSunMaps();
