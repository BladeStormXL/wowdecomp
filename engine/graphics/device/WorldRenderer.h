#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include "engine/graphics/device/Types.h"
#include "engine/graphics/device/world-programs/Records.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/c4vector.h"

class CGxBuf;
class CGxTex;

/**
 * The number of a material: it lives until it is destroyed, and outlives a lost device. 0 is none.
 */
struct MaterialNumber {
    uint32_t value = 0;
};

/**
 * The number of a style of particles, counted: it lives until all who asked for it have let it go, and outlives a lost device. 0
 * is none.
 */
struct ParticleStyleNumber {
    uint32_t value = 0;
};

/**
 * One emitter of a draw of particles, as the card reads it: 6 indices a quad, and the number of its record as firstInstance.
 */
struct ParticleCommand {
    uint32_t indexCount = 0;
    uint32_t instanceCount = 1;
    uint32_t firstIndex = 0;
    int32_t firstVertex = 0;
    uint32_t firstInstance = 0;
};

/**
 * Room for the particles of a frame, in memory of the card: it is written in order and never read. Several threads may fill it at
 * once, each a part of its own. A record has to be filled before the draw that names it, and while the room is current: a table
 * that grows is copied by the card at the next submission, and what is written to the old memory after that is lost.
 */
struct ParticleRoom {
    std::span<GxVk::ParticleGpu> particles;
    std::span<GxVk::ParticleEmitterGpu> emitters;
    /// One for each emitter: those of one draw follow each other.
    std::span<ParticleCommand> commands;
    /// The numbers of the first of each, as records and commands name them.
    uint32_t firstParticle = 0;
    uint32_t firstEmitter = 0;
    /// The number DrawParticles takes.
    uint32_t firstCommand = 0;
};

/**
 * What chooses the pipeline of a draw. The instances of the draw all share it.
 */
struct WorldPipeline {
    /// GXVK_FORMULA_*: what the program computes.
    uint32_t formula = 0;
    /// None (GxVertexBufferFormats_Last) for GXVK_FORMULA_PARTICLES and the joined one, GxVBF_PBNT2 for the models.
    EGxVertexBufferFormat vertices = GxVertexBufferFormats_Last;
    /// It says whether the alpha is tested too (MaterialGpu::alphaTest): not with GxBlend_Opaque, for the GPU to refuse early the
    /// pixels that are hidden.
    EGxBlend blend = GxBlend_Opaque;
    /// Whether the lights of the instances may have a shadow (LightGpu::shadow): without this none is received. A program that
    /// looks for one takes longer for a pixel, even where there is none.
    bool shadow = false;
    /// What the program does not take of the vertices though they have it: GXVK_INPUT_*, a bit each. A vertex takes less time without.
    uint32_t unread = 0;
    /// As GxRs_Culling: 0 for both sides, 1 and 2 for the side culled.
    uint32_t culling = 1;
    bool depthTest = true;
    bool depthWrite = true;
    EGxCmp depthFunc = GxCmp_LEqual;

    bool operator==(const WorldPipeline&) const = default;
};

/**
 * One draw: a range of the triangles of two buffers, seen from one view.
 */
struct WorldDraw {
    WorldPipeline pipeline;
    /// GXVK_FORMULA_*, to draw with while the pipeline is not ready, and where the card refuses it: one that reads the same vertices
    /// and records. While that one is not ready either nothing is drawn, and the draw never waits. Without it the draw waits.
    std::optional<uint32_t> standIn;
    CGxBuf* vertices = nullptr;
    /// A BuildingLayersVertex for each of them, for a formula that reads it (ReadsTwoStreams): without it standIn is drawn.
    CGxBuf* layers = nullptr;
    /// Indices of 16 bits.
    CGxBuf* indices = nullptr;
    uint32_t firstIndex = 0;
    uint32_t indexCount = 0;
    /// Added to each index.
    int32_t firstVertex = 0;
    /// From AddView.
    uint32_t view = 0;
    /// WorldPush::pass.
    uint32_t pass = 0;
    /// The opacity of GxBlend_ConstantAlpha, not read by the other blends.
    float blendFactor = 1.0f;
};

/**
 * Draws that did not have what they ask for, whatever the reason: a pipeline that is late or refused, no second stream, a texture on its
 * way, no room. Each is counted once.
 */
