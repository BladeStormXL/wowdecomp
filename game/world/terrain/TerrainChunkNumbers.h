#pragma once

#include <cstdint>

class CMapChunk;

/**
 * The world's side of TerrainChunkNotices.h: where a chunk is made, where it goes, and where the culling keeps it.
 */
namespace TerrainChunkNumbers {

/// Whether anybody listens. Read by the inline test below, written by the notices.
extern bool g_listened;

/** Gives the chunk its number and tells the listeners of it. Once the chunk is whole. */
void Made(CMapChunk& chunk);

/** Tells the listeners the chunk is going and takes its number back. Before anything of the chunk is freed. */
void Gone(CMapChunk& chunk);

/** A new culling starts: nothing is in view yet. */
void StartView();

void AddToView(uint32_t number);

/** The culling keeps a chunk for drawing. */
inline void InView(uint32_t number) {
    if (g_listened) {
        AddToView(number);
    }
}

} // namespace TerrainChunkNumbers
