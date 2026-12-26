#pragma once

#include <cstdint>
#include <span>
#include "engine/graphics/device/modern-programs/Building.h"
#include "engine/graphics/device/modern-programs/Model.h"
#include "engine/graphics/device/modern-programs/Scene.h"
#include "engine/graphics/device/modern-programs/Sky.h"

class C44Matrix;
class CM2Model;
class CM2Scene;
struct M2Element;
struct ModelData;
struct ModelDrawnBatch;
struct ModelDrawnBatches;

/**
 * Draws the models of the newer files with the programs of the player's files (ModelRenderer.h): the batches of one file for all the
 * models that show them, in the first pass, and one by one among the others in the passes that are blended.
 *
 * A model goes this way with all its batches or with none, in a frame: two programs do not promise the same depth for the same surface.
 * Decide says which, when the elements are made, and the elements of such a model are marked (M2Element::FILE_PROGRAMS). The elements of
 * a pass are then prepared at once, before any is drawn, and each draw is made at the place of its first element. What cannot be drawn
 * then is left to the programs of the game where they have something for it.
 *
 * A flat sheet that is laid on what is behind it, a crack or a stain, has no element: its box is drawn on the depth of the view, between
 * the models of the place and those that stand on it (DrawDecals).
 *
 * Only for the main thread, but for IsTaken, WasTaken and IsLaid.
 */
namespace ModelFilePrograms {
    /** What becomes of a flat sheet that a newer file lays on what is behind it (ModelBatch::F_PROJECTED_DECAL). */
    enum class DecalUse : uint8_t {
        /// It is drawn as it lies in the file, among the other batches.
        Kept,
        /// It is not drawn at all.
        Hidden,
        /// DrawDecals lays it on the solid things.
        Drawn,
    };

    /** What the world says of a scene of models. */
    struct Source {
        /// Whether the models of the scene may go this way at all: those of the world, on the maps the settings allow.
        bool (*applies)(const CM2Scene& scene) = nullptr;
        /**
         * The frame of the view that is drawn now, as the buildings of the view were given it. The buildings have made their picture
         * ready when it returns.
         *
         * @param toView  from what is relative to the camera
         * @return false when nothing can be drawn this way now
         */
        bool (*frame)(const C44Matrix& toView, ModernPrograms::SceneFrame& frame) = nullptr;
        /// Whether the models of the stock files go this way as well, where the scene applies. Null: never.
        bool (*stockToo)() = nullptr;
        /// What the buildings will ask of the picture of this frame, known before anything of it is made. Null: that of the last one.
        void (*quality)(ModernPrograms::BuildingQuality& quality, ModernPrograms::SceneWays& ways) = nullptr;
        /// Whether a model that stands outside has the light of its own lighting, on a map where what stands around it is drawn by the
        /// programs of the game. Null: never, it has the light of the frame.
        bool (*ownLight)() = nullptr;
        /// Makes that light like the one of what stands around. It is given the light of the frame with the sun and the ambient colours
        /// of the lighting in it.
        void (*fitLight)(ModernPrograms::Light& light) = nullptr;
        /// Whether the models give their depth and their normal to the pass before the colours, where there is one. Null: never.
        bool (*prepass)() = nullptr;
        /// The model at the root of the one the lamps with a Lamp::bearerReach do not light, when there is such a lamp. Null: never.
        const CM2Model* (*lampBearer)() = nullptr;
        /// What becomes of the decals of the frame that begins: Drawn where its view will most likely have a depth to lay them on. Null: Kept.
        DecalUse (*decals)() = nullptr;
        /// Whether decals are laid on a model, as on the ground: it is a part of the place. The others stand on them, and cover them. Null: all
        /// take them.
        bool (*takesDecals)(const CM2Model& model) = nullptr;
    };

    /// Of a pass.
    struct Counts {
        uint32_t draws = 0;
        /// The elements they stand for.
        uint32_t elements = 0;
        /// Elements that are marked and were left to the programs of the game, or out.
        uint32_t left = 0;
        /// Models that were not taken in the frame because something of theirs was on its way.
        uint32_t late = 0;
        /// The sheets DrawDecals laid on what is behind them, which are not among the draws. Of FrameCounts alone.
        uint32_t decals = 0;
    };

    /** What draws the batches of a loaded model, where it stands. */
    struct Drawable {
        enum class Answer : uint8_t {
            /// Nothing of it is drawn: no program of the player's files and none of the game.
            No,
            /// Some of it is drawn, by one or the other: the counts say how much.
            Yes,
            /// The programs of the player's files for it are being made, or the world was not drawn yet, and those of the game do not
            /// draw all of it.
            NotKnownYet,
            /// It has no batch to draw. What it shows, if anything, is particles and ribbons, which are not judged here.
            NoBatches,
        };

        Answer answer = Answer::No;
        /// Its batches that are drawn at all: ModelDraws::drawn.
        uint32_t batches = 0;
        /// All of them or none: a model goes that way whole. None where the scene does not apply, and while they are being made.
        uint32_t byFilePrograms = 0;
        /// Those the programs of the game draw, by an effect or by a formula: all but ModelDraws::leftOut.
        uint32_t byGamePrograms = 0;
    };

    void SetSource(const Source& source);

