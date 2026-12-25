#pragma once

#include <array>
#include <cstdint>
#include <span>
#include "engine/graphics/device/modern-programs/Building.h"

class CGxBuf;
class CGxTex;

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

/** The shadow maps of the client, the one with the smallest part of the world first. */
struct BuildingSunMaps {
    static constexpr uint32_t MOST = ModernPrograms::BUILDING_MAX_SHADOW_MAPS;

    /// Of one size.
    std::array<CGxTex*, MOST> textures = {};
    /// From ground space (ModernPrograms::BuildingShadows::Map::toMap).
    std::array<ModernPrograms::Matrix, MOST> toMap;
    /// 0: no shadow.
    uint32_t count = 0;
    /// The first holds what moves alone, and the second what does not: what is in the first has shadows of both.
    bool isFirstForMoving = false;
    /// Each map holds all that casts a shadow in its part of the world: none is put into another.
    bool isWhole = false;
    /// The distance along the view up to which each is read. 0: up to where the map ends in the view.
    std::array<float, MOST> farthest = {};
};

/** The newer buildings of a picture. */
struct BuildingView {
    /// But for what the renderer has: the flat pictures and the samplers.
    ModernPrograms::BuildingFrame frame;
    ModernPrograms::BuildingQuality quality;
    ModernPrograms::BuildingWays ways;
    std::span<const ModernPrograms::BuildingPlacement> places;
    /// The nearest first.
    std::span<const ModernPrograms::BuildingLamp> lamps;
    /// Read with BuildingWays::shadowMaps.
    BuildingSunMaps sun;
    std::span<BuildingViewSurface> surfaces;
    std::span<const ModernPrograms::BuildingLight> lights;
    std::span<const BuildingPart> parts;
    /// The passes over the screen are drawn for this picture (ScreenPassRenderer::Prepare said yes): the solid parts whose programs are
    /// ready for it are in the prepass, and read their lights and the shadow of the sun from the pictures of the passes.
    bool passes = false;
    /// The colours of what was in the prepass are drawn where the depth is equal, and do not write it.
    bool depthEqual = false;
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
    /// False once it is known that the player has no such programs, or none for this device: there is nothing to prepare. It is asked for
    /// again now and then, for one kind of them may be missing alone.
    virtual bool HasPrograms() = 0;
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
    /// Whether a part is drawn into the prepass of the passes over the screen: by DrawPrepass, between Begin and End of the passes.
    virtual bool IsInPrepass(uint32_t part) const = 0;
    virtual void DrawPrepass(uint32_t part) = 0;
    virtual BuildingCounts Counts() const = 0;

    protected:
    ~BuildingRenderer() = default;
};
