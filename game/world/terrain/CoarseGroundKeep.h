#pragma once

#include <cstdint>
#include <span>
#include "engine/math/C3Vector.h"
#include "engine/models/DetailLevels.h"
#include "game/world/terrain/CoarseGround.h"
#include "game/world/terrain/CoarseGroundChoice.h"

/**
 * Who draws the coarse ground. A tile is its row on the map * 64 + its column.
 *
 * All is called on the main thread, from inside the keeper: none of these may call anything of CoarseGroundKeep, which is in the middle of
 * its lists. What a tile that comes or goes asks for is noted, and done after Update.
 */
class CoarseGroundListener {
    public:
    /**
     * How far it draws, in yards over the ground from the eye to the nearest place of a tile; less than 0 for nothing. Asked at each Update.
     * No tile past it is asked for nor chosen, so it should be where its projection ends, and a little more for the corners of the picture:
     * the projection ends at a depth, and a corner is farther than that. A tile the reach ends in is chosen whole.
     */
    virtual float Reach() const = 0;
    /// The ground lives, and does not change, until TileGone of its tile returns.
    virtual void TileMade(uint32_t tile, const CoarseGround& ground) = 0;
    /// Told for every tile that was told as made: when the camera leaves it behind and when the map is closed.
    virtual void TileGone(uint32_t tile) = 0;

    protected:
    ~CoarseGroundListener() = default;
};

/**
 * Keeps the coarse ground of the tiles around the camera, for who draws it.
 *
 * Nothing is opened, read or kept while nobody listens, nor on a map whose file does not name the files of its tiles by number: such a map
 * is what it was without all this. A tile without a coarse file, or whose file is refused, goes on with its full ground and the low detail
 * of the map.
 *
 * The files are read and checked by the job threads. All the rest is for the main thread, but for the counting of Choose, which it shares.
 */
namespace CoarseGroundKeep {

/// One listener at a time, which is told at once of every tile that is there; null for none, and all of it is dropped. A listener that is
/// replaced is told that its tiles are gone.
void Listen(CoarseGroundListener* listener);

/**
 * Asks for the tiles that come within the reach of the listener, the nearest first, takes those that were read, and drops those that are a
 * tile farther than the reach. Each time the full tiles are updated.
 */
void Update(const C3Vector& eye);

/** The map is closed: everything goes. */
void Unload();

struct TileChoice {
    uint32_t tile = 0;
    const CoarseGround* ground = nullptr;
    CoarseGroundChoice::Choice choice;
};

/**
 * What a view shows of the tiles that have a coarse ground and are within the reach the listener said at the last Update, in no given order.
 * The tiles that are not among them have their full ground as always, or the low detail of the map.
 *
 * @param isMain    the picture itself, which keeps what it showed the last time; not for a mirror nor for a map of the shadows
 * @return          good until the next call, or the next of Update, Listen and Unload
 */
std::span<const TileChoice> Choose(const DetailLevels::View& view, bool isMain);

struct Counts {
    uint32_t tiles = 0;
    uint32_t waiting = 0;
    /// Without a coarse file, or refused.
    uint32_t without = 0;
    size_t bytes = 0;
};

Counts Count();

} // namespace CoarseGroundKeep