struct UnreadyDraws {
    /// Drawn with WorldDraw::standIn, or by the programs of the game since CanDraw said no.
    uint32_t plainer = 0;
    uint32_t leftOut = 0;
    /// Batches of models that no program does as their model is now, which the next frames do not draw either: CountWithoutProgram. One
    /// that is only late is in leftOut.
    uint32_t withoutProgram = 0;
};

/**
 * Emitters that follow each other in the order of the picture and share a pipeline.
 */
struct ParticleDraw {
    WorldPipeline pipeline;
    /// Those of quads (CParticleEmitter2::RenderIndices), of 16 bits.
    CGxBuf* indices = nullptr;
    /// From AddView. The particles and their lights are in the space of the view: its viewProjection is the projection alone, and
    /// toView goes there from the world, whose up lights them.
    uint32_t view = 0;
    /// For the counters of the console alone: what the commands say cannot be read back.
    uint32_t triangles = 0;
};

/**
 * Draws the world with our own programs, from records (Records.h), between the draws of the rest of the client and in their
 * order.
 *
 * What is added is good until the end of the frame, from one present to the next, whatever is submitted in between: several
 * draws may name it.
 *
 * The bones are no exception: ObjectGpu::firstBone is what CGxDevice::PlaceBones gives (GxBonePlace::first). A model whose bones
 * change within the frame gets another place, and the objects that name the first keep the pose they were added with.
 *
 * 0 is no number: there was no room, or no memory. A draw with no view or no first instance is not drawn, but nothing looks at
 * the numbers inside a record, where 0 has a meaning: without a light a surface has the colours of its vertices and no fog,
 * without a material it is white, a model black, and has no alpha test, without an object it is a point, and without parameters these are
 * zeros. And 0 + i is the number of a record that belongs to something else. Whoever gets 0 for something it needs leaves the
 * draw out.
 *
 * The functions to add are for any thread, several at once. On the main thread they make the room they need. On another they
 * give 0 when there is none, and the caller adds the records again on the main thread, once its loop is over.
 */
class WorldRenderer {
    public:
    virtual uint32_t AddView(const GxVk::ViewGpu& view) = 0;
    virtual uint32_t AddShadow(const GxVk::ShadowGpu& shadow) = 0;
    /// The renderer writes firstLocal and localCount.
    virtual uint32_t AddLight(const GxVk::LightGpu& light, std::span<const GxVk::LocalLightGpu> locals) = 0;
    /**
     * Several settings, in much less time than one by one.
     *
     * @param lights  firstLocal and localCount say where its lights are in `locals`; the renderer changes them
     * @return the number of the first; the others follow
     */
    virtual uint32_t AddLights(std::span<GxVk::LightGpu> lights, std::span<const GxVk::LocalLightGpu> locals) = 0;
    /// The number of the first; the others follow.
    virtual uint32_t AddObjects(std::span<const GxVk::ObjectGpu> objects) = 0;
    virtual uint32_t AddParameters(std::span<const C4Vector> rows) = 0;
    virtual uint32_t AddInstances(std::span<const GxVk::InstanceGpu> instances) = 0;

    /**
     * On the main thread, while no other adds particles.
     *
     * @return false when there is no memory for so many, and nothing may be written
     */
    virtual bool AddParticles(ParticleRoom& room, uint32_t particles, uint32_t emitters) = 0;
    /**
     * Whether the emitters of a room are still in the memory the draws read. They are until the next AddParticles or the end of
     * the frame.
     */
    virtual bool IsCurrent(const ParticleRoom& room) const = 0;
    /**
     * A number this gave, as a record holds it: for a record that is written in place, as those of ParticleRoom.
     */
    virtual uint32_t NumberInRecord(uint32_t number) const = 0;

    /**
     * From any thread. A material never changes in place, since draws under way read it: ReplaceMaterial gives another number,
     * and the old one comes back once the GPU is done with it.
     */
    virtual MaterialNumber CreateMaterial(const GxVk::MaterialGpu& material) = 0;
    virtual void ReplaceMaterial(MaterialNumber& number, const GxVk::MaterialGpu& material) = 0;
    virtual void DestroyMaterial(MaterialNumber number) = 0;

    /**
     * From any thread. As a material, but the same rows give the same number.
     *
     * @param rows  a GxVk::ParticleStyleGpu, then what it names
     */
    virtual ParticleStyleNumber CreateParticleStyle(std::span<const GxVk::ParticleRowGpu> rows) = 0;
    virtual void DestroyParticleStyle(ParticleStyleNumber number) = 0;

