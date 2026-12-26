#pragma once

#include <array>
#include <cstdint>
#include <span>
#include "engine/graphics/device/modern-programs/Grass.h"

class CGxTex;

/** A kind of plant. What it points to is read during the call alone. */
struct GrassModel {
    std::span<const ModernPrograms::GrassVertex> vertices;
    /// Triangles.
    std::span<const uint16_t> indices;
    /// Its back is not seen.
    bool isOneSided = false;
};

/** The plants of a chunk of ground. What it points to is read during the call alone. */
struct GrassChunkPlants {
    /// GrassChunk::corner.
    ModernPrograms::Vector3 corner;
    /// Of PlantGrass. The models of the runs are numbers of AddModel.
    std::span<const ModernPrograms::GrassInstance> plants;
    std::span<const ModernPrograms::GrassRun> runs;
    /// GrassPlanting::density.
    uint32_t density = 0;
    /// GRASS_CHUNK_VERTICES heights over the corner, and three signed bytes for each, a normal in the axes of the world: the ground the
    /// lamps light under the plants. Fewer: the lamps do not reach these plants.
    std::span<const float> heights;
    std::span<const int8_t> normals;
};

/** A chunk of a view. */
struct GrassChunkDrawn {
    /// Of AddChunk.
    uint32_t chunk = 0;
    /// How much of what is planted is drawn: GrassDensityAt.
    uint32_t density = 0;
};

/** The plants of a view. It is read during the call alone. */
struct GrassView {
    /// Of the view, with its fogs. The eye is at the origin.
    ModernPrograms::SceneFrame frame;
    /// With the picture of the lamps as large as the distance asks for: it covers all the plants.
    ModernPrograms::GrassSettings settings;
    /// GrassValues::plantScale alone is read: the picture of the lamps is the renderer's.
    ModernPrograms::GrassValues values;
    /// The pusher in the space of the frame.
    ModernPrograms::GrassMoment moment;
    /// Those in sight. Each once.
    std::span<const GrassChunkDrawn> chunks;
    /// The picture of each model, by its number: null for one that is not there yet, whose plants are left out.
    std::span<CGxTex* const> pictures;
    /// A lamp lights the view, and a number that changes when one of them does.
    bool hasLamps = false;
    uint64_t lampStamp = 0;
};

struct GrassCounts {
    /// Of the last view: its draws, and the plants the card was given to choose from.
    uint32_t draws = 0;
    uint32_t plants = 0;
    /// Of the last view: the plants write their distance along the view beside their colour.
    bool writesDepth = false;
    /// What is kept.
    uint32_t chunks = 0;
    uint32_t models = 0;
    uint64_t bytes = 0;
    /// Since the start: how often the plants in sight were found, and each step of the picture of the lamps was made.
    uint32_t cullings = 0;
    uint32_t lampGrounds = 0;
    uint32_t lampPictures = 0;
};

/**
 * Draws the grass and the flowers of the ground with the programs of the player's files (modern-programs/Grass.h), in the light, the shadows
 * and the fogs of what stands beside them.
 *
 * The plants stay on the card. For each view the card itself leaves out those out of sight and out of reach, and draws what is left with one
 * draw for each model.
 *
 * It never waits. On the main thread, outside of jobs.
 */
class GrassRenderer {
    public:
    /// No model and no chunk has this number.
    static constexpr uint32_t NONE = UINT32_MAX;

    /// Whether the plants can be drawn: false as long as the programs or their pipelines are on their way, and without them. It asks for them.
    virtual bool HasPrograms(const ModernPrograms::GrassSettings& settings) = 0;
    /// Whether the last answer of HasPrograms was no for good: a program is not among the files, or the driver refused it.
    virtual bool IsRefused() const = 0;
    /// Another number once all models and chunks are gone: the memory was given back, or the device lost. All are to be added again.
    virtual uint64_t Memory() const = 0;
    /// Gives all back at once: Memory changes.
    virtual void Clear() = 0;
    /// @return its number, NONE without room and for one with an index past its vertices; small, and never another before Memory changes
    virtual uint32_t AddModel(const GrassModel& model) = 0;
    /// @return its number, NONE without room, and for one without a plant
    virtual uint32_t AddChunk(const GrassChunkPlants& chunk) = 0;
    /// Its number may be given again at once.
    virtual void RemoveChunk(uint32_t chunk) = 0;
    /// Whether the last AddModel, AddChunk or Prepare said no for want of memory or of numbers: who asks again at once gets the same answer.
    virtual bool IsFull() const = 0;
    /**
     * Makes a view ready. One in a submission.
     *
     * @return whether Draw draws it: if not, the view is the caller's as a whole
     */
    virtual bool Prepare(const GrassView& view) = 0;
    /// Draws the view of the last Prepare, in the viewport and the scissor of now.
    virtual void Draw() = 0;
    virtual GrassCounts Counts() const = 0;

    protected:
    ~GrassRenderer() = default;
};
