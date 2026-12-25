#pragma once

#include <cstdint>
#include <span>

class CM2Model;
class CM2Scene;
struct M2Element;

/**
 * Draws the opaque batches of the models with our own programs, those of one batch of a file in one draw: each model has its own bones,
 * colors, light, textures and texture matrices.
 *
 * Whoever makes the elements of the first pass marks those that may be drawn so (M2Element::GROUPED, where CanGroup allows it) and has
 * them sorted next to each other. The elements of a pass are then prepared at once, before any is drawn, and each group is drawn at
 * the place of its first element. What cannot be drawn so is left to the programs of the game, which draw it at its place.
 *
 * Two programs do not promise the same depth for the same surface, and the layers of a model pass an equal depth: what keeps a model
 * out while the pass is prepared leaves the whole model to the programs of the game. What is only found while a group is drawn, as a
 * texture replaced in the middle of the pass or a draw that is refused, leaves that group alone to them, for that frame: where it
 * lies over others of the model, one of the two may then hide the other.
 *
 * Only for the main thread, but for CanGroup.
 */
namespace ModelGroups {
    /// Of a pass.
    struct Counts {
        uint32_t groups = 0;
        /// The elements they stand for.
        uint32_t elements = 0;
        /// Groups of one element.
        uint32_t alone = 0;
        /// Of these, those of a model that joins its parts: no other has its triangles.
        uint32_t joined = 0;
        /// Elements that are marked and were left to the programs of the game.
        uint32_t left = 0;
    };

    /**
     * Whether the opaque batches of a model may all be drawn in groups in this frame. From any thread, between CM2Model::UpdateMaterials and
     * the next change of the model.
     *
     * It only asks the batches that are drawn (ModelDrawnBatches). One that is drawn as a part of another has the triangles of that one, but
     * no draw of its own that would have to pass its depth: it keeps no model out.
     */
    bool CanGroup(const CM2Model& model, bool projects);

    /**
     * Prepares the marked elements of a first pass that is about to be drawn, and forgets the pass before.
     *
     * @param order  the places of the elements of the pass, in the order they are drawn
     * @return the number of the pass, for Draw
     */
    uint32_t Write(const CM2Scene& scene, std::span<const M2Element> elements, std::span<const uint32_t> order);

    /**
     * Draws the group that starts at an element of a pass. They are asked for in the order of the pass. It leaves the states of the client's
     * own draws as they are, but for the buffers.
     *
     * @param index  in the order
     * @return how many places of the order are done with. 0 when the element is to be drawn with the programs of the game
     */
    uint32_t Draw(uint32_t pass, uint32_t index);

    /**
     * Prepares the marked elements of a first pass as Write does, for targets that take a distance and a normal in place of a colour,
     * and draws at once the groups that are solid or cut out and write their depth. The pass is forgotten after it: its colours are
     * prepared by a Write of their own.
     *
     * @return how many groups it drew
     */
    uint32_t DrawDepths(const CM2Scene& scene, std::span<const M2Element> elements, std::span<const uint32_t> order);

    /// Of the last pass that had any, until the next Write.
    const Counts& LastCounts();
}