    /**
     * The word that names a texture in a record: its number, which it keeps as long as it lives, and how it is sampled. From any
     * thread. Null is white, and so is a texture without an image yet; in the formulas of the models both are black.
     *
     * A texture of a file is safe. One whose image is replaced while a frame is made (one the game writes again) is not: draws
     * already recorded would show what comes after them.
     *
     * No draw may name a texture that is a target of the pass it is in, such as a shadow map while it is drawn: Vulkan forbids to
     * read it, and nothing here looks for it. Another target has to be set first.
     */
    virtual uint32_t TextureWord(CGxTex* texture) = 0;

    /**
     * Has a pipeline made ahead of its first draw, when what needs it is loaded. From any thread.
     *
     * @param standsIn  others are drawn with it until they are ready: with a new back buffer it is made before the next frame
     * @return true once it is ready; a draw that comes before waits for it, or is drawn with WorldDraw::standIn
     */
    virtual bool PreparePipeline(const WorldPipeline& pipeline, bool standsIn = false) = 0;
    /**
     * On the main thread: has those that were asked for started now, and not at the end of the frame.
     */
    virtual void StartPipelines() = 0;
    /**
     * Waits for the pipelines that stand in for others, on the main thread, where a wait does no harm: behind a loading screen.
     */
    virtual void FinishStandIns() = 0;

    /**
     * Whether a draw to the targets of now would find its pipeline, for who has another way to draw. It never waits: a pipeline that
     * is not ready is asked for. On the main thread.
     */
    virtual bool CanDraw(const WorldPipeline& pipeline) = 0;

    /**
     * On the main thread.
     *
     * @param firstInstance  from AddInstances
     * @return false when nothing was drawn
     */
    virtual bool DrawWorld(const WorldDraw& draw, uint32_t firstInstance, uint32_t count) = 0;
    /**
     * The calls of DrawWorld since the last present that drew something else, or nothing, and what CountLeftOut added. On the main thread.
     */
    virtual UnreadyDraws Unready() const = 0;
    /**
     * For draws that are given up before DrawWorld is called for them: the textures of the material are not there, or its record or another
     * has no room. On the main thread.
     */
    virtual void CountLeftOut(uint32_t draws) = 0;
    /**
     * For draws that ask for what neither a formula nor a program of the game does. On the main thread.
     */
    virtual void CountWithoutProgram(uint32_t draws) = 0;

    /**
     * On the main thread.
     *
     * @param firstCommand  from AddParticles, or one of those that follow it
     * @param count  of emitters
     * @return false when nothing was drawn, as where the card refuses the pipeline: they have to be drawn another way. One that is
     *         only late is waited for
     */
    virtual bool DrawParticles(const ParticleDraw& draw, uint32_t firstCommand, uint32_t count) = 0;

    /// Whether the card can draw with GXVK_FORMULA_PARTICLES_JOINED. It may still refuse the pipeline.
    virtual bool JoinsParticles() const = 0;

    protected:
    ~WorldRenderer() = default;
};

/**
 * Has a texture word repeat the texture past its edges, or hold the color of the edge. TextureWord takes that from the texture,
 * but in the newer files it is a choice of the material, and two of them may share a texture: SetBuildingMaterial makes it.
 */
inline uint32_t WrapTextureWord(uint32_t word, bool wrapU, bool wrapV) {
    const uint32_t wrap = (wrapU ? GXVK_SAMPLER_WRAP_U : 0) | (wrapV ? GXVK_SAMPLER_WRAP_V : 0);
    return (word & ~((GXVK_SAMPLER_WRAP_U | GXVK_SAMPLER_WRAP_V) << GXVK_TEXTURE_SAMPLER_SHIFT)) | wrap << GXVK_TEXTURE_SAMPLER_SHIFT;
}

/**
 * Writes a matrix as the three rows a record holds. It has no projection: its last column is (0, 0, 0, 1).
 */
inline void SetRows(GxVk::float3x4& rows, const C44Matrix& matrix) {
    const float values[12] = { matrix.a0, matrix.b0, matrix.c0, matrix.d0, matrix.a1, matrix.b1, matrix.c1, matrix.d1, matrix.a2, matrix.b2, matrix.c2, matrix.d2 };

    for (uint32_t i = 0; i < 12; i++) {
        rows[i] = values[i];
    }
}
