#pragma once

// Which programs a chunk of ground takes, and what these programs read: the constant blocks and the two records of
// a draw. Nothing here knows a graphics device: the caller owns the memory, the addresses and the slots.

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include "engine/graphics/device/modern-programs/Frame.h"
#include "engine/graphics/device/modern-programs/Layout.h"
#include "engine/graphics/device/modern-programs/Program.h"

namespace ModernPrograms {

/// The ground's names for what Frame.h has for all things.
using GroundVector2 = Vector2;
using GroundVector3 = Vector3;
using GroundMatrix = Matrix;

/// The side of a chunk, in world units.
constexpr float GROUND_CHUNK_SIDE = 100.0f / 3.0f;
constexpr uint32_t GROUND_MAX_LAYERS = 8;
constexpr uint32_t GROUND_MAX_FOGS = MAX_FOGS;
constexpr uint32_t GROUND_MIXED_FOGS = MIXED_FOGS;

using GroundFog = Fog;
using GroundLight = Light;

/// The vertices of the ground are in ground space.
using GroundFrame = Frame;

/// The pictures of a chunk take consecutive slots from GroundChunk::pictures on. The programs work on whole sets of
/// four layers, whatever GroundChunk::layers is: they read the weights of a set, with GroundMix::Heights all four of
/// its heights, and with GroundMix::Over all four of its colours. So the slots of the layers a chunk does not have hold
/// a valid picture too. Only two groups are never read and need none: the heights without GroundMix::Heights, and
/// slots 9 to 16 of a run of 26.
///
/// The weights: red, green and blue are layers 1 to 3, and 0 for a layer the chunk does not have. Layer 0 has none.
constexpr uint32_t GROUND_WEIGHTS_SLOT = 0;
/// The colour of layer 0 to 3, then their heights, in alpha (the colour picture again for a layer without heights).
constexpr uint32_t GROUND_COLOURS_SLOT = 1;
constexpr uint32_t GROUND_HEIGHTS_SLOT = 5;
/// Layers 4 to 7 have the same three groups this much further. In their weights, alpha is layer 4, and red, green and
/// blue are layers 5 to 7; 0 for a layer the chunk does not have.
constexpr uint32_t GROUND_SECOND_SET_SLOT = 17;
constexpr uint32_t GROUND_SLOTS_UP_TO_4_LAYERS = 9;
constexpr uint32_t GROUND_SLOTS_UP_TO_8_LAYERS = 26;

/**
 * A chunk.
 */
struct GroundChunk {
    /// The north west corner, a world place like the origin; only x and y are read, minus the origin's.
    GroundVector3 corner;
    /// 1 to GROUND_MAX_LAYERS.
    uint32_t layers = 1;
    bool vertexColours = false;
    bool bakedShadow = false;
    /// A slot in the shared image array, read only with bakedShadow.
    uint32_t bakedShadowSlot = 0;
    /// How many times a layer's picture repeats over the chunk.
    std::array<float, GROUND_MAX_LAYERS> repeats = { 8.0f, 8.0f, 8.0f, 8.0f, 8.0f, 8.0f, 8.0f, 8.0f };
    std::array<float, GROUND_MAX_LAYERS> heightScale = {};
    /// 1 for a layer without heights. A layer whose scale and offset are both 0 could never show: it gets 1. With an
    /// offset of 0 and a scale above 0, a layer that is alone where its height is 0 divides 0 by 0, and that pixel is
    /// undefined: only the caller, who knows the pictures, can avoid it with a small offset.
    std::array<float, GROUND_MAX_LAYERS> heightOffset = { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
    /// How far a moving layer has moved, in repeats, along the world's x and y.
    std::array<GroundVector2, GROUND_MAX_LAYERS> shift = {};
    /// The first slot of the chunk's run of pictures in the shared image array.
    uint32_t pictures = 0;
};

// ---------------------------------------------------------------------------------------------------------------
// The choice of programs
// ---------------------------------------------------------------------------------------------------------------

/// How the layers of a map are mixed.
enum class GroundMix : uint8_t {
    /// Each layer over the one before: maps without large weights.
    Over,
    /// The weights, sharpened: maps with large weights and no heights.
    Weights,
    /// The weights times the height pictures: maps with heights.
    Heights,
};

/// What decides the programs of a chunk.
struct GroundKind {
    uint32_t layers = 1;
    GroundMix mix = GroundMix::Heights;
    /// The pixel program reads the screen's shadow mask. Where no mask is drawn, a white one does the same.
    bool shadowMask = true;
    /// A layer reflects its surroundings.
    bool reflects = false;
    /// A layer has a colour table.
    bool colourGrading = false;
    /// The pass that writes depth and normals before the colours (Passes.h). One pair of programs for every chunk, whatever
    /// its layers; they read the two blocks of the vertex stage as the colours fill them, and no block of the pixel stage, so
    /// the records of the colours serve. The vertices are at other locations: 0 the place, 1 the normal, 2 the two numbers
    /// that the colours have at 3; their colour is not read.
    bool prepass = false;

