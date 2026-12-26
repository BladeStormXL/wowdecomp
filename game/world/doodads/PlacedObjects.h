#pragma once

#include <cstdint>

class CMapChunk;

/**
 * The props that the table GameObjects.db2 places on a map, beside those its tiles name.
 *
 * Only a map that names its files by number has them: the table is of the newer world, and its rows for the maps of the 3.3.5 client
 * fit no ground of theirs. A row is tied to the chunks its box touches, as a tile ties its models to its chunks: it is one prop, made with
 * the first of them, gone with the last, and drawn, lit and walked into as the models of the tiles are.
 *
 * They are props and nothing else: no server knows them, and nobody can use them. A row that does something when it is used is left out. A
 * server that spawns the object of a row itself would show it twice: its row must then not be in the table.
 */
namespace PlacedObjects {

/** Registers the setting modernPlacedObjects. Once, with the other settings of the world. */
void Register();

/** Sorts the rows of the map by chunk. Once the file of the map is read, before any of its chunks is made. */
void LoadMap(int32_t mapId);

/** Ties the rows of a chunk to it. While the chunk is made. */
void Place(CMapChunk& chunk);

} // namespace PlacedObjects
