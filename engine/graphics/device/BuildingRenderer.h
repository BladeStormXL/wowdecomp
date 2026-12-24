#pragma once

#include <array>
#include <cstdint>
#include <span>
#include "engine/graphics/device/modern-programs/Building.h"

class CGxBuf;

/** A material of a newer building, for one picture. */
struct BuildingViewSurface {
    /// All but its pictures, which Prepare writes.
    ModernPrograms::BuildingMaterial material;
    /// WorldRenderer::TextureWord, in the order of the file. 0 for one the file does not name, or that cannot be read.
    std::array<uint32_t, ModernPrograms::BUILDING_MAX_PICTURES> textures = {};
};

/** What is drawn at once: some triangles of a placed building, of one material and in one light. */
struct BuildingPart {
    /// The placed building and the batch, which are never read: the same two are the same part, from one picture to the next.
    const void* building = nullptr;
    const void* batch = nullptr;
    /// In the lists of BuildingView.
    uint32_t place = 0;
    uint32_t surface = 0;
    uint32_t light = 0;
    /// Of GxVBF_PNC2T2.
    CGxBuf* vertices = nullptr;
    /// Whether the file has first colours, and where they are if not in `vertices`: a CImVector a vertex. Without any the vertices have
    /// those of the outside or of a room.
    bool hasFirstColors = false;
    bool isOutside = false;
    CGxBuf* firstColors = nullptr;
    /// A BuildingLayersVertex a vertex, where the material reads one (ModernPrograms::BuildingVertexNeeds).
    CGxBuf* layers = nullptr;
    /// Of 16 bits.
    CGxBuf* indices = nullptr;
    uint32_t firstIndex = 0;
    uint32_t indexCount = 0;
    /// As WorldPipeline::culling.
    uint32_t culling = 1;
};

/** The newer buildings of a picture. */
struct BuildingView {
    /// But for what the renderer has: the flat pictures and the samplers.
    ModernPrograms::BuildingFrame frame;
    ModernPrograms::BuildingQuality quality;
    ModernPrograms::BuildingWays ways;
    std::span<const ModernPrograms::BuildingPlacement> places;
    std::span<BuildingViewSurface> surfaces;
    std::span<const ModernPrograms::BuildingLight> lights;
    std::span<const BuildingPart> parts;
};

/** Parts of the last BuildingView. */
struct BuildingCounts {
    uint32_t drawn = 0;
    /// Their programs are on their way.
    uint32_t loading = 0;
    /// Their materials have a shader the programs have nothing for, or the player has no programs that work.
    uint32_t refused = 0;
    /// No memory, or no picture yet.
    uint32_t notReady = 0;
};

/**
 * Draws the newer buildings with the programs of the player's files, part by part: what it does not draw, for a frame or for good, is left
 * to the caller. It never waits. On the main thread, outside of jobs.
 */
class BuildingRenderer {
    public:
    /**
     * Makes the parts of a picture ready, before any of them is drawn. What `view` points to is read during the call alone, but for the
     * memory of the buffers.
     *
     * @return how many can be drawn
     */
    virtual uint32_t Prepare(const BuildingView& view) = 0;
    /**
     * False for all parts once the frame was cut in two or draws to something else: Prepare has to be called again.
     */
    virtual bool IsCurrent() const = 0;
    virtual bool CanDraw(uint32_t part) const = 0;
    /// Before the first Draw, and after a draw of anything else.
    virtual void Begin() = 0;
    /// One that CanDraw says yes to.
    virtual void Draw(uint32_t part) = 0;
    virtual BuildingCounts Counts() const = 0;

    protected:
    ~BuildingRenderer() = default;
};
