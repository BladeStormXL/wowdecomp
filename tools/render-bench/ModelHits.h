#pragma once

#include <cstdint>

/**
 * What the lines of a mouse hit on the models that the last frame drew, as text: one line of the file for each of them, every float as
 * its bits.
 *
 * Two builds that answer the same give the same file, byte for byte. A line goes from the eye through a point near one of the models, chosen
 * by a generator that starts the same in every run, and asks in turn for all of the triangles, for those of the opaque materials, for
 * those of the others, and twice over as the game does for what the mouse points at, with the surfaces moved out by their normals the
 * second time.
 *
 * @param path      the file written
 * @param scene     for the counts it prints
 * @param count     how many lines
 * @return          false when the file cannot be written, or no line hits a model
 */
bool ModelHitsWrite(const char* path, const char* scene, uint32_t count);

/**
 * Writes the models that the last frame drew, a line each: its file, where it is in the world and on the picture (from -1 to 1 across
 * and from -1 to 1 down, as the projection gives it), how far it is, its size, its opacity, and how many of its batches there are and
 * how many of them nothing draws.
 *
 * @return false when the file cannot be written
 */
bool ModelSeenWrite(const char* path);
