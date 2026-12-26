#pragma once

// The water of the newer maps: the surface of a sheet as vertices and indices, which programs draw it, what their blocks
// and records hold, and what a frame must make before it. Nothing here knows a graphics device or opens a file: the
// caller owns the pictures, the memory, the draws and the waits, and gives what the map and the tables say.
//
// Three things are apart, so that a mirrored view, the maps of the sun and the main view share what does not change:
//
//     kept        the mesh of a sheet (BuildGroundSheet) and the row of its liquid (WaterLiquid)
//     each frame  the time (WaterMoment) and the colours of the light tables (WaterLight)
//     each view   the eye, the matrices, the plane that cuts (WaterView, and the Frame of the view)
//
// The blocks of the programs mix the three, so a block is filled for a liquid, a place of meshes and a view, each frame.
// The records name blocks and pictures only: one a sheet, all those of a liquid alike, so that the sheets of a tile that
// share a choice of programs are one indirect draw.
//
// Where it stands in a frame (the numbers of Passes.h):
//
//     5   colours of the solid things, sky
//         the copy of the scene                 WaterStep::CopyScene, before the fog over the screen
//     6   the fog over the screen
//     7   blended things beyond the surface, the sheets (WaterStep::Draw, far ones first), then the blended things on
//         the side of the eye. Seen from under, the two sides swap. An advice: nothing here depends on it. A caller that
//         does not split its blended things draws the sheets first.
//
// Every pixel program of this water reads two pictures of the screen: the colours behind it and the depth along the
// view. None goes without them. A choice that does without the copy, or without the depth, binds a flat picture in its
// place and fills the block so that what is read shows as little as the program lets it: the black read in place of
// the scene still darkens the water by up to a tenth at a grazing view (WaterChoice).
//
// What these programs do not read: no shadow of the sun, no list of lamps, no mask. They take the list of fogs of the
// frame and the fog grid, as the blended things do.

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include "engine/graphics/device/modern-programs/Frame.h"
#include "engine/graphics/device/modern-programs/Scene.h"

namespace ModernPrograms {

// ---------------------------------------------------------------------------------------------------------------
// Settings
// ---------------------------------------------------------------------------------------------------------------

/// Every quality of the water, under the names of settings of the game. The defaults are the best; any other value only
/// lowers. The levels follow the words of the game's menu; which number stands for which of them is a guess.
struct WaterSettings {
    /// 0: the library draws no liquid, plans no step and names no program: how it is drawn is the caller's. 1: the water
    /// mirrors one colour, that of the sky (WaterLight::reflected), and what is seen through it is held to the lower
    /// refraction. 2: it mirrors what the copy of the scene shows, and that colour where the copy has nothing. 3: it would
    /// mirror a second picture of the scene, which no caller makes yet: served as 2 (WaterChoice::reflectionServed).
    uint32_t waterDetail = 3;
    /// Lowers the mirror alone, on the same scale: the mirror is that of the lesser of the two. 0: nothing is mirrored,
    /// not even the one colour.
    uint32_t reflectionMode = 3;
    /// 1 and 2 ask for one and two pictures of ripples that no caller makes yet: served as 0. It lowers nothing.
    uint32_t rippleDetail = 2;
    /// 0: what lies under the water is not seen through it. 1: it is, and a copy of the scene of half the width and half
    /// the height will do. 2: in a copy of the size of the screen. One copy serves the mirror too: it has the size asked
    /// here, and that of the mirror (half at 2, whole at 3) only at 0. Every level runs the same program: what a level saves
    /// is the copy or its size (WaterChoice::halfCopy, WaterPlan::halfCopy), never work of the program.
    uint32_t refraction = 2;

    bool operator==(const WaterSettings&) const = default;
};

/// False: nothing of this file is to be made or drawn, at no cost.
bool HasWater(const WaterSettings& settings);

/// What the caller has, which is no quality.
struct WaterHas {
    /// The picture of the depth along the view (SceneFrame::viewDepth). Without it the flat picture of
    /// WaterSlots::farDepth is read: no soft edge at the banks, no foam.
    bool viewDepth = true;
    /// The caller can copy the colours of the scene. Without it the water mirrors one colour and nothing is seen through it.
    bool sceneCopy = true;

