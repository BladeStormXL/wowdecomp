#pragma once

// Which programs a chunk of ground takes, and what these programs read: the constant blocks and the two records of
// a draw. Nothing here knows a graphics device: the caller owns the memory, the addresses and the slots.

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include "engine/graphics/device/modern-programs/Layout.h"
#include "engine/graphics/device/modern-programs/Program.h"

namespace ModernPrograms {

struct GroundVector2 {
    float x = 0.0f;
    float y = 0.0f;
};

/// A place, a direction or a colour (red, green, blue from 0 to 1), in the world's axes unless said otherwise.
struct GroundVector3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

/**
 * Sixteen numbers in the order of the engine's 4 by 4 matrix, so that one can be copied over the other: a point is a
 * row to the left of it, and the last four numbers move it.
 *
 *     out[i] = x * m[0 + i] + y * m[4 + i] + z * m[8 + i] + m[12 + i]
 */
struct GroundMatrix {
    std::array<float, 16> m = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f };
};

/// The side of a chunk, in world units.
constexpr float GROUND_CHUNK_SIDE = 100.0f / 3.0f;
constexpr uint32_t GROUND_MAX_LAYERS = 8;
/// A frame holds this many fogs; a pixel mixes the first GROUND_MIXED_FOGS of them.
constexpr uint32_t GROUND_MAX_FOGS = 12;
constexpr uint32_t GROUND_MIXED_FOGS = 4;

/**
 * One fog of a place. The defaults draw no fog.
 */
struct GroundFog {
    /// The share of this fog at the place. The shares of the mixed fogs are brought to a sum of 1.
    float weight = 1.0f;
    float start = 0.0f;
    /// The fog is full well before this distance. 0 or less is taken as the default.
    float end = 1.0e6f;
    float density = 0.0f;
    float offset = 0.0f;
    /// The world height of the fog's plane, as the tables give it: never made relative to the origin by the caller.
    float height = 0.0f;
    /// 1 / thickness of the band under the plane. A length, the same in every space.
    float heightRange = 0.0f;
    float heightDensity = 0.0f;
    float heightSlack = 0.0f;
    GroundVector3 nearColour;
    GroundVector3 farColour;
    GroundVector3 lowNearColour;
    GroundVector3 lowFarColour;
    float colourStart = 0.0f;
    /// The distance over which the near colour becomes the far one. 0 is taken as the default.
    float colourDistance = 1.0f;
    /// The cosine at which the sun's cone starts. Kept under 1.
    float sunCone = 0.0f;
    GroundVector3 sunColour;
    float sunStrength = 0.0f;
    /// A cubic of the height: x h^3 + y h^2 + z h + w.
    std::array<float, 4> heightCurve = { 0.0f, 0.0f, 1.0f, 0.0f };
    std::array<float, 4> endCurve = {};
    std::array<float, 4> endLowCurve = {};
    /// The two distances of the end fog. Equal ones are taken as the defaults.
    float endFar = 1.0f;
    float endNear = 0.0f;
    /// 1 = no end fog, 0 = the end fog alone.
    float endShare = 1.0f;
};

/**
 * The light of a place, blended to one set. There is no "off" for the ambient colours: black ones give a black
 * picture, so the defaults are white.
 */
struct GroundLight {
    /// The way the sunlight travels, unit length, in the world's axes. Zero: no sun.
    GroundVector3 sunDirection;
    GroundVector3 sunColour;
    GroundVector3 skyAmbient = { 1.0f, 1.0f, 1.0f };
    GroundVector3 horizonAmbient = { 1.0f, 1.0f, 1.0f };
    GroundVector3 groundAmbient = { 1.0f, 1.0f, 1.0f };
    GroundVector3 highlightColour;
    float highlightStrength = 0.0f;
    /// The light is added up in linear space.
    bool linear = false;
};

