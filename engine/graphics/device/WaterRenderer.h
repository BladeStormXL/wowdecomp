#pragma once

#include <cstdint>
#include <span>
#include "engine/graphics/device/modern-programs/Water.h"

class CGxBuf;
class CGxTex;

/** A liquid of a view: its row, and the pictures of it. */
struct WaterLook {
    ModernPrograms::WaterLiquid liquid;
    ModernPrograms::WaterValues values;
    /// It has the far colour at every depth: the depth says only how much of what lies under it shows.
    bool hasOneColour = false;
    CGxTex* waves = nullptr;
    /// None for a liquid without foam at the banks.
    CGxTex* foam = nullptr;
};

/** A mesh of a view: vertices as ModernPrograms::WaterVertex, and three indices of 16 bits a triangle. */
struct WaterPart {
    CGxBuf* vertices = nullptr;
    CGxBuf* indices = nullptr;
    uint32_t indexCount = 0;
    /// Where its liquid and its place are in the lists of the picture.
    uint32_t look = 0;
    uint32_t place = 0;
    /// The eye is under its surface.
    bool under = false;
};

/** The water of a view. It is read during the call alone. */
struct WaterPicture {
    ModernPrograms::WaterSettings settings;
    /// With the clip space of the game: the renderer turns it for its device, and gives the slots of the pictures and the samplers.
    ModernPrograms::SceneFrame frame;
    /// The renderer says itself where the top of its clip space is.
    ModernPrograms::WaterView view;
    ModernPrograms::WaterLight light;
    ModernPrograms::WaterMoment moment;
    std::span<const WaterLook> looks;
    std::span<const ModernPrograms::WaterPlace> places;
    /// The far ones first: they are drawn in this order.
    std::span<const WaterPart> parts;
    /// It reads the grid of the lit fog of the view (ScreenFogRenderer.h) at its own depth. The copy of the scene then has to be one
    /// from before that fog was laid over the screen.
    bool hasLitFog = false;
};

/**
 * Draws the water of a view with the programs of the player's files (modern-programs/Water.h).
 *
 * It never waits: a part whose programs or pictures are on their way or missing is left to the caller. On the main thread, outside of jobs.
 */
class WaterRenderer {
    public:
    /// Whether the player's files have the programs of a water seen from above. False until they are ready. It asks for them.
    virtual bool HasPrograms() = 0;
    /**
     * Makes the parts of a view ready, before any of them is drawn. It asks for what is missing.
     *
     * @return how many can be drawn
     */
    virtual uint32_t Prepare(const WaterPicture& picture) = 0;
    /// Of the last Prepare.
    virtual bool CanDraw(uint32_t part) const = 0;
    /**
     * Copies the colours drawn so far, where a part that can be drawn reads them; nothing otherwise. After all that is seen through the
     * water or in it, and before a fog over the screen.
     */
    virtual void CopyScene() = 0;
    /// Draws all parts of the last Prepare that can be drawn, in the viewport and the scissor of now.
    virtual void Draw() = 0;

    protected:
    ~WaterRenderer() = default;
};