    bool operator==(const GroundKind&) const = default;
};

using GroundProgram = ProgramName;
using GroundPrograms = ProgramPair;

enum class GroundChoice : uint8_t {
    Chosen,
    /// No layer, or more layers than GROUND_MAX_LAYERS.
    LayerCount,
    /// What follows is not written yet: the chunk keeps the drawing it has today.
    Reflection,
    ColourGrading,
};

/**
 * The programs of a kind of chunk. Nothing is opened, printed or kept: the same kind gives the same programs.
 *
 * @return other than Chosen for a kind that cannot be drawn with these programs yet; @p programs is then empty. A chunk
 *         whose colours are refused is refused in the prepass too: it is drawn by other programs, which write its depth
 */
GroundChoice ChooseGroundPrograms(const GroundKind& kind, GroundPrograms& programs);

// ---------------------------------------------------------------------------------------------------------------
// The filling
// ---------------------------------------------------------------------------------------------------------------
//
// Every function below writes one block. It keeps nothing, so several threads may fill different memory at the same
// time. The memory may be a graphics card's: each function builds its block apart, copies it over once, and never reads
// the memory it was given. The order in which the bytes arrive is not fixed. It returns false, with nothing written,
// when the memory is smaller than the block.
//
// The functions do not know what the card is doing: memory that a frame in flight may still read must not be written.
//
// What a vertex holds, by location:
//
//     0  three numbers   the place, in ground space
//     1  three numbers   the normal, in the world's axes, unit length
//     2  four numbers    red, green, blue, where 0.5 leaves the layers as they are and 1 doubles them; then alpha
//     3  two numbers     the first is the height the place takes far away, the second is not read
//
// The colour is replaced by 0.5 when the vertices carry none, but not its alpha: that one is always read, and it is
// the alpha the pixel program writes. A chunk without colours still gives it, as 1. No height is moved by the blocks
// written here, but the program computes with the far height all the same: it must be a finite number, 0 will do.

/// The sizes of the blocks.
constexpr size_t GROUND_LAYERS_BYTES = 848;
constexpr size_t GROUND_PLACEMENT_BYTES = 288;
constexpr size_t GROUND_FOG_CHOICE_BYTES = 80;
constexpr size_t GROUND_SCENE_BYTES = SCENE_BYTES;
constexpr size_t GROUND_EXTRA_LIGHT_BYTES = EXTRA_LIGHT_BYTES;
constexpr size_t GROUND_LIGHT_BYTES = LIGHT_BYTES;
constexpr size_t GROUND_VERTEX_PLACE_BYTES = 176;
constexpr size_t GROUND_PROJECTION_BYTES = PROJECTION_BYTES;

/// The part of the placement block that changes with the origin, and where it is in the block.
constexpr size_t GROUND_PLACEMENT_ORIGIN_OFFSET = 16;
constexpr size_t GROUND_PLACEMENT_ORIGIN_BYTES = 16;

/**
 * Pixel stage, a block for each chunk: the repeats and heights of its layers, its switches, the size of the screen.
 * It does not depend on the origin. Written in one copy, never read.
 */
bool FillGroundLayers(const GroundFrame& frame, const GroundChunk& chunk, std::span<std::byte> to);

/**
 * Pixel stage, a block for each chunk: where the chunk is, and how far its layers have moved. Only the part at
 * GROUND_PLACEMENT_ORIGIN_OFFSET depends on the origin. Written in one copy, never read.
 */
bool FillGroundPlacement(const GroundFrame& frame, const GroundChunk& chunk, std::span<std::byte> to);

/**
 * The part of the placement block that depends on the origin, alone: 16 bytes to write at
 * GROUND_PLACEMENT_ORIGIN_OFFSET of a chunk's block when the origin has moved. Both places are world places. No frame
 * in flight may still read the block: one that does would draw the chunk from two origins. Written in one copy, never
 * read.
 */
bool FillGroundPlacementOrigin(const GroundVector3& origin, const GroundVector3& corner, std::span<std::byte> to);

/**
 * Pixel stage, a block for the frame: which fogs of the scene block a pixel mixes. Written in one copy, never read.
 */
bool FillGroundFogChoice(const GroundFrame& frame, std::span<std::byte> to);

/**
 * Pixel stage, a block for the frame: the fogs, in view space, and the switches of the picture. Written in
 * one copy, never read.
 */
bool FillGroundScene(const GroundFrame& frame, std::span<std::byte> to);

/**
 * Pixel stage, a block for the frame: a second light from a direction. Nothing gives one yet, so it is dark.
 * Written in one copy, never read.
 */
bool FillGroundExtraLight(const GroundFrame& frame, std::span<std::byte> to);

/**
 * Pixel stage, a block for the frame: the sun and the three ambient colours, in view space. Written in one
 * copy, never read.
 */
bool FillGroundLight(const GroundFrame& frame, std::span<std::byte> to);

/**
 * Vertex stage: from the vertices, which are in ground space, to view space, and whether the vertices carry colours.
 * The matrix goes in as it is given. One block serves all chunks that agree on @p vertexColours. Written in one
 * copy, never read.
 */
bool FillGroundVertexPlace(const GroundFrame& frame, bool vertexColours, std::span<std::byte> to);

/**
 * Vertex stage, a block for the frame: from view space to the screen. Written in one copy, never read.
 */
bool FillGroundProjection(const GroundFrame& frame, std::span<std::byte> to);

/// Where the caller has put the blocks of the pixel stage: addresses the graphics card reads, multiples of 16.
struct GroundPixelBlocks {
    uint64_t layers = 0;
    uint64_t placement = 0;
    uint64_t fogChoice = 0;
    uint64_t scene = 0;
    uint64_t extraLight = 0;
    uint64_t light = 0;
    /// Given to the registers these programs do not read.
    uint64_t unread = 0;
};

/// The same for the vertex stage: multiples of 16 as well.
struct GroundVertexBlocks {
    uint64_t place = 0;
    uint64_t projection = 0;
    uint64_t unread = 0;
};

/**
 * The record of a chunk's draw for the pixel stage, RECORD_BYTES long (Layout.h): the addresses of its blocks and
 * the slots of its pictures and samplers. When only GroundChunk::pictures changes, this is all there is to write
 * again, but not over a record that a frame in flight may still read. Written in one copy, never read.
 */
bool FillGroundPixelRecord(const GroundFrame& frame, const GroundChunk& chunk, const GroundPixelBlocks& blocks, std::span<std::byte> to);

/**
 * The record of a chunk's draw for the vertex stage, RECORD_BYTES long. Written in one copy, never read.
 */
bool FillGroundVertexRecord(const GroundFrame& frame, const GroundVertexBlocks& blocks, std::span<std::byte> to);

} // namespace ModernPrograms
