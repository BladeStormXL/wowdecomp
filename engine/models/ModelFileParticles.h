#pragma once

#include <cstdint>
#include <span>

class C44Matrix;
class CM2Scene;
struct M2Element;
struct ModelEmitter;

/**
 * Draws the particles of the newer files with the particle programs of the player's files (FileParticleRenderer.h). The emitters
 * are those of the game, which move them as it moves the particles of a stock file; their elements are marked
 * (M2Element::FILE_PARTICLES) and nothing else ever draws them: what cannot be drawn this way is left out and counted.
 *
 * The elements of a pass are prepared at once, before any is drawn, and each emitter is drawn at the place of its element.
 *
 * Only for the main thread, but for Gravity and IsWanted.
 */
namespace ModelFileParticles {
    /// Of a frame.
    struct Counts {
        /// Marked elements of all passes.
        uint32_t emitters = 0;
        uint32_t drawn = 0;
        /// Their programs or a picture were on their way.
        uint32_t late = 0;
        /// Nothing draws them: no programs of the player, the card refused, or no frame of the view.
        uint32_t refused = 0;
        /// The file names no first texture for them, or one that the model does not have.
        uint32_t noTexture = 0;
        /// A blend the programs are not known to draw.
        uint32_t otherBlend = 0;
        /// Emitters whose file gives their particles neither a head nor a tail, those of the stock files too: they are no elements.
        uint32_t withoutQuads = 0;
        uint32_t particles = 0;
        /// Drawn emitters that the colours of a room light.
        uint32_t roomLit = 0;
        /// Those that bend what is behind them, and how many of them were drawn. They count neither as late nor as refused.
        uint32_t bends = 0;
        uint32_t bent = 0;
    };

    /// Whether the player wants them at all. Null: yes.
    void SetSetting(bool (*enabled)());
    /// How well the particles that bend what is behind them do it (ModernPrograms::BendSettings::refraction), read once a pass that has some.
    /// Null: as well as they can. With 0 they are not drawn at all, for their texture is no picture to be seen.
    void SetBending(uint32_t (*quality)());
    /// For the tools: false draws no particle of a newer file.
    void SetEnabled(bool enabled);
    /// False when the player turned them off: they get no elements, and are only moved. From any thread.
    bool IsWanted();
    /// Counts emitters that Counts::withoutQuads is about.
    void CountWithoutQuads(uint32_t emitters);

    /**
     * The gravity the game moves the particles of an emitter with, from a key of the file: a number in a stock file, and in a
     * newer one a direction and a strength packed in four bytes, of which the part along the axis of the height is taken. The game
     * has no gravity to the sides. From any thread.
     */
    float Gravity(const ModelEmitter& emitter, float key);

    /**
     * Prepares the marked elements of a pass that is about to be drawn, and forgets the pass before.
     *
     * @param toView  the view of the scene, before the draws of the models replace it
     * @param order   the places of the elements of the pass, in the order they are drawn
     * @return the number of the pass, for Draw
     */
    uint32_t Write(const CM2Scene& scene, const C44Matrix& toView, std::span<const M2Element> elements, std::span<const uint32_t> order);

    /**
     * Draws the emitter of a marked element of a pass.
     *
     * @param index  in the order
     * @return false when nothing was drawn: the states of the device are as they were
     */
    bool Draw(uint32_t pass, uint32_t index);

    /**
     * Bends the picture of the world behind the particles that ask for it, all of the passes since the last call at once. Such an emitter is
     * no draw of its pass: it bends the blended things too. To be called once the last thing of the world is drawn, before the names, the
     * texts and what works on the finished picture. Without such a particle it does nothing. A scene that is not the world has none.
     *
     * @param underLiquid  the eye is in a liquid: nothing is bent then
     */
    void DrawBends(bool underLiquid);

    /// Of the frame being made, so far.
    const Counts& FrameCounts();
}
