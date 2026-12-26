#pragma once

#include <cstdint>
#include <span>
#include "engine/graphics/device/modern-programs/ScreenFog.h"

/** What a view gives its lit fog. It is read during the call alone. */
struct ScreenFogView {
    ModernPrograms::FogSettings settings;
    ModernPrograms::FogValues values;
    ModernPrograms::FogMoment moment;
    /// The view and the size of the screen, with the clip space of the game. Frame::previousGroundToView is the view of the last picture
    /// that had its grid filled, from the ground space of this one.
    ModernPrograms::SceneFrame frame;
    /// Those in reach, in view or not, from the ground space of this view.
    std::span<const ModernPrograms::FogBody> bodies;
    /// How many maps of the sun the view has.
    uint32_t sunMaps = 0;
    /// The view has lists of its lamps.
    bool lamps = false;
    /// As FogInputs::startAgain.
    bool startAgain = false;
};

/** Where a program of our own reads the fog between the eye and a place, once it is worked out. */
struct ScreenFogGrid {
    /// In the shared image array, a picture of three dimensions: across and down the screen, then the cube root of the depth over farEnd.
    /// Red, green and blue are what the fog adds, alpha what it takes of what is behind it.
    uint32_t slot = 0;
    /// In the shared sampler array.
    uint32_t sampler = 0;
    /// 0 without a fog.
    float farEnd = 0.0f;
};

/** For the tools: what the fog takes and what the last view had. */
struct ScreenFogUse {
    uint64_t bytes = 0;
    /// The slices of the grid, 0 without fog.
    uint32_t slices = 0;
    uint32_t bodies = 0;
    /// The steps of the grid that were run.
    uint32_t steps = 0;
    /// Programs and pipelines that are on their way.
    uint32_t waiting = 0;
};

/**
 * Draws the bodies of fog of a map, lit by the sun and the lamps, with the programs of the player's files (modern-programs/ScreenFog.h): a
 * grid of three dimensions that follows the view is filled, laid over the solid things and the sky, and read by what blends.
 *
 * A view that wants it calls Prepare before its buildings and models are made ready, for these are told then whether they read the grid. With
 * a yes it calls Fill once its passes over the screen are drawn, and Draw after all solid things and before the first blended one. With a no
 * the view is drawn as without the fog, and asks again in the next frame: nothing waits. No memory is taken before the first Prepare with a
 * body; it is given back some seconds after the last one, or by Leave. One view of a submission has the fog. On the main thread, outside of
 * jobs.
 */
class ScreenFogRenderer {
    public:
    /**
     * Asks for the programs and makes the pictures. Where the video memory has no room for those of graphicsComputeEffects the fog has all
     * that goes with a lower level (ScreenFogLevel.h), until there is room.
     *
     * @return whether the grid is there for the readers of this view. It is all zeros where no body is in view
     */
    virtual bool Prepare(const ScreenFogView& view) = 0;
    /**
     * Fills the grid, outside of the pass of the colours: it ends one that is open.
     *
     * @return false when the grid was only cleared, or not touched: the next view starts again
     */
    virtual bool Fill() = 0;
    /// Lays the grid of the last Fill over what is drawn. Nothing when that one filled none.
    virtual void Draw() = 0;
    /// That of the last Fill of this view.
    virtual ScreenFogGrid Grid() const = 0;
    /// Gives the pictures back now, and forgets what there was no room for.
    virtual void Leave() = 0;
    virtual ScreenFogUse Use() const = 0;

    protected:
    ~ScreenFogRenderer() = default;
};
