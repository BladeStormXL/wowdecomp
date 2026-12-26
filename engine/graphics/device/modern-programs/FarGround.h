#pragma once

// The programs of the ground seen from far, and what they read: a tile is one mesh with one picture of its colours and one of
// its normals, from the coarse file of the tile. No layers and no weights. Nothing here knows a graphics device: the caller
// owns the memory, the addresses and the slots.
//
// Light, fogs and shadow of the sun are made as those of the near ground (Ground.h), from the same rows, but for this:
//
//   - the colours take the normals of the picture as they are, in the world's axes: the block of the light is one of its own,
//     with its directions in these axes (FillFarGroundLight);
//   - there is no highlight and no occlusion: of the mask, only the shadow of the sun is read;
//   - no baked shadow and no vertex colours: the picture of the colours has the vertex colours in it already;
//   - of the lamps, Frame::light1 is multiplied by its own alpha before it is added to Frame::light0, where the near ground adds
//     both as they are. What writes that picture writes 1 in its alpha, or its lamps are weaker here than on the near ground.
//
// Five blocks are those of the near ground, the same bytes, so one copy of each serves both: FillGroundFogChoice,
// FillGroundScene, FillGroundExtraLight, FillGroundProjection, and what is given to the registers that are not read. The one of
// FillGroundExtraLight serves both only while it is all zeros: these programs take its direction in the world's axes.

#include <cstddef>
#include <cstdint>
#include <span>
#include "engine/graphics/device/modern-programs/Frame.h"
#include "engine/graphics/device/modern-programs/Ground.h"
#include "engine/graphics/device/modern-programs/Layout.h"

namespace ModernPrograms {

/// The side of a tile, in world units.
constexpr float FAR_GROUND_TILE_SIDE = GROUND_CHUNK_SIDE * 16.0f;

/**
 * A tile.
 *
 * Its vertices hold one thing, in both passes and in the maps of the sun: the place, three numbers at location 0, in the
 * space of the tile: the world's axes and units, from @ref corner on. So x and y go from 0 at the north west corner down to
 * -FAR_GROUND_TILE_SIDE, x to the south and y to the east, and vertices once made stay as they are when Frame::origin moves.
 * The programs read them as vertices: they know no number of a vertex, and compute no place from one.
 */
struct FarGroundTile {
    /// The north west corner, a world place. With z at 0, the heights of the vertices are those of the world.
    Vector3 corner;
    /// Slots in the shared image array. Both pictures cover the tile once, u to the east and v to the south.
    uint32_t colours = 0;
    /// As the files have it, each from 0 to 1 for -1 to 1: red is how much the normal leans to the east, green up, blue to the
    /// south. The colours read it without making it of length 1, the prepass makes it so.
    uint32_t normals = 0;
};

// ---------------------------------------------------------------------------------------------------------------
// The choice of programs
// ---------------------------------------------------------------------------------------------------------------

/// What decides the programs of a tile.
struct FarGroundKind {
    /// The pixel program reads the screen's shadow mask. Where no mask is drawn, a white one does the same.
    bool shadowMask = true;
    /// The pass that writes depth and normals before the colours (Passes.h). It reads the picture of the normals and turns it to
    /// view space. The record of the vertex stage serves both passes; that of the pixel stage is filled for each.
    bool prepass = false;

    bool operator==(const FarGroundKind&) const = default;
};

/// The programs of a tile. Every kind has some. Nothing is opened, printed or kept: the same kind gives the same programs.
ProgramPair ChooseFarGroundPrograms(const FarGroundKind& kind);

/// Into a map of the sun a tile goes as SunCasterPlaces::One (SunMaps.h), which reads the place alone, at the same location,
/// with this as the way from its vertices to ground space.
Matrix FarGroundToGround(const Frame& frame, const FarGroundTile& tile);

// ---------------------------------------------------------------------------------------------------------------
// The filling: as told in Ground.h
// ---------------------------------------------------------------------------------------------------------------

/// The sizes of the blocks.
constexpr size_t FAR_GROUND_PLACE_BYTES = 112;
constexpr size_t FAR_GROUND_SCREEN_BYTES = 32;
constexpr size_t FAR_GROUND_TURN_BYTES = 48;
constexpr size_t FAR_GROUND_LIGHT_BYTES = LIGHT_BYTES;

/**
 * Vertex stage, a block for each tile and view: from the vertices to view space, and from the vertices to the pictures.
 * Written in one copy, never read.
 */
bool FillFarGroundPlace(const Frame& frame, const FarGroundTile& tile, std::span<std::byte> to);

/**
 * Pixel stage of the colours, a block for the frame: the size of the screen. Written in one copy, never read.
 */
bool FillFarGroundScreen(const Frame& frame, std::span<std::byte> to);

/**
 * Pixel stage of the prepass, a block for the frame: how the view turns the normals. Written in one copy, never read.
 */
bool FillFarGroundTurn(const Frame& frame, std::span<std::byte> to);

/**
 * Pixel stage of the colours, a block for the frame: the sun and the three ambient colours, in the world's axes. With the
 * light of the near ground in its place, the light would turn with the view. Written in one copy, never read.
 */
bool FillFarGroundLight(const Frame& frame, std::span<std::byte> to);

/// Where the caller has put the blocks of the pixel stage: addresses the graphics card reads, multiples of 16.
struct FarGroundPixelBlocks {
    uint64_t screen = 0;
    /// Read by the prepass alone, which reads no other block.
    uint64_t turn = 0;
    uint64_t fogChoice = 0;
    uint64_t scene = 0;
    uint64_t extraLight = 0;
    /// Of FillFarGroundLight.
    uint64_t light = 0;
    /// Given to the registers these programs do not read.
    uint64_t unread = 0;
};

/// The same for the vertex stage: multiples of 16 as well.
struct FarGroundVertexBlocks {
    uint64_t place = 0;
    uint64_t projection = 0;
    uint64_t unread = 0;
};

/**
 * The record of a tile's draw for the pixel stage of a pass, RECORD_BYTES long (Layout.h). Both pictures take
 * Frame::clampSampler: with one that repeats, the edge of a tile would show the other edge of its picture. Written in one
 * copy, never read.
 */
bool FillFarGroundPixelRecord(const Frame& frame, const FarGroundTile& tile, const FarGroundKind& kind, const FarGroundPixelBlocks& blocks, std::span<std::byte> to);

/**
 * The record of a tile's draw for the vertex stage of both passes, RECORD_BYTES long. Written in one copy, never read.
 */
bool FillFarGroundVertexRecord(const Frame& frame, const FarGroundVertexBlocks& blocks, std::span<std::byte> to);

} // namespace ModernPrograms
