#pragma once

#include <cstdint>
#include <span>

class CMapChunk;
class CMapRenderChunk;

/**
 * Has the ground of the newer maps drawn by the device from memory of its own (GroundRenderer.h), in place of the drawing
 * of one chunk or two at a time. What the device gives back in a frame is drawn as before, in the same frame.
 *
 * It is a choice of the player (the setting modernGround), read when a map is loaded: 0 for the older drawing, 1, the default, for
 * our own programs, 2 for those of the newer client where the player has them. The latter take the shadows of buildings and the
 * light of lamps from pictures of the screen that nothing makes yet: the ground goes without both. On an older map, and at 0,
 * nothing is told to the device and nothing is kept. All of it is for the main thread.
 */
namespace GroundDraw {

/// Whether this map is drawn so. Read by the inline function below, written by Load and Unload.
extern bool g_on;

/** Once the file of the map has been read, before its first tile is. */
void Load();
/** Once the chunks of the map are gone. */
void Unload();

/// Whether the device may draw a chunk, now or later: never one without layers.
bool MayDraw(const CMapChunk& chunk);

/** A new culling starts. */
void StartView();
void KeepChunk(CMapChunk& chunk);

/**
 * The culling keeps a chunk for drawing.
 *
 * @return false for one that is to be drawn as before
 */
inline bool Keep(CMapChunk& chunk) {
    if (!g_on || !MayDraw(chunk)) {
        return false;
    }

    KeepChunk(chunk);
    return true;
}

/**
 * Draws what was kept since StartView. Before the other draws of the view, once the shadow maps are drawn.
 *
 * @return the chunks that are to be drawn as before, good until the next call
 */
std::span<CMapChunk* const> Draw();

/** What became of the chunks of the last view. */
struct Counts {
    uint32_t visible = 0;
    /// By the device.
    uint32_t drawn = 0;
    /// Kept, and given back.
    uint32_t left = 0;
    /// Never kept: without layers, or while something is shown that only the drawing as before knows.
    uint32_t others = 0;
};

const Counts& LastView();

#ifdef WOWDECOMP_DEBUG_FEATURES
/** A draw as before, of one chunk or two, has begun. */
void CheckDrawnAsBefore(const CMapRenderChunk& renderChunk);
/** The ground of the view is drawn: each visible chunk has to be, once. */
void CheckView();
/// How many chunks were not drawn, or more than once, since the client started.
uint32_t Faults();
#endif

} // namespace GroundDraw
