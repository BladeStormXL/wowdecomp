#pragma once

#include <array>
#include <cstdint>
#include <span>
#include "engine/graphics/device/modern-programs/Building.h"
#include "engine/graphics/device/modern-programs/Decal.h"
#include "engine/graphics/device/modern-programs/Model.h"
#include "engine/graphics/device/modern-programs/Sky.h"

class C44Matrix;
struct CGxBuf;

/** What a batch of a newer model asks for, for one picture. */
struct ModelViewSurface {
    /// All but its pictures, which Prepare writes.
    ModernPrograms::ModelMaterial material;
    /// WorldRenderer::TextureWord, in the order of the batch. 0 for one the file does not name, or that cannot be read.
    std::array<uint32_t, ModernPrograms::MODEL_MAX_PICTURES> textures = {};
};

/** Copies of one file that are drawn at once: they follow each other in ModelView::places. */
struct ModelRun {
    uint32_t firstCopy = 0;
    /// ModelRenderer::MostCopies at most.
    uint32_t copyCount = 0;
    /// How many matrices each copy gives, 1 at least: its bones in view space.
    uint32_t bonesOfCopy = 1;
};

/** How a part whose material is not blended covers what is behind it. */
enum class ModelCover : uint8_t {
    Whole,
    /// Mixed with what is behind by ModelPart::shown, whatever its programs give as alpha.
    Faded,
    /// Its depth alone, holes included: before the faded parts of a model, so that only its nearest surfaces show.
    DepthOnly,
};

/** What is drawn at once: the triangles of a batch, for the copies of a run. */
struct ModelPart {
    /// Null for all but a flat sheet that is laid on what is behind it, in a view of decals: its run has one copy with one matrix, and its
    /// vertices and indices are read by nobody.
    const ModernPrograms::DecalShape* decal = nullptr;
    /// In the lists of ModelView.
    uint32_t run = 0;
    uint32_t surface = 0;
    uint32_t state = 0;
    ModernPrograms::ModelVertices vertices = ModernPrograms::ModelVertices::OneBone;
    /// Whether the vertices name the bones themselves. If not all of them follow the first matrix of their copy.
    bool namesBones = false;
    /// Of GxVBF_PBNT2.
    CGxBuf* vertexBuffer = nullptr;
    /// Of 16 bits.
    CGxBuf* indices = nullptr;
    uint32_t firstIndex = 0;
    uint32_t indexCount = 0;
    /// As WorldPipeline::culling.
    uint32_t culling = 1;
    bool depthTest = true;
    /// Of use for ModelBlend::Opaque and CutOut: the others fade by their state.
    ModelCover cover = ModelCover::Whole;
    /// How much of a faded part shows, 0 to 1.
    float shown = 1.0f;
    /// The lamps with a Lamp::bearerReach do not light it.
    bool bearsLamp = false;
};

/**
 * ModelPart::culling for a decal: the faces of its box that are turned away from the eye stay, those an eye inside the box sees too. A model
 * that is mirrored turns them over.
 *
 * @param ofPlace  the determinant of the matrix from the decal to the view
 * @param ofView   that of the way from the world to the view
 */
constexpr uint32_t CullingOfDecal(float ofPlace, float ofView) {
    constexpr uint32_t OF_THE_BACK = 1;
    constexpr uint32_t OF_THE_FRONT = 2;
    const bool isMirrored = (ofPlace < 0.0f) != (ofView < 0.0f);
    return isMirrored ? OF_THE_BACK : OF_THE_FRONT;
}

/** The draws of the newer models of a pass. */
struct ModelView {
    /// The one the buildings of the view were given, with its fogs: the renderer has the rest of it from them.
    ModernPrograms::SceneFrame frame;
    std::span<ModelViewSurface> surfaces;
    std::span<const ModernPrograms::ModelState> states;
    /// One for each copy, and where its matrices are: ModelRun::bonesOfCopy of them.
    std::span<const ModernPrograms::ModelPlacement> places;
    std::span<const C44Matrix* const> bones;
    std::span<const ModelRun> runs;
    std::span<const ModelPart> parts;
    /// The pass that writes depth and normals before the colours, into the targets of now: the parts that are opaque or cut out and
    /// drawn whole, and whose colours would be drawn as well. CanDraw says no to the others.
    bool prepass = false;
    /// The sheets that are laid on what is behind them, and nothing else: after what is solid and takes them, and before what covers them.
    /// They are drawn on the depth of the prepass, and without one CanDraw says no to all.
    bool decals = false;
};

