#pragma once

#include <cstdint>

/**
 * A listener of the chunks of ground (TerrainChunkNotices.h) that keeps a copy of all it is told and checks it: the
 * numbers, the values against the files of the tiles read apart, the weights against those the old drawing puts in
 * its picture, and that every chunk made is gone when its map closes. Once a map is closed, the squares of one of its
 * tiles are made on one thread and taken on another, many times over.
 */
enum CHUNKS_MODE : int32_t {
    CHUNKS_OFF = 0,
    /// Listens from the start.
    CHUNKS_FROM_START = 1,
    /// Comes once the first scene is loaded, leaves a third of the way through each flight, comes back at two thirds.
    CHUNKS_LATE = 2,
    /// No check: a listener that expands the weights and the shadow as a renderer would. It comes once a scene is
    /// loaded, several times over, and the time of each notice is printed.
    CHUNKS_TIMED = 3,
    /// No check: the same listener from the start, for the time of a load and the memory.
    CHUNKS_EXPANDING = 4,
    /// No listener: once a scene is loaded, the squares of every tile of its map are made and checked against the files.
    CHUNKS_EVERY_TILE = 5,
};

void ChunksStart(int32_t mode);

/**
 * The scene is loaded and its camera is at x, y, z.
 *
 * @param fly       whether the camera then flies to flyX, flyY
 */
void ChunksSceneLoaded(const char* scene, float x, float y, float z, bool fly, float flyX, float flyY);

/** Whether a flight has started and is not over. */
bool ChunksFlying();

/**
 * A frame of the flight: checks what the world has against the copy, and moves the camera on.
 *
 * @return    false once the flight is over: the map is then to be closed at once, with what is still being read
 */
bool ChunksFly();

/** The map was closed: every chunk must be gone. */
void ChunksMapClosed(const char* scene);

/** Prints the counts. False when a check failed. */
bool ChunksEnd();
