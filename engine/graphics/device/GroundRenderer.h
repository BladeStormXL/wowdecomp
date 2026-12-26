#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include "engine/graphics/device/modern-programs/Ground.h"
#include "engine/math/C3Vector.h"
#include "engine/math/CImVector.h"

// As engine/services/Types.h has it, which brings the whole client along.
struct HTEXTURE__;
using HTEXTURE = HTEXTURE__*;
class CGxTex;

/// The chunks on a side of the map: rows go with the world's x, columns with its y, and both fall as the number grows.
constexpr uint32_t GROUND_CHUNKS_PER_MAP_SIDE = 1024;
constexpr uint32_t GROUND_CHUNKS_PER_TILE_SIDE = 16;
/// More than the living chunks of any world. A chunk with this number or a higher one is not kept.
constexpr uint32_t GROUND_CHUNK_NUMBERS = 1u << 20;
/// Nine rows of nine corners, with a row of eight centres between two of them.
constexpr uint32_t GROUND_HEIGHTS = 9 * 9 + 8 * 8;
using ModernPrograms::GROUND_MAX_LAYERS;
/// The weights of a layer and the baked shadow are squares of this many places on a side, a byte a place, a row after the other.
constexpr uint32_t GROUND_SQUARE_SIDE = 64;
constexpr uint32_t GROUND_SQUARE_BYTES = GROUND_SQUARE_SIDE * GROUND_SQUARE_SIDE;

/// How the layers of a chunk are mixed.
using ModernPrograms::GroundMix;
/// Of a point as a row to the left of it.
using ModernPrograms::GroundMatrix;
/// The light and one of the fogs of the place, blended for the view: the programs of others read these, ours GroundView::light.
using ModernPrograms::GroundLight;
using ModernPrograms::GroundFog;

/** A layer of a chunk. */
struct GroundLayer {
    /// It may still be loading: Prepare gives the chunk back until all its pictures are there. With null that is for good.
    HTEXTURE color = nullptr;
    /// Null for a layer without heights: nothing waits for it.
    HTEXTURE heights = nullptr;
    /// The picture repeats 8 / scale times over the chunk.
    float scale = 1.0f;
    /// A height is its picture's * heightScale + heightOffset.
    float heightScale = 0.0f;
    float heightOffset = 1.0f;
    /// How far the picture moves in a second, in repeats, along the world's x and y. Zero for a layer that is still.
    float movementX = 0.0f;
    float movementY = 0.0f;
    /// It reflects what is around.
    bool reflects = false;
    /// It is not darkened by the light of the place.
    bool overbright = false;
};

/**
 * What the world says of a chunk of ground when it is made. All the memory it points to is the caller's, and read during the
 * call alone; the textures have to live until the chunk is gone.
 */
struct GroundChunk {
    /// Small and dense from 0. It may be given again as soon as the chunk is gone.
    uint32_t number = 0;
    /// On the whole map, 0 to GROUND_CHUNKS_PER_MAP_SIDE - 1.
    uint32_t row = 0;
    uint32_t column = 0;
    /// GROUND_HEIGHTS places on the world's z, so with the base height of the chunk added. What chunks share is made equal here.
    std::span<const float> heights;
    /// Three signed bytes a height, along the world's x, y and z in this order: 127 is a length of one.
    std::span<const int8_t> normals;
    /// GROUND_HEIGHTS colours, or none. Their alpha is not read: files have anything there.
    std::span<const CImVector> colors;
    /// A bit a cell, the one of column 0 and row 0 in the lowest, a row after the other.
    uint64_t holes = 0;
    /// Up to GROUND_MAX_LAYERS, in the order of the file. A chunk without any is not drawn here.
    std::span<const GroundLayer> layers;
    GroundMix mix = GroundMix::Heights;
    /// A square for each layer after the first: 255 where the layer has its full weight. Empty for a chunk of one layer.
    std::span<const uint8_t> weights;
    /// A square, or nothing: 255 in the light, 0 in the shadow.
    std::span<const uint8_t> bakedShadow;
    /// Its overbright layers have to show as such. The programs of others know no such layer: our own draw a chunk that has one.
    bool showsOverbright = false;
};

/**
 * A camera, as values. The matrix from the world to the view is not among them: the ground makes it, from the turn and from the place
 * less an origin it chooses near the camera, since one made from places of the map would hold them rounded.
 */
struct GroundCamera {
    /// In the world.
    C3Vector place = { 0.0f, 0.0f, 0.0f };
    /// Directions of the world to those of the view, where x is right, y is up and z is forward. It turns only: its last four numbers
    /// are not read.
    GroundMatrix turn;
    /// From the view to the clip space of the target, y up, with the depth the target holds: ViewGpu::viewProjection goes there too.
    GroundMatrix viewToClip;
};