    bool operator==(const WaterHas&) const = default;
};

// ---------------------------------------------------------------------------------------------------------------
// Which liquids
// ---------------------------------------------------------------------------------------------------------------

enum class LiquidKind : uint8_t {
    /// Not drawn by this library: lava, slime, and every material but the one below. It stays with the drawing the
    /// client has.
    Other,
    /// Takes the river colours of the light.
    River,
    /// Takes the ocean colours of the light.
    Ocean,
};

/// What the tables say of a liquid, for the choice alone.
struct LiquidTable {
    /// The number of its material, and the flags and the vertex format of that material. A table of materials without
    /// flags gives 1 for a material of water.
    uint32_t material = 0;
    uint32_t materialFlags = 0;
    uint32_t vertexFormat = 0;
    /// The second texture name of the liquid: it names no file, it says which depth colours the liquid takes.
    std::string_view depthName;
};

/// Material 1 alone (flags 1, vertex format 0: a height and a depth byte a vertex) with one of the three depth names
/// is taken: the only one drawn and compared. Other materials with the same flags and format may be the same water;
/// that is not proved, so they are Other. The liquid of buildings has its own depth name and takes the river colours,
/// which is a guess.
LiquidKind KindOfLiquid(const LiquidTable& table);

/// How many numbers of a liquid's row the water reads.
constexpr uint32_t LIQUID_NUMBERS = 18;

/// A liquid, kept: its row of the liquid types, and the flow of its liquid object.
struct WaterLiquid {
    LiquidKind kind = LiquidKind::River;
    /// The first numbers of the row, as the table has them. Read: 2 the size of the depth pair, 11 the foam at the
    /// banks, 13 and 14 the strength of the waves, and those WaterValues::wavesOfRow names. The others are not read: 16 is a speed by the name
    /// of a row that has it, and is above 0 on puddles, whose number 7 is 0.
    /// One that is no number is taken as its value here.
    std::array<float, LIQUID_NUMBERS> numbers = { 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f };
    /// Of the liquid object of a sheet: degrees from the first axis of the ground toward the second, and a speed. A
    /// guess, see WaterValues::flowScale.
    float flowDirection = 0.0f;
    float flowSpeed = 0.0f;
};

/// What number 7 of a row is multiplied by: a yard a second for a layer of size 1.
constexpr float WAVE_SPEED = 1.0f / 533.33333f;

/// What is chosen or guessed and is no setting. Each is marked.
struct WaterValues {
    /// A guess: how fast the two wide layers of waves slide, each against the other when both are above 0, in repeats
    /// of their picture a second for a size of 1 (a repeat is the side of a tile of the map). The fine layers are 32 times smaller and move
    /// with them: 0.001 is about half a yard a second. Not read for a row whose waves are taken, see wavesOfRow.
    float firstSpeed = 0.001f;
    float secondSpeed = 0.001f;
    /// The waves are those of the row: numbers 3 and 4 the sizes of the two layers, 5 the turn of both in degrees, 7 their speed times
    /// WAVE_SPEED, 8 how much of 32 times finer the fine waves are. The first layer slides along the first axis of the ground turned by
    /// 180 degrees less the turn, the second against it. Measured on films of a sea (repeats of 67 and 27 yards, 1 and 0.4 yard a second) and
    /// of a pond (33 and 13 yards, a half and 0.2 yard a second), both with 1 and 0 for numbers 0 and 1; these are not read: as a size of all
    /// the waves, 0 would make those of row 407 a sixth of a yard long.
    /// A row where 3, 4 or 8 is not above 0, and any row when this is not set: 0 and 1 are of both layers, 3 and 5 of the third matrix, and
    /// the fine waves have the size of 3.
    bool wavesOfRow = false;
    /// Measured on one film: how fast the foam sways. 1 for a sway along the first axis of its picture every 1.6 seconds.
    float foamRate = 1.0f / 3.0f;
    /// A guess: tiles a second for a flow speed of 1: both layers, and the foam with them, glide along the flow direction.
    float flowScale = 1.0f / 533.33333f;
    /// Chosen: how strong the glint of the sun is, times WaterLight::glint. No number of the row fits it. At a half the water is as bright as that
    /// of the older client, measured on ten places of its seas, lakes and rivers.
    float glintStrength = 0.5f;
    /// Chosen: how sharp the glint of the sun is. Held at 1 or more.
    float glintPower = 64.0f;
    /// Chosen: the depth byte at which the far colour is whole, a quarter of the greatest.
    float fullDepth = 64.0f;
};

// ---------------------------------------------------------------------------------------------------------------
// The surface of a sheet
// ---------------------------------------------------------------------------------------------------------------
//
// Pure: the same input gives the same bytes, nothing is kept, any number of calls at once on any thread. The output goes
// to memory the caller gives; a call that does not fit, or whose input is not sound, writes nothing and returns false.

/// A vertex as the programs read it: locations 0 to 3.
struct WaterVertex {
    /// Minus the origin of its mesh.
    float place[3];
    float colour[4];
    float coordinates[2];
    /// The second number is the depth share: 0 the close colour, 1 the far one.
    float depth[2];
};

constexpr size_t WATER_VERTEX_BYTES = 44;
static_assert(sizeof(WaterVertex) == WATER_VERTEX_BYTES);

/// A sheet of the ground has at most this many cells along a side, so 81 vertices and 384 indices.
constexpr uint32_t GROUND_SHEET_SIDE = 8;
constexpr uint32_t GROUND_SHEET_VERTICES = (GROUND_SHEET_SIDE + 1) * (GROUND_SHEET_SIDE + 1);
constexpr uint32_t GROUND_SHEET_INDICES = GROUND_SHEET_SIDE * GROUND_SHEET_SIDE * 6;

/// A sheet of the ground: a part of one chunk, with the vertex format of a height and a depth byte.
struct GroundSheet {
    /// The world place of the chunk's corner, where both numbers are greatest: a corner of the grid of cells that starts at the middle of the
    /// map. A place beside the grid is taken to the nearest corner of it.
    Vector2 corner;
    /// Its first cell in the chunk and its size in cells: 8 by 8 at most together.
    uint8_t column = 0;
    uint8_t row = 0;
    uint8_t columns = GROUND_SHEET_SIDE;
    uint8_t rows = GROUND_SHEET_SIDE;
    /// The height where the sheet has none of its own.
    float level = 0.0f;
    /// (columns + 1) * (rows + 1) each, row after row; empty: the level, and the far colour.
    std::span<const float> heights;
    std::span<const uint8_t> depths;
    /// One bit a cell, the low bit first, row after row; empty: every cell.
    std::span<const uint8_t> cells;
    /// The world place the vertices are relative to: the same for all meshes drawn with one vertex block.
    Vector3 origin;
};

/// What a call wrote.
struct WaterMesh {
    uint32_t vertices = 0;
    /// Three a triangle, counted from the first vertex of the sheet. 0: a sheet without a cell, nothing to draw.
    uint32_t indices = 0;
    /// The least and the greatest height written, for the culling.
    float lowest = 0.0f;
    float highest = 0.0f;
};

/// How much memory a sheet needs at most.
/// @return false for a sheet that is not sound
bool GroundSheetSize(const GroundSheet& sheet, uint32_t& vertices, uint32_t& indices);

/// The vertices in world places minus GroundSheet::origin. A height that is no number becomes the level.
bool BuildGroundSheet(const GroundSheet& sheet, const WaterValues& values, std::span<WaterVertex> vertices, std::span<uint16_t> indices, WaterMesh& mesh);

// ---------------------------------------------------------------------------------------------------------------
// The choice of programs
// ---------------------------------------------------------------------------------------------------------------

/// The programs of a sheet and what they cost: each of the three pictures is a copy or a pass.
struct WaterChoice {
    ProgramPair programs;
    /// False: nothing is drawn (the water is off).
    bool drawn = false;
    /// It reads the copy of the scene. False: the flat black picture is bound and the block makes the water opaque.
    bool readsScene = false;
    /// It reads the depth along the view. False: the flat far picture is bound.
    bool readsDepth = false;
    /// It reads a picture of the scene mirrored. Never yet.
    bool readsReflection = false;
    /// What lies under the water shows through it.
    bool seesThrough = false;
    /// It mirrors the copy of the scene. False: one colour, or nothing (reflectionServed).
    bool mirrorsScene = false;
    /// With readsScene: nothing asks for a copy of more than half the width and half the height of the screen.
    bool halfCopy = false;
    /// The levels served, where the settings ask for more than can be made: for the mirror 0 nothing, 1 one colour,
    /// 2 the copy of the scene.
    uint32_t reflectionServed = 0;
    uint32_t ripplesServed = 0;

