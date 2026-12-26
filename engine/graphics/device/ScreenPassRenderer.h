#pragma once

#include <cstdint>
#include <span>
#include "engine/graphics/device/BuildingRenderer.h"
#include "engine/graphics/device/modern-programs/Passes.h"

/** What a view gives the passes over its screen. It is read during the call alone. */
struct ScreenPassFrame {
    /// The view, the size of the screen and the light, as the newer buildings of the view have them.
    ModernPrograms::SceneFrame frame;
    /// The shadow maps of the client. Without any the mask carries the occlusion alone.
    BuildingSunMaps sun;
    /// The nearest first.
    std::span<const ModernPrograms::Lamp> lamps;
    ModernPrograms::OcclusionValues occlusion;
};

/** For the tools: what the passes take and what the last view drew. */
struct ScreenPassUse {
    uint64_t bytes = 0;
    uint32_t occlusionDraws = 0;
    uint32_t maskDraws = 0;
    uint32_t lamps = 0;
    /// Programs and pipelines that are on their way.
    uint32_t waiting = 0;
};

/**
 * Draws what the programs of the player's files read of the whole screen before the colours (modern-programs/Passes.h): a prepass of the
 * depth and the normals, then the occlusion, the mask of the shadows and the picture of the lamps.
 *
 * A view that wants them calls Prepare before its ground and its buildings are made ready. With a yes it draws nothing of them before
 * Begin, has its prepass drawn between Begin and End, and its colours after End. With a no the view is drawn as without the passes, and
 * asks again in the next frame: nothing waits. No memory is taken before the first Prepare, and it is given back some seconds after
 * the last one. On the main thread, outside of jobs.
 */
class ScreenPassRenderer {
    public:
    /**
     * Makes the pictures of these settings for the target being drawn, and asks for the programs.
     *
     * @return whether the passes are drawn for this view: all that the settings ask for is ready
     */
    virtual bool Prepare(const ModernPrograms::PassSettings& settings) = 0;
    /**
     * A view of the world begins, with passes or without: what the one before left is not of this one.
     *
     * @param depthFade  whether what is drawn after the passes may fade against the depth of their prepass
     */
    virtual void BeginView(bool depthFade) = 0;
    /// Whether the last frame had the depth of a prepass, so that the next view most likely has one: for what is chosen before it is opened.
    virtual bool ExpectsDepth() const = 0;
    /// The last Prepare said yes, and the frame was not cut in two since.
    virtual bool IsReady() const = 0;
    /// The prepass writes the depth the colours test: what was in it can be drawn where its depth is equal, without writing it.
    virtual bool SharesDepth() const = 0;
    /**
     * Opens the prepass and draws the ground into it. Until End every draw of the world goes into it.
     *
     * @return false when there is none: End is not to be called
     */
    virtual bool Begin() = 0;
    /// Closes the prepass and draws the passes. The colours of the view follow.
    virtual void End(const ScreenPassFrame& frame) = 0;
    virtual ScreenPassUse Use() const = 0;

    protected:
    ~ScreenPassRenderer() = default;
};