/**
 * What is the same for all chunks of a picture.
 *
 * The ground has a space of its own, ground space: the world, with its axes, moved so that GroundFrame::origin is at 0.
 * The vertices are in it and the matrices start from it. Far from the middle of the world a matrix that starts from
 * the world would hold the place of the eye rounded, and the ground would move by that rounding.
 *
 * The origin, the corners of the chunks and the heights of the fogs are given as world places. They are only used as
 * differences with the origin, never put through a matrix. Directions are the same in both spaces.
 */
struct GroundFrame {
    /// Ground space to view, where x is right, y is up and z is forward: the view matrix made from the eye minus the
    /// origin, a subtraction the caller makes before the matrix. It turns and moves, it does not scale.
    GroundMatrix groundToView;
    /// From view space on: it does not depend on the origin.
    GroundMatrix viewToClip;
    /// The same two of the frame before, the first one in the ground space of that frame. Kept for the passes that
    /// write motion: no block written here reads them yet.
    GroundMatrix previousGroundToView;
    GroundMatrix previousViewToClip;
    uint32_t width = 0;
    uint32_t height = 0;
    /// A world place: what all ground vertices of the view are relative to. Only its difference with a chunk's
    /// corner and with a fog's height is used.
    GroundVector3 origin;
    GroundLight light;
    /// At most GROUND_MAX_FOGS. Empty: the height fog is switched off.
    std::span<const GroundFog> fogs;
    /// Slots in the shared image array. A pass that is off has a flat picture there: white for the mask, black for
    /// the two lights and the reflection, zeros for the fog grid.
    uint32_t shadowMask = 0;
    uint32_t light0 = 0;
    uint32_t light1 = 0;
    uint32_t reflection = 0;
    uint32_t fogGrid = 0;
    /// Slots in the shared sampler array: one that repeats, for the layers, and one that clamps.
    uint32_t layerSampler = 0;
    uint32_t clampSampler = 0;
};

/// The pictures of a chunk take consecutive slots from GroundChunk::pictures on.
constexpr uint32_t GROUND_WEIGHTS_SLOT = 0;
/// The colour of layer 0 to 3, then their heights (the colour picture again for a layer without heights).
constexpr uint32_t GROUND_COLOURS_SLOT = 1;
constexpr uint32_t GROUND_HEIGHTS_SLOT = 5;
/// Layers 4 to 7 have the same three groups this much further.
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
    /// 1 for a layer without heights. A layer whose scale and offset are both 0 could never show: it gets 1.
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
    /// The pass that writes depth and normals before the colours.
    bool prepass = false;

    bool operator==(const GroundKind&) const = default;
};

/// One program: the file it is in, without folder or extension, and its entry there. No file is opened for it.
struct GroundProgram {
    std::string_view container;
    uint32_t entry = 0;
    Stage stage = Stage::Unknown;

    bool operator==(const GroundProgram&) const = default;
};

struct GroundPrograms {
    GroundProgram vertex;
    GroundProgram pixel;

    bool operator==(const GroundPrograms&) const = default;
};

enum class GroundChoice : uint8_t {
    Chosen,
    /// No layer, or more layers than GROUND_MAX_LAYERS.
    LayerCount,
    /// What follows is not written yet: the chunk keeps the drawing it has today.
    Reflection,
    ColourGrading,
    Prepass,
};

/**
 * The programs of a kind of chunk. Nothing is opened, printed or kept: the same kind gives the same programs.
 *
 * @return other than Chosen for a kind that cannot be drawn with these programs yet; @p programs is then empty
 */
GroundChoice ChooseGroundPrograms(const GroundKind& kind, GroundPrograms& programs);

// ---------------------------------------------------------------------------------------------------------------
// The filling
// ---------------------------------------------------------------------------------------------------------------
//
// Every function below writes one block. It keeps nothing, so several threads may fill different memory at the same
// time. The memory may be a graphics card's: each function builds its block apart and copies it over in one go, from
// the first byte to the last, and never reads the memory it was given. It returns false, with nothing written, when
// the memory is smaller than the block.