    /**
     * As long as it is there, all that is drawn are the models of a sky, those of the stock files as well: by the rules of
     * modern-programs/Sky.h, one batch after the other as their priorities and the file have them. One at a time, on the main thread.
     */
    class SkyScope {
        public:
        /// @param alpha  how much of the models is seen, which is in their fade already: CM2Model::SetFadeAlpha
        SkyScope(const ModernPrograms::SkyView& view, float alpha);
        ~SkyScope();
        SkyScope(const SkyScope&) = delete;
        SkyScope& operator=(const SkyScope&) = delete;
    };

    /// Whether there is a SkyScope now. From any thread, while none begins or ends.
    bool IsSky();
    /**
     * What can draw a model in a scene, as things are now: it changes with the map, the settings and the files of the player. The
     * programs are judged for the picture of the world as it was last drawn, whatever is drawn at the time of the call. Asking keeps
     * nothing alive and decides nothing for the frame: where Decide has an answer for the file in this frame it is taken, else each
     * batch is looked up, and programs that are missing are asked for.
     *
     * @param scene  the one the model is drawn in
     * @param model  its file is read, and its textures are those it is drawn with
     */
    Drawable FindDrawable(const CM2Scene& scene, const CM2Model& model);
    /// What a drawn batch of a newer file asks of the programs, without the pictures.
    ModernPrograms::ModelMaterial MaterialOf(const ModelData& data, const ModelDrawnBatches& drawn, const ModelDrawnBatch& batch);
    /**
     * The frame of the view that is drawn now, for who draws something else of the newer models with the programs of the player's
     * files: Source::frame, where the scene applies.
     *
     * @return false when nothing can be drawn this way now
     */
    bool FindFrame(const CM2Scene& scene, const C44Matrix& toView, ModernPrograms::SceneFrame& frame);
    /// For the tools: false draws the newer models as without these programs.
    void SetEnabled(bool enabled);
    /// For the tools: every draw fails, as it does without memory, and the elements go the other way one by one.
    void SetFailing(bool fails);

    /**
     * Whether a model goes this way in this frame. On the main thread, before its elements are made.
     */
    bool Decide(const CM2Scene& scene, CM2Model& model);
    /**
     * Whether all batches of a model have programs in this frame, whoever's: those Decide says yes to, or effects of the game. It is for who
     * leaves out what the model hides, asked where the model is about to be drawn, in the same SkyScope if there is one.
     */
    bool CanDraw(const CM2Scene& scene, CM2Model& model);
    /// What Decide said for this frame. From any thread.
    bool IsTaken(const CM2Model& model);
    /**
     * What Decide said the last time, of the model or else of its file, for what does not come in the order of the drawing: the shadows
     * and the clicks. A model behind the camera casts its shadow as it was last seen. From any thread, while no Decide runs.
     */
    bool WasTaken(const CM2Model& model);
    /**
     * Whether a batch of a model that is taken, or was, is a sheet DrawDecals lays on the solid things or one that is hidden: it has no
     * element, and no shadow. From any thread, while no Decide runs.
     *
     * @param batch  a number of CM2Model::GetDrawnPart
     */
    bool IsLaid(const CM2Model& model, uint32_t batch);

    /**
     * Prepares the marked elements of a pass that is about to be drawn, and forgets the pass before.
     *
     * @param toView  the view of the scene, before the draws of the models replace it
     * @param order   the places of the elements of the pass, in the order they are drawn
     * @return the number of the pass, for Draw
     */
    uint32_t Write(const CM2Scene& scene, const C44Matrix& toView, std::span<const M2Element> elements, std::span<const uint32_t> order);

    /**
     * Draws what starts at an element of a pass. They are asked for in the order of the pass.
     *
     * @param index  in the order
     * @return how many places of the order are done with. 0 when the element is to be drawn another way
     */
    uint32_t Draw(uint32_t pass, uint32_t index);

    /**
     * Draws the marked elements of a list into the pass that writes depth and normals before the colours, which is open: those that
     * are opaque or cut out, drawn whole, and whose colours these programs draw. It forgets the pass of the last Write.
     *
     * @param toView  the view of the scene
     * @return how many draws
     */
    uint32_t DrawDepths(const CM2Scene& scene, const C44Matrix& toView, std::span<const M2Element> elements, std::span<const uint32_t> order);

    /// Has DrawDecals lay the sheets of a model whose elements are made in this frame, at the level of detail it shows. On the main thread, once
    /// a frame and after Decide, which is also asked of models that are not drawn.
    void AddDecals(const CM2Scene& scene, CM2Model& model);
    /// Whether DrawDecals has something to draw in the scene, in this frame.
    bool HasDecals(const CM2Scene& scene);
    /// Source::takesDecals. What says no is drawn after DrawDecals: it is in the depth the sheets are laid on, and would be painted by them.
    bool TakesDecals(const CM2Model& model);
    /**
     * Lays the sheets of the models AddDecals was given in this frame on what was drawn: once in the view, after the solid things that take them and
     * before the others, the grass, and all that is blended. It forgets the pass of the last Write.
     *
     * @param toView  the view of the scene
     * @return how many draws
     */
    uint32_t DrawDecals(const CM2Scene& scene, const C44Matrix& toView);

    /// Of the last pass that had any, until the next Write.
    const Counts& LastCounts();
    /// Of all passes of the frame being made, so far.
    Counts FrameCounts();
    /// Of the frame being made: the models Decide left for later.
    uint32_t LateModels();
}
