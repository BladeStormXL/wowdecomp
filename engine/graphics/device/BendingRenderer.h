#pragma once

#include <cstdint>
#include <span>
#include "engine/graphics/device/modern-programs/Bending.h"

/** The particles of one emitter that bends what is behind it. */
struct BendingEmitter {
    /// In BendingView::vertices: whole triangles.
    uint32_t firstVertex = 0;
    uint32_t vertexCount = 0;
    /// WorldRenderer::TextureWord of its texture.
    uint32_t texture = 0;
    bool clampU = false;
    bool clampV = false;
};

/** The particles of a view that bend what is behind them. It is read during the call alone. */
struct BendingView {
    ModernPrograms::BendSettings settings;
    /// With the clip space of the game: the renderer turns it for its device, and gives the slots of the pictures and the samplers.
    ModernPrograms::SceneFrame frame;
    /// The eye is in a liquid: nothing is bent then.
    bool underLiquid = false;
    std::span<const ModernPrograms::BendVertex> vertices;
    std::span<const BendingEmitter> emitters;
};

/**
 * Bends the picture of the world behind the particles that ask for it, with the programs of the player's files
 * (modern-programs/Bending.h).
 *
 * It never waits, and what it cannot draw is left out: nothing else draws such a particle. It takes no memory before the first view that has
 * one, and gives it back some seconds after the last. On the main thread, outside of jobs.
 */
class BendingRenderer {
    public:
    enum class State : uint8_t {
        Ready,
        /// The programs or their pipelines are on their way.
        Loading,
        /// The setting bends nothing, the player has no such programs, or the card refused them.
        Refused,
    };

    /// Asks for what bends in the view being drawn, so that the corners of its particles are written for good.
    virtual State Find(const ModernPrograms::BendSettings& settings) = 0;
    /**
     * Bends what the back buffer holds: after all that is seen in the world, blended things and liquids too, and before what works on the
     * finished picture.
     *
     * @return how many emitters were drawn
     */
    virtual uint32_t Draw(const BendingView& view) = 0;
    /// For the tools: what its pictures take.
    virtual uint64_t Bytes() const = 0;

    protected:
    ~BendingRenderer() = default;
};