    bool operator==(const WaterChoice&) const = default;
};

/**
 * The programs of a sheet. Pure; every answer it can give is in the list of programs.
 *
 * @param listFogs  the frame has a list of fogs (Frame::fogs is not empty). The program that mixes them draws nothing
 *                  at all with an empty list, so another one is named then
 * @param under     the eye is under the surface of this sheet
 */
WaterChoice ChooseWater(const WaterSettings& settings, const WaterHas& has, bool listFogs, bool under);

/// How a sheet is drawn, the same for every choice: depth tested less or equal and not written, both faces, and blended:
/// colour = source * source alpha + what is there * (1 - source alpha); the alpha that is there is kept.
/// Far sheets first. The vertex program writes one clip distance.

// ---------------------------------------------------------------------------------------------------------------
// The steps of a frame
// ---------------------------------------------------------------------------------------------------------------

enum class WaterStep : uint8_t {
    /// A copy by the device of the colours of the scene into the picture of WaterSlots::sceneCopy, after every solid
    /// thing and the sky, before the fog over the screen. Any size will do: the programs read it by its share of the
    /// screen, so a smaller copy is a cheaper level the caller may take.
    CopyScene,
    /// The sheets, after the fog over the screen and the blended things beyond the surface, before those on the side
    /// of the eye.
    Draw,
};

constexpr uint32_t MAX_WATER_STEPS = 2;

struct WaterPlan {
    std::array<WaterStep, MAX_WATER_STEPS> steps = {};
    uint32_t count = 0;
    /// With CopyScene: no choice asks for more than half the width and half the height of the screen.
    bool halfCopy = false;
};

/// The steps of a view whose sheets have these choices. A view without a sheet in sight plans nothing: pass no choice.
WaterPlan PlanWater(std::span<const WaterChoice> choices);

// ---------------------------------------------------------------------------------------------------------------
// The filling
// ---------------------------------------------------------------------------------------------------------------
//
// As for the ground (Ground.h): every function writes one block or record, builds it apart, copies it over once and never
// reads the memory it was given. It returns false, with nothing written, when the memory is too small.

/// Each frame: what moves.
struct WaterMoment {
    /// Seconds, counted from wherever the caller likes. It never has to wrap: what the programs take is brought back
    /// to one period in doubles.
    double time = 0.0;
};

/// Each frame: the colours of the light tables at this hour and place, blended by the caller, 0 to 1, in the space of
/// the picture: with Light::linear, linear ones. Where a program raises a colour itself, the filler undoes it first.
struct WaterLight {
    Vector3 riverClose;
    Vector3 riverFar;
    Vector3 oceanClose;
    Vector3 oceanFar;
    /// How much of the water's own colour hides what lies under it, close and far.
    float riverCloseOpacity = 1.0f;
    float riverFarOpacity = 1.0f;
    float oceanCloseOpacity = 1.0f;
    float oceanFarOpacity = 1.0f;
    /// The colour of the glint of the sun and of the moon: the one the light tables have for the sun itself, not that of its light, as the
    /// older client has it. Some places have it black, and no glint.
    Vector3 glint;
    /// The colour mirrored where the scene has nothing to mirror. A guess: one of the sky, which the caller chooses.
    Vector3 reflected;
};

/// Each view.
struct WaterView {
    /// The eye in ground space: the very numbers the view matrix of the frame was made from.
    Vector3 eye;
    /// What is on the negative side is cut, in view space: x, y, z the normal, w the distance. The default cuts nothing.
    /// A mirrored view gives the surface it mirrors in.
    std::array<float, 4> cutPlane = { 0.0f, 0.0f, 0.0f, 1.0f };
    /// The top of the clip space is the top of the pictures of the screen read by their coordinates from the top down.
    bool clipUpIsPictureTop = true;
    /// How far to the right and down the viewport moves what is drawn, in pixels: a viewport half a pixel off makes the pixel
    /// centres those of Direct3D 9. The program finds its own pixel from the clip space: without this it reads between two
    /// pixels, and takes the depth of its neighbour now and then.
    float viewportShift = 0.0f;
    /// The fog grid is read (Frame::fogGrid). With the flat picture of zeros there it changes nothing but its cost.
    bool fogGrid = true;
};

/// Where the meshes of a vertex block stand.
struct WaterPlace {
    /// From the space of the vertices to ground space. For sheets of the ground: no turn, and the move is
    /// GroundSheet::origin minus Frame::origin. For a building: its placement, moved the same way.
    Matrix toGround;
};

/// The pictures of a liquid: its waves (the texture of order 31 of the liquid) and its foam (order 32). Both repeat.
/// The waves hold two numbers around one half and are read as they are stored: never a picture the card brings to
/// linear. The foam is a colour as it is stored too: in linear light the program from above raises it itself.
/// A liquid without one of the files says so, and never binds a grey: as waves a grey tilts the surface or, from under,
/// has no direction at all, and as foam it draws a pale band along the banks.
struct WaterPictures {
    uint32_t waves = 0;
    uint32_t foam = 0;
    /// False: WaterSlots::flatWaves is bound, a still surface.
    bool hasWaves = true;
    /// False: the black picture is bound, no foam.
    bool hasFoam = true;
};

/// Slots in the shared image array.
struct WaterSlots {
    /// The copy of the scene.
    uint32_t sceneCopy = 0;
    /// A flat picture whose red is a depth past everything, for a caller without the depth along the view.
    uint32_t farDepth = 0;
    /// A flat picture of 0.5, 0.5, 1, read as it is stored whatever the light, for a liquid without waves.
    uint32_t flatWaves = 0;
};

/// The addresses of the blocks a record names.
struct WaterBlocks {
    uint64_t vertex = 0;
    uint64_t pixel = 0;
    /// The three the buildings and the models read as well: the fogs (FillBuildingScene), the
    /// size of the screen (FillScreen), and the light (register 8), of which the water reads one number that must be 0.
    uint64_t scene = 0;
    uint64_t screen = 0;
    uint64_t light = 0;
    /// Any block: the registers no program reads.
    uint64_t unread = 0;
};

constexpr size_t WATER_VERTEX_BLOCK_BYTES = 576;
constexpr size_t WATER_PIXEL_BLOCK_BYTES = 704;

/// Vertex stage, register 1: one for a liquid, a place of meshes and a view, each frame. The foam sways by the place of
/// a vertex as it is stored: sheets of two origins sway out of step where they meet, so tiles that touch share one
/// origin where that shows.
bool FillWaterVertex(const SceneFrame& frame, const WaterView& view, const WaterPlace& place, const WaterLiquid& liquid, const WaterValues& values, const WaterMoment& moment, std::span<std::byte> to);

/// Pixel stage, register 1: one for a liquid, a choice and a view, each frame. The choice says which program reads it:
/// the one from above raises the two colours of the water in linear light, the one from under does not.
bool FillWaterPixel(const SceneFrame& frame, const WaterView& view, const WaterChoice& choice, const WaterLiquid& liquid, const WaterValues& values, const WaterLight& light, std::span<std::byte> to);

/// The records of a sheet, RECORD_BYTES each. All sheets of a liquid drawn with the same blocks have the same two.
bool FillWaterVertexRecord(const WaterBlocks& blocks, const SceneFrame& frame, std::span<std::byte> to);
bool FillWaterPixelRecord(const SceneFrame& frame, const WaterChoice& choice, const WaterSlots& slots, const WaterPictures& pictures, const WaterBlocks& blocks, std::span<std::byte> to);

} // namespace ModernPrograms
