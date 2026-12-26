#pragma once

#include <cstdint>
#include <span>
#include "engine/graphics/device/GroundRenderer.h"

/// The most tiles a view shows: more than the farthest one has around it.
constexpr uint32_t FAR_GROUND_MOST_TILES = 128;

/** A part of a tile a view shows: a range of its indices. */
struct FarGroundPiece {
    uint32_t tile = 0;
    uint32_t firstIndex = 0;
    uint32_t indexCount = 0;
};

/**
 * Draws the ground seen from far of the newer maps, a tile from one mesh with one picture of its colours and one of its normals, with the
 * programs of the player's files. There is no other way to draw it: without them nothing is drawn, and the caller keeps its full ground.
 * All of it is for the main thread, outside of jobs.
 *
 * Every view is one number, from Prepare to its draws: views do not know each other, and any number of them may be made ready before the
 * first is drawn.
 */
class FarGroundRenderer {
    public:
    enum class Programs {
        /// Ask again: they are on their way.
        Later,
        Ready,
        /// The player has none, or the card refuses them, which it may only say once a view is made ready: for good.
        Never,
    };

    /// Once, before the first tile: as GroundRenderer::SetTextures.
    virtual void SetTextures(GroundRenderer::FindTexture find) = 0;
    /// The first call asks for them. It never waits.
    virtual Programs FindPrograms() = 0;
    /// It changes when every tile that was told is lost, as with a lost device.
    virtual uint32_t Generation() const = 0;

    /**
     * Copies a tile to the card. A number that is there already is replaced.
     *
     * @param corner   the north west corner in the world, at height 0
     * @param colours  as `normals`, it lives until the tile is gone. Both may still be loading
     * @param places   of the vertices, relative to the corner
     * @return         false without the memory for it: the tile is not there
     */
    virtual bool TileMade(uint32_t tile, const C3Vector& corner, HTEXTURE colours, HTEXTURE normals, std::span<const C3Vector> places, std::span<const uint16_t> indices) = 0;
    virtual void TileGone(uint32_t tile) = 0;
    virtual void Clear() = 0;
    /// Its mesh and both its pictures are there. Asking has the pictures loaded.
    virtual bool IsReady(uint32_t tile) = 0;

    /**
     * Makes a view ready. All that it needs is there once this returns a number: what draws it later does not fail for want of something.
     *
     * @param view    GroundView::view and GroundView::light are not read
     * @param pieces  those of a tile follow each other; at most FAR_GROUND_MOST_TILES tiles, all of them ready
     * @return        the number of the view until the end of the frame; 0 when nothing of it will be drawn
     */
    virtual uint32_t Prepare(const GroundView& view, std::span<const FarGroundPiece> pieces) = 0;
    /**
     * Draws a view into the targets Prepare was called with.
     *
     * @param afterPrepass  as for GroundRenderer::Draw
     * @return              false when these are other targets, or there is no pass to draw in
     */
    [[nodiscard]] virtual bool Draw(uint32_t view, bool afterPrepass) = 0;

    protected:
    ~FarGroundRenderer() = default;
};