/// The sizes of the blocks.
constexpr size_t GROUND_LAYERS_BYTES = 848;
constexpr size_t GROUND_PLACEMENT_BYTES = 288;
constexpr size_t GROUND_FOG_CHOICE_BYTES = 80;
constexpr size_t GROUND_SCENE_BYTES = 2880;
constexpr size_t GROUND_EXTRA_LIGHT_BYTES = 32;
constexpr size_t GROUND_LIGHT_BYTES = 176;
constexpr size_t GROUND_VERTEX_PLACE_BYTES = 176;
constexpr size_t GROUND_PROJECTION_BYTES = 256;

/// The part of the placement block that changes with the origin, and where it is in the block.
constexpr size_t GROUND_PLACEMENT_ORIGIN_OFFSET = 16;
constexpr size_t GROUND_PLACEMENT_ORIGIN_BYTES = 16;

/**
 * Pixel stage, a block for each chunk: the repeats and heights of its layers, its switches, the size of the screen.
 * It does not depend on the origin. Written forward in one copy, never read.
 */
bool FillGroundLayers(const GroundFrame& frame, const GroundChunk& chunk, std::span<std::byte> to);

/**
 * Pixel stage, a block for each chunk: where the chunk is, and how far its layers have moved. Only the part at
 * GROUND_PLACEMENT_ORIGIN_OFFSET depends on the origin. Written forward in one copy, never read.
 */
bool FillGroundPlacement(const GroundFrame& frame, const GroundChunk& chunk, std::span<std::byte> to);

/**
 * The part of the placement block that depends on the origin, alone: 16 bytes to write at
 * GROUND_PLACEMENT_ORIGIN_OFFSET of a chunk's block when the origin has moved. Both places are world places. Written
 * forward in one copy, never read.
 */
bool FillGroundPlacementOrigin(const GroundVector3& origin, const GroundVector3& corner, std::span<std::byte> to);

/**
 * Pixel stage, a block for the frame: which fogs of the scene block a pixel mixes. Written forward in one copy,
 * never read.
 */
bool FillGroundFogChoice(const GroundFrame& frame, std::span<std::byte> to);

/**
 * Pixel stage, a block for the frame: the fogs, in view space, and the switches of the picture. Written forward in
 * one copy, never read.
 */
bool FillGroundScene(const GroundFrame& frame, std::span<std::byte> to);

/**
 * Pixel stage, a block for the frame: a second light from a direction. Nothing gives one yet, so it is dark.
 * Written forward in one copy, never read.
 */
bool FillGroundExtraLight(const GroundFrame& frame, std::span<std::byte> to);

/**
 * Pixel stage, a block for the frame: the sun and the three ambient colours, in view space. Written forward in one
 * copy, never read.
 */
bool FillGroundLight(const GroundFrame& frame, std::span<std::byte> to);

/**
 * Vertex stage: from the vertices, which are in ground space, to view space, and whether the vertices carry colours.
 * The matrix goes in as it is given. One block serves all chunks that agree on @p vertexColours. Written forward in
 * one copy, never read.
 */
bool FillGroundVertexPlace(const GroundFrame& frame, bool vertexColours, std::span<std::byte> to);

/**
 * Vertex stage, a block for the frame: from view space to the screen. Written forward in one copy, never read.
 */
bool FillGroundProjection(const GroundFrame& frame, std::span<std::byte> to);

/// Where the caller has put the blocks of the pixel stage: addresses the graphics card reads.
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

struct GroundVertexBlocks {
    uint64_t place = 0;
    uint64_t projection = 0;
    uint64_t unread = 0;
};

/**
 * The record of a chunk's draw for the pixel stage, RECORD_BYTES long (Layout.h): the addresses of its blocks and
 * the slots of its pictures and samplers. When only GroundChunk::pictures changes, this is all there is to write
 * again. Written forward in one copy, never read.
 */
bool FillGroundPixelRecord(const GroundFrame& frame, const GroundChunk& chunk, const GroundPixelBlocks& blocks, std::span<std::byte> to);

/**
 * The record of a chunk's draw for the vertex stage, RECORD_BYTES long. Written forward in one copy, never read.
 */
bool FillGroundVertexRecord(const GroundFrame& frame, const GroundVertexBlocks& blocks, std::span<std::byte> to);

} // namespace ModernPrograms
