#pragma once

#include <array>
#include <cstdint>
#include <span>
#include "engine/graphics/device/modern-programs/Model.h"
#include "engine/graphics/device/modern-programs/Scene.h"

/** A corner of a particle, as the particle programs of the player's files read it. In view space. */
struct FileParticleVertex {
    float position[3];
    /// Red, green, blue and alpha, 0 to 1.
    float colour[4];
    /// In the first texture: the tile of the particle.
    float tile[2];
    /// x: the alpha under which the pixel is left out; y: one over the yards in which a soft edge fades.
    float cut[2];
    /// In the second and in the third texture. Read by the emitters of three textures alone.
    float second[2];
    float third[2];
};

static_assert(sizeof(FileParticleVertex) == 60);

/** The particles of one emitter of a newer file, drawn at once. */
struct FileParticleDraw {
    /// In FileParticleView::vertices: whole triangles.
    uint32_t firstVertex = 0;
    uint32_t vertexCount = 0;
    /// The emitter names three textures, which the program multiplies; else one.
    bool threeTextures = false;
    /// The blend of the emitter, by the numbers of a material.
    ModernPrograms::ModelBlend blend = ModernPrograms::ModelBlend::Blended;
    bool unlit = true;
    bool unfogged = false;
    /// Its model fades: what is not blended is mixed with what is behind by the alpha of its corners, and writes no depth. The others
    /// fade by their blend.
    bool fades = false;
    /// WorldRenderer::TextureWord of each texture. 0 for one the file does not name, or that cannot be read.
    std::array<uint32_t, 3> textures = {};
    /// Whether the first texture is clamped along its first and its second axis. The others repeat.
    bool clampU = false;
    bool clampV = false;
    /// What the three textures are multiplied by, as the flags of the emitter say: 1 doubles the colours twice, 2 the alpha.
    uint32_t doubled = 0;
    /// Multiplies the colour.
    float colourScale = 1.0f;
    /// What lights it in place of the light of the frame: the colours of a room. Null: the light of the frame.
    const ModernPrograms::Light* light = nullptr;
    bool inRoom = false;
};

/** The draws of the particles of a pass. */
struct FileParticleView {
    /// The one the buildings of the view were given, with its fogs.
    ModernPrograms::SceneFrame frame;
    std::span<const FileParticleVertex> vertices;
    std::span<const FileParticleDraw> draws;
};

/** Draws of the last FileParticleView. */
struct FileParticleCounts {
    uint32_t drawn = 0;
    /// Their programs, their pipeline or a picture are on their way.
    uint32_t loading = 0;
    /// The player has no such programs, or the card refused them.
    uint32_t refused = 0;
    /// No memory, or no frame of the buildings to share.
    uint32_t notReady = 0;
    /// What was written for them, in bytes.
    uint64_t bytes = 0;
};

/**
 * Draws the particles of the newer models with the particle programs of the player's files, emitter by emitter. What it does
 * not draw is left out: nothing else draws a newer particle. It never waits. On the main thread, outside of jobs.
 */
class FileParticleRenderer {
    public:
    /// The most draws of one pass: those after are left out.
    static constexpr uint32_t MOST_DRAWS = 4096;

    /// What there is to draw an emitter with.
    enum class State : uint8_t {
        Ready,
        /// Its programs, their pipeline or a picture are on their way.
        Loading,
        /// The player has no such programs, or the card refused them.
        Refused,
    };

    /// False once it is known that the player has no such programs, or none for this device. It is asked for again now and then.
    virtual bool HasPrograms() = 0;
    /**
     * Asks for what draws an emitter in the pass that is about to be prepared, so that its corners are written for good.
     *
     * @param draw  without its vertices and its light
     */
    virtual State Find(const FileParticleDraw& draw) = 0;
    /**
     * Makes the draws of a pass ready, before any of them is drawn. What `view` points to is read during the call alone.
     *
     * @return how many can be drawn
     */
    virtual uint32_t Prepare(const FileParticleView& view) = 0;
    /// False for all draws once the frame was cut in two or draws to something else.
    virtual bool CanDraw(uint32_t draw) const = 0;
    /// Before the first Draw, and after a draw of anything else.
    virtual void Begin() = 0;
    /// One that CanDraw says yes to.
    virtual void Draw(uint32_t draw) = 0;
    virtual FileParticleCounts Counts() const = 0;
    /// False once it has given back the memory of its draws, because there were none for a while.
    virtual bool HoldsMemory() const = 0;

    protected:
    ~FileParticleRenderer() = default;
};
