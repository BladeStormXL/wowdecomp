#pragma once

#include <cstdint>
#include "engine/graphics/device/modern-programs/EdgeSmoothing.h"

/** For the tools: what the smoothing takes, and what it did last. */
struct EdgeSmoothingUse {
    uint64_t bytes = 0;
    /// The pictures smoothed since the device object is there.
    uint64_t pictures = 0;
    /// Programs and pipelines that are on their way.
    uint32_t waiting = 0;
};

/**
 * Smooths the edges of the back buffer with the programs of the player's files (modern-programs/EdgeSmoothing.h).
 *
 * It takes no memory before the first Smooth that asks for it, and gives it back when the setting is off, or some seconds after the
 * last picture. Without the programs, or on a card that lacks what they need, the picture stays as it is. On the main thread, outside
 * of jobs.
 */
class EdgeSmoothingRenderer {
    public:
    /**
     * Smooths what the back buffer holds: what is drawn afterwards stays as it is drawn. The alpha of the pixels it writes becomes 0.
     *
     * @return false when the picture was left alone: off, another target is being drawn into, or something is on its way. Nothing waits
     */
    virtual bool Smooth(const ModernPrograms::SmoothingSettings& settings) = 0;
    virtual EdgeSmoothingUse Use() const = 0;

    protected:
    ~EdgeSmoothingRenderer() = default;
};