/** A picture of the ground. */
struct GroundView {
    /// From WorldRenderer::AddView and AddLight, for this frame. Our own programs read these two.
    uint32_t view = 0;
    uint32_t light = 0;
    /// Of `light`: it has a shadow, and how many local lights. Programs of others get both from pictures of the screen, which are drawn for a
    /// view that has one of the two.
    bool hasShadow = false;
    uint32_t lamps = 0;
    /// The most local lights a chunk receives, those nearest to its middle: up to 8.
    uint32_t lampsOfChunk = 3;
    /// The side of these pictures, to that of the target. With less than 1 a shadow is coarser, and comes a little over an edge.
    float lightingScale = 1.0f;
    /// What the records of the view and of the light are relative to, in the world.
    C3Vector origin = { 0.0f, 0.0f, 0.0f };
    /// The same picture as `view`, and that of the last frame. In the first one of a scene both are the same.
    GroundCamera camera;
    GroundCamera lastCamera;
    /// The same place as `light`. The colours of a pixel in several fogs are those of the first: the strongest comes first.
    GroundLight placeLight;
    std::span<const GroundFog> fogs;
    /// In seconds, for the layers that move.
    double time = 0.0;
    /// Of the target. The blocks of the chunks have the size of the first view of a submission, for its other views too. When that is
    /// another than in the submission before they are written again as they are shown: two sizes that take turns cost that each time.
    /// The pictures of the shadows and of the lamps have that size as well: the largest view has to be the first.
    uint32_t width = 0;
    uint32_t height = 0;
    /// The passes over the screen give the mask and the light image the programs of others read: no picture of the shadows and of the lamps
    /// is drawn here for them.
    bool screenPasses = false;
};

/**
 * Draws the ground of the newer maps from what it keeps on the card for each chunk. The world says when a chunk is made and when it is
 * gone; nothing of a chunk changes in between. All of it is for the main thread, outside of jobs.
 */
class GroundRenderer {
    public:
    /// The texture of the device behind one of the client. It is asked for the pictures of a chunk once a view has shown it, then in every
    /// frame, and starts what a first use starts. Null while there is none.
    using FindTexture = CGxTex* (*)(HTEXTURE texture);

    /// Once, before the first chunk.
    virtual void SetTextures(FindTexture find) = 0;
    /**
     * For tests and measures: has our own programs draw the ground even where the player has those of the newer client. The client
     * never asks for it. From the next submission on; the chunks are given back for some frames meanwhile.
     */
    virtual void UseOwnPrograms(bool own) = 0;
    /**
     * Whether others have programs for the plain ground of the stock files, which has few layers and is never mixed by heights: false once it
     * is known that they have none for one of its mixes or that the card refuses them, and our own would draw that ground.
     */
    virtual bool HasProgramsForStock() = 0;
    /**
     * Memory for the squares of the next chunk: its weights, then its baked shadow. It may be written in any order, and holds until
     * ChunkMade returns. A chunk without squares need not ask for any.
     *
     * @param count  GROUND_MAX_LAYERS at most
     * @return count * GROUND_SQUARE_BYTES bytes, whose values are not set
     */
    virtual std::span<uint8_t> Squares(uint32_t count) = 0;
    /**
     * @param chunk  its weights and its baked shadow may be anywhere: most often they are in what Squares gave
     */
    virtual void ChunkMade(const GroundChunk& chunk) = 0;
    virtual void ChunkGone(uint32_t number) = 0;
    /**
     * Forgets all chunks and gives their memory back, for a world that goes on without telling. New ones may be told at once. Not
     * needed after ChunkGone for each: the memory goes some seconds after the last one.
     */
    virtual void Clear() = 0;
    /**
     * It changes when all that was told is lost, as with a lost device: every living chunk has to be told again.
     */
    virtual uint32_t Generation() const = 0;

    /**
     * Has the pictures of chunks loaded that no view shows yet, but may soon: they are then drawn from their first frame on. Asked in every
     * frame, it takes nothing.
     */
    virtual void Expect(std::span<const uint32_t> numbers) = 0;

    /**
     * Makes a view ready. It may close the pass under way: so before the first draw of the view. All that `view` points to is read
     * during the call alone, and so is `visible`, before FindTexture is called for the first time.
     *
     * @param visible  the numbers of the chunks the view shows, each once, in any order. Unknown ones are given back.
     * @return those Draw will not draw, for whoever has another way to draw them; good until the next Prepare
     */
    virtual std::span<const uint32_t> Prepare(const GroundView& view, std::span<const uint32_t> visible) = 0;
    /**
     * Draws the chunks the last Prepare kept. It belongs to that Prepare: to the same targets, of the same formats and samples, and
     * before the device submits what is recorded, which a new target, a question to the card or the end of a picture may do.
     *
     * @param afterPrepass  DrawPrepass drew the same chunks in this frame, into the depth buffer these targets have: where all of them
     *                      were in it, they are tested for the same depth and write none
     * @return false when it drew nothing, for one of these reasons or without a pass to draw in: then the chunks Prepare kept are to be
     *     drawn the other way as well. True when there was nothing to draw
     */
    [[nodiscard]] virtual bool Draw(bool afterPrepass = false) = 0;
    /// Whether Draw, called now, would draw what the last Prepare kept: for a caller whose Draw comes after other draws of the frame.
    virtual bool CanDraw() const = 0;

    protected:
    ~GroundRenderer() = default;
};