/** Parts of the last ModelView. */
struct ModelCounts {
    uint32_t drawn = 0;
    /// Their programs are on their way.
    uint32_t loading = 0;
    /// The programs have nothing for them, or the card refused.
    uint32_t refused = 0;
    /// No memory, no picture yet, or no frame of the buildings to share.
    uint32_t notReady = 0;
    /// What was written for them, in bytes.
    uint64_t bytes = 0;
};

/**
 * Draws the newer models with the programs of the player's files, part by part: what it does not draw is left to the caller. It never
 * waits. On the main thread, outside of jobs.
 */
class ModelRenderer {
    public:
    enum class Kind : uint8_t {
        Ready,
        /// Its programs or its pipeline are on their way: ask again in the next frame.
        Later,
        /// Nothing draws it here.
        Never,
    };

    /// How many copies a run may have, for so many matrices a copy.
    static constexpr uint32_t MostCopies(uint32_t bonesOfCopy) {
        const uint32_t byMatrices = ModernPrograms::MODEL_MAX_MATRICES / static_cast<uint32_t>(ModernPrograms::ModelCopyMatrices(bonesOfCopy));
        return byMatrices < ModernPrograms::MODEL_MAX_COPIES ? byMatrices : ModernPrograms::MODEL_MAX_COPIES;
    }

    /// False once it is known that the player has no such programs, or none for this device. It is asked for again now and then.
    virtual bool HasPrograms() = 0;
    /// What the buildings will ask of the next picture: FindKind judges with it. Without, with that of the last picture.
    virtual void SetQuality(const ModernPrograms::BuildingQuality& quality, const ModernPrograms::SceneWays& ways) = 0;
    /**
     * From now on what is asked and prepared is a model of the sky, with the quality and the frame of one (modern-programs/Sky.h): around the
     * eye, without a fog, just before the cleared depth and without writing it.
     *
     * @param view  with the clip space of the game; null for the models of the world again
     */
    virtual void SetSky(const ModernPrograms::SkyView* view) = 0;
    /**
     * Whether a part of this kind would be drawn into the targets of now, with the quality that was last set or drawn with. It asks for
     * what is missing.
     */
    virtual Kind FindKind(const ModernPrograms::ModelMaterial& material, ModernPrograms::ModelVertices vertices, bool namesBones, ModelCover cover) = 0;
    /**
     * Asks ahead for what a part of this kind that is not blended needs to fade, ModelCover::DepthOnly and Faded, for the targets of
     * now: it is made once nothing is left to make of what is drawn already.
     */
    virtual void AskFaded(const ModernPrograms::ModelMaterial& material, ModernPrograms::ModelVertices vertices, bool namesBones) = 0;
    /**
     * The same for the targets the models of the world were last drawn into, whatever is drawn now: Later as long as none was. It
     * asks for what is missing, and nothing else: no memory is kept in use by it.
     */
    virtual Kind FindWorldKind(const ModernPrograms::ModelMaterial& material, ModernPrograms::ModelVertices vertices, bool namesBones) = 0;
    /// As FindKind, for a sheet that is laid on what is behind it. Never for one whose shader these programs cannot do.
    virtual Kind FindDecalKind(const ModernPrograms::ModelMaterial& material) = 0;
    /**
     * Makes the parts of a pass ready, before any of them is drawn. What `view` points to is read during the call alone, but for the
     * memory of the buffers. The buildings have prepared their picture of the same view before, even without a part.
     *
     * @return how many can be drawn
     */
    virtual uint32_t Prepare(const ModelView& view) = 0;
    /// False for all parts once the frame was cut in two or draws to something else: Prepare has to be called again.
    virtual bool IsCurrent() const = 0;
    virtual bool CanDraw(uint32_t part) const = 0;
    /// Before the first Draw, and after a draw of anything else.
    virtual void Begin() = 0;
    /// One that CanDraw says yes to.
    virtual void Draw(uint32_t part) = 0;
    virtual ModelCounts Counts() const = 0;

    protected:
    ~ModelRenderer() = default;
};
