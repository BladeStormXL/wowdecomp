#pragma once

// Which programs a batch of a building takes, and what these programs read: the constant blocks, the two records of a
// draw and the vertices. Nothing here knows a graphics device: the caller owns the memory, the addresses and the slots.

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include "engine/graphics/device/modern-programs/Frame.h"
#include "engine/graphics/device/modern-programs/Layout.h"

namespace ModernPrograms {

// ---------------------------------------------------------------------------------------------------------------
// The quality
// ---------------------------------------------------------------------------------------------------------------

/**
 * What a player may do without. The defaults are the full picture. What is off is neutral: the thing is missing from the
 * picture and nothing else moves. The same quality goes to the choice of the programs and to the filling.
 *
 * Where the programs have a cheaper one without the thing, it is chosen. Where they have none, the filling switches the
 * thing off, or names a flat picture of BuildingFrame. "Costs the same" below is the case where the caller only saves
 * the pass that makes the picture.
 */
struct BuildingQuality {
    /// The shadow of the sun, red in Frame::shadowMask. With occlusion off too the program reads no mask at all. With
    /// occlusion on the mask is read: the caller leaves 1 in its red. Blended batches never read the mask, nor do those
    /// that find their lights by cells: they read the maps of the sun themselves, or have no shadow (BuildingWays).
    bool shadows = true;
    /// The occlusion of the corners, green in Frame::shadowMask. The same with the green: 1 there. Only the mask has it.
    bool occlusion = true;
    /// The local lights. Without, the black picture stands for the lights of the screen, and what finds its lights by
    /// cells takes the program without them. Where that one stays for the maps of the sun, FillBuildingCells is told that
    /// there are none.
    bool localLights = true;
    /// Blended batches have no place in the lights of the screen, which are those of what is behind them: they add up
    /// the lights themselves, from two buffers (BuildingCells). Without, or for a caller that has no such buffers, they
    /// take no local light, and no shadow of the sun. No other batch reads it.
    bool lightCells = true;
    /// The light of the sky, of the horizon and of the ground, each on what faces it. Without, a cheaper program, which
    /// draws another picture and not a cheap version of the same one: the light of the sky on all sides, the sum of that
    /// light, the sun and Frame::light0 held at 1, no Frame::light1, and nothing that a material adds over its light, so
    /// no mirror on shaders 3, 5, 7, 12, 23 and 24 and no glow on shaders 9, 12, 15 and 21. The tone of the whole changes.
    bool fullLight = true;
    /// The fogs of the frame. Without, a cheaper program that has none.
    bool fogs = true;
    /// The grid of lit fog, Frame::fogGrid, on blended batches. The others never read it: a pass puts it over them. Without,
    /// the grid is not read. A grid of zeros gives the same picture.
    bool fogGrid = true;
    /// The surroundings mirrored by metal and glass: a picture of the material. Without, a cheaper shader where one
    /// draws the same less the mirror, a flat picture elsewhere: BuildingFrame::black, or BuildingFrame::grey where the
    /// mirror is a factor.
    bool reflections = true;
    /// The second and third layers of a material and what glows on it. Without, the first layer alone. A batch whose
    /// second layer covers most of the first one changes much: a wall may show its bare stone.
    bool layers = true;

    bool operator==(const BuildingQuality&) const = default;
};

// ---------------------------------------------------------------------------------------------------------------
// What the caller gives
// ---------------------------------------------------------------------------------------------------------------

/// Where the opaque and the cut out batches find their local lights.
enum class BuildingLightSource : uint8_t {
    /// In two pictures of the size of the screen, Frame::light0 and light1, which a pass before made for all things at once.
    Screen,
    /// They add them up from the lists BuildingCells describes, as blended batches always do. For a caller without that pass.
    /// These programs read no mask: no occlusion, and the shadow of the sun from its maps, or none.
    Cells,
};

/// What the caller has to give, which is no quality: the defaults are the full picture.
struct BuildingWays {
    BuildingLightSource lights = BuildingLightSource::Screen;
    /// The batches that read no mask, the blended ones and all with BuildingLightSource::Cells, read the shadow of the sun from its
    /// maps (BuildingShadows): one read of five points, where a mask may be softer. Where the vertices give any share of
    /// the light of a room there is none, so in the doorways too. Off, for a caller that has no such maps, they have no
    /// shadow of the sun.
    bool shadowMaps = false;

    bool operator==(const BuildingWays&) const = default;
};

/// What is the same for all buildings of a picture.
struct BuildingFrame {
    /// The one of the ground serves as it is. The buildings read the mask, light0, light1 and the fog grid from it, and
    /// its two samplers: the one that repeats for their materials, the one that clamps for the pictures of the passes.
    Frame frame;
    /// Slots in the shared image array: flat pictures. The first is 0 in all four numbers; the second is, in red, green and
    /// blue, the value whose double is 1, and 0 in alpha: 0.5, or 0.73 (0.5 to the power 1 / 2.2) with Light::linear, for the
    /// programs bring the pictures to linear light before they double them.
    uint32_t black = 0;
    uint32_t grey = 0;
    /// A flat picture of three dimensions, black. Read by blended batches with BuildingQuality::lightCells.
    uint32_t blackVolume = 0;
    /// Slots in the shared sampler array, for the materials that do not repeat: clamped along the first axis only, along
    /// the second only, and along both. They filter as Frame::layerSampler does, anisotropy included: the sampler of the
    /// passes, Frame::clampSampler, blurs a clamped floor that goes away from the eye.
    uint32_t clampUSampler = 0;
    uint32_t clampVSampler = 0;
    uint32_t clampBothSampler = 0;
    /// With BuildingWays::shadowMaps: the slot of the maps, a picture of layers that holds depths, and of a sampler that clamps and
    /// compares: 1 where the depth given is less than or equal to the one held. Not read otherwise.
    uint32_t shadowMaps = 0;
    uint32_t shadowSampler = 0;
    /// The distance of the last slice of the fog grid. Above 0.
    float fogGridFar = 1000.0f;
    /// How strong the baked light is, that of the vertex colours and that of the picture of shader 21.
    float bakedLight = 1.0f;
    /// The fogs that some groups alone take: no batch mixes one that its BuildingLight does not name. They come after those
    /// of Frame::fogs in the block, MAX_FOGS in all, and the rest is left out. Their weights are kept as they are.
    std::span<const Fog> groupFogs;
};

/**
 * The light of a group: what the rooms of a building have in place of the light of the sky.
 *
 * The alpha of a vertex's first colour says how much of the light of outside it takes: 1 outside, 0 in a room, between
 * the two in a doorway. The programs mix the colours of Frame::light with these by it, vertex by vertex, so one group
 * may have both.
 *
 * Only the flag of outside of a group (0x8) makes that alpha 1. A room that the file wants lit as outside (0x40) keeps its 0 and
 * is given the four colours of Frame::light here, so that its alpha changes nothing in them. One thing stays that of a
 * room: with BuildingWays::shadowMaps its sun has no shadow. Where that shows, the alpha is made 1 instead, and the light
 * baked in the vertices then comes with BuildingPlacement::bakedOutside alone.
 */
struct BuildingLight {
    /// The ambient colour of the building, or of the group where it has its own. The files have one colour: all three
    /// are given the same then.
    Vector3 skyAmbient = { 1.0f, 1.0f, 1.0f };
    Vector3 horizonAmbient = { 1.0f, 1.0f, 1.0f };
    Vector3 groundAmbient = { 1.0f, 1.0f, 1.0f };
    /// The sun in the rooms: none.
    Vector3 sunColour;
    /// Not the light of the frame where the light of outside falls: these two in place of the colours of Frame::light, the
    /// ambient on all sides. For what the game lights otherwise, such as the windows. Off: the light of the frame.
    bool ownOutside = false;
    Vector3 outsideAmbient;
    Vector3 outsideSunColour;
    /// A light the whole building gives itself, as when the player points at it: added to the ambient colours, so the
    /// textures show in it. 0: none.
    Vector3 highlight;
    /// Which fogs the group takes, the strongest first, and how many of the four. 0: the first ones of the frame, as the
    /// ground does. A number is a place in Frame::fogs, or what BuildingGroupFog gives for BuildingFrame::groupFogs; one
    /// past the last fog is taken as the last. All of them take the colours of the first one named.
    ///
    /// The weights of the fogs named must sum to 1, so the only fog of a group has a weight of 1. Those of the frame's
    /// first MIXED_FOGS are brought to that sum among themselves, which is why the fogs of the groups have a list apart.
    std::array<uint32_t, MIXED_FOGS> fogs = {};
    uint32_t fogCount = 0;
    /// How much of the fog the group takes: 1 all of it, as the ground, 0 none. Between the two it does nothing to a fog
    /// that is Fog::older, of which a group takes all or, with 0, none; 0 leaves such a fog only when the two lists of fogs
    /// fill the MAX_FOGS places.
    float fogShare = 1.0f;
};

/// How a batch is put over what is behind it.
enum class BuildingBlend : uint8_t {
    Opaque,
    /// Nothing is drawn where the alpha is under 128 / 255.
    CutOut,
    /// By the alpha. Drawn after the opaque ones, without writing depth.
    Blended,
    /// Added, times the alpha: the blending multiplies by it, not the program. Drawn after the opaque ones, without writing
    /// depth. The fogs and the grid of lit fog only darken it: what is behind has their colour already. The programs
    /// have both ways and the files name none; the client fogs the models it adds with black, and this is the same. The
    /// fogs lessen the alpha as well, the grid the colour alone.
    Added,
};

constexpr uint32_t BUILDING_MAX_PICTURES = 9;
/// For a texture that a file does not name or that cannot be read: the filling puts the flat picture that shows least.
constexpr uint32_t BUILDING_NO_PICTURE = UINT32_MAX;

/**
 * A material of a file.
 */
struct BuildingMaterial {
    /// The number of the shader, as the file has it.
    uint32_t shader = 0;
    BuildingBlend blend = BuildingBlend::Opaque;
    /// The flags of the file: no light, no fog, the picture is clamped along its first and its second axis.
    bool unlit = false;
    bool unfogged = false;
    bool clampU = false;
    bool clampV = false;
    /// Slots in the shared image array, in the order of the file: its three textures, then for shader 23 what the file
    /// has in place of the second colour, the second flags and the four numbers after them. BuildingPictureCount says
    /// how many are read.
    std::array<uint32_t, BUILDING_MAX_PICTURES> pictures = { BUILDING_NO_PICTURE, BUILDING_NO_PICTURE, BUILDING_NO_PICTURE, BUILDING_NO_PICTURE, BUILDING_NO_PICTURE,
        BUILDING_NO_PICTURE, BUILDING_NO_PICTURE, BUILDING_NO_PICTURE, BUILDING_NO_PICTURE };
    /// A light the surface gives itself, as lamps and windows at night: the caller works out its colour by the hour. Added to
    /// the ambient colours as BuildingLight::highlight is. 0: none. An unlit material takes neither.
    Vector3 glow;
    /// The colour of the file that shader 23 mixes in by the alpha of the vertex's weights.
    Vector3 tint;
    /// How far the first and the second set of coordinates have moved, in repeats. A layer that is mirrored does not, nor
    /// does any of shader 23.
    std::array<Vector2, 2> shift = {};
};

/**
 * Where a building stands: from the space of the file to ground space (Frame), so with the place minus Frame::origin.
 *
 * It turns, moves, and may scale by the same number on the three axes: the programs bring the normals back to unit length
 * themselves. A scale that differs by axis would tilt them.
 */
struct BuildingPlacement {
    Matrix toGround;
    /// The same of the frame before, from this frame's origin too. Only the programs that write motion read it.
    Matrix previousToGround;
    /// How much of the light baked in the vertices is added where the light is that of outside: 0 none, 1 as much as in a
    /// room. Between the two the colours of the vertices are already lessened by the alpha, and 0 lessens them once more.
    float bakedOutside = 0.0f;
};

/// How many places one block, and so one draw, may hold.
constexpr uint32_t BUILDING_MAX_PLACEMENTS = 256;

/// The lists of the local lights by cell. The view is cut in tiles, and in depth in slices that grow with the distance:
/// slice s starts at nearest * (farthest / nearest) ^ (s / slices).
///
/// The programs read two buffers of set 1 (Layout.h). At binding 22 a storage buffer, the lamps, BUILDING_LAMP_BYTES each. At
/// binding 23 a texel buffer of whole numbers of 32 bits without a sign (R32_UINT), the cells, BUILDING_CELL_WORDS numbers
/// each: how many lamps reach the cell, then their places in the first buffer. The programs take BUILDING_LAMPS_IN_A_CELL of
/// them at most, and do not check that a place is in the buffer: the caller does.
/// The cell of a tile is column + across * (row + down * slice), the rows counted from the bottom of the screen.
/// What is nearer than nearest is in the first slice; past farthest there is none, so no lamp lights anything there.
struct BuildingCells {
    float nearest = 1.0f;
    float farthest = 800.0f;
    uint32_t across = 16;
    uint32_t down = 9;
    uint32_t slices = 24;
};

constexpr uint32_t BUILDING_CELL_WORDS = 33;
constexpr uint32_t BUILDING_LAMPS_IN_A_CELL = BUILDING_CELL_WORDS - 1;

/// A local light: on all sides, or in a cone.
struct BuildingLamp {
    /// In ground space, so minus Frame::origin.
    Vector3 place;
    /// In linear light, times its strength.
    Vector3 colour;
    /// The whole colour up to the first distance, nothing from the second on.
    float start = 0.0f;
    float end = 1.0f;
    /// The rest is for a cone. The two distances above are counted along its axis then.
    bool cone = false;
    /// The way it shines, in ground space, of length 1.
    Vector3 direction = { 0.0f, 0.0f, -1.0f };
    /// From the axis, in radians, a quarter of a turn at most, as the programs light nothing behind the lamp: the whole
    /// colour up to the first angle, nothing from the second on.
    float innerAngle = 0.0f;
    float outerAngle = 0.0f;
    /// The power of the fall between the two angles: 1 falls evenly with the cosine.
    float edgePower = 1.0f;
};

/// How many maps of the sun there may be.
constexpr uint32_t BUILDING_MAX_SHADOW_MAPS = 4;

/// The maps of the sun, each a layer of BuildingFrame::shadowMaps, the nearest first.
struct BuildingShadows {
    struct Map {
        /// From ground space to the map: -1 to 1 across and down it, and in z the depth it holds, 0 to 1.
        Matrix toMap;
        /// The distance along the view up to which it is read; the last one is read beyond as well, where it fades out.
        float farthest = 0.0f;
    };

    std::array<Map, BUILDING_MAX_SHADOW_MAPS> maps;
    /// 0: no shadow.
    uint32_t count = 0;
    /// How many texels a map is wide, and high. Above 0. The points read are one texel apart.
    float size = 1.0f;
};

// ---------------------------------------------------------------------------------------------------------------
// The choice of programs
// ---------------------------------------------------------------------------------------------------------------

/// What decides the programs of a batch.
struct BuildingKind {
    /// As in the material.
    uint32_t shader = 0;
    BuildingBlend blend = BuildingBlend::Opaque;
    bool unfogged = false;
    BuildingQuality quality;
    BuildingWays ways;
    /// The pass that writes depth and normals before the colours. Off for the colours.
    bool prepass = false;
    /// The prepass writes how far each pixel moved as well.
    bool motion = false;

    bool operator==(const BuildingKind&) const = default;
};

enum class BuildingChoice : uint8_t {
    Chosen,
    /// Shaders 10 and 14, windows on water: the programs of buildings draw nothing for them.
    Window,
    /// Shader 22: which of its textures and coordinates go where is not known.
    Parallax,
    /// A number past the last shader.
    Shader,
    /// Blended batches are not in the prepass.
    BlendedPrepass,
    /// Cut out batches that are drawn with shaders 8, 21 and 24: the program of the prepass does not cut these, that of the
    /// colours does. They write their depth with their colours. The pictures a pass makes from the prepass, Frame::shadowMask,
    /// light0 and light1, then hold what is behind them: their colours are better chosen with BuildingLightSource::Cells.
    CutOutPrepass,
    /// Not written yet.
    Motion,
};

/**
 * The programs of a kind of batch. Nothing is opened, printed or kept: the same kind gives the same programs.
 *
 * @return other than Chosen for a kind that cannot be drawn with these programs; @p programs is then empty, and the
 *         batch keeps the drawing it has. After the two results that name the prepass its colours can still be chosen
 */
BuildingChoice ChooseBuildingPrograms(const BuildingKind& kind, ProgramPair& programs);

/// How many textures of the file a shader reads, the first ones; 0 for one ChooseBuildingPrograms refuses.
uint32_t BuildingPictureCount(uint32_t shader);

/// The number in BuildingLight::fogs of fog @p i of BuildingFrame::groupFogs. It moves when the fogs of the frame become
/// more or fewer. For one that has none, a number the filling takes as the last fog.
uint32_t BuildingGroupFog(const BuildingFrame& frame, uint32_t i);

// ---------------------------------------------------------------------------------------------------------------
// The vertices
// ---------------------------------------------------------------------------------------------------------------
//
// What a vertex holds, by location. The programs of the colours name all nine: a location without a stream still needs
// one that gives what stands for it.
//
//     0  three numbers  the place, in the space of the file
//     1  three numbers  the normal, in the space of the file; not 0
//     2  four numbers   the first colour: red, green, blue of the light baked at the vertex, half of what it adds, without
//                       the ambient colour of the building; alpha the share of the light of outside (BuildingLight). They
//                       are the colours of the file as they are read, before anything fades them toward the doors: the
//                       programs multiply them by 1 - alpha + BuildingPlacement::bakedOutside, held between 0 and 1
//     3  four numbers   the second colour; only its alpha is read, how much of the first layer shows
//     4  two numbers    the first set of coordinates
//     5  two numbers    the second
//     6  two numbers    the third
//     7  two numbers    the fourth, read by shader 23 alone
//     8  four numbers   red, green, blue the weights of the first three layers of shader 23, alpha the share of its tint
//
// A list the file does not have is given as: first colour 0, 0, 0 and in alpha 1 outside, 0 in a room; second colour
// alpha 1; coordinates 0; weights 1, 0, 0, 0.
//
// The programs of the prepass read locations 0 and 1, the first colour at 2 and the first coordinates at 3 when nothing
// is cut out, and the nine above when something is.

/// A bit for each location that a shader reads beyond the place, the normal, the first colour and the first set of
/// coordinates: what a caller must have on the card for it.
constexpr uint32_t BUILDING_SECOND_COLOUR = 1u << 3;
constexpr uint32_t BUILDING_COORDINATES_2 = 1u << 5;
constexpr uint32_t BUILDING_COORDINATES_3 = 1u << 6;
constexpr uint32_t BUILDING_COORDINATES_4 = 1u << 7;
constexpr uint32_t BUILDING_WEIGHTS = 1u << 8;

/// The bits above for a shader. Where a file lacks a list, what stands for it does.
uint32_t BuildingVertexNeeds(uint32_t shader);

// ---------------------------------------------------------------------------------------------------------------
// The filling
// ---------------------------------------------------------------------------------------------------------------
//
// As for the ground (Ground.h): every function writes one block, builds it apart, copies it over once and never reads the
// memory it was given. It keeps nothing, so several threads may fill different memory at the same time. It returns
// false, with nothing written, when the memory is smaller than the block. Memory that a frame in flight may still read
// must not be written.
//
// By how often they change:
//
//     a frame                    scene, extra light, light, projection, screen, cells, shadows
//     a building in a frame      places
//     a group and a material     surface
//     a material                 material, coordinates
//
// The light block is one more for each pair of a group and a material that BuildingLightIsOwn names, few in a frame.

constexpr size_t BUILDING_SCENE_BYTES = SCENE_BYTES;
constexpr size_t BUILDING_EXTRA_LIGHT_BYTES = EXTRA_LIGHT_BYTES;
constexpr size_t BUILDING_LIGHT_BYTES = LIGHT_BYTES;
constexpr size_t BUILDING_PROJECTION_BYTES = PROJECTION_BYTES;
constexpr size_t BUILDING_SCREEN_BYTES = 32;
constexpr size_t BUILDING_CELLS_BYTES = 48;
constexpr size_t BUILDING_LAMP_BYTES = 192;
constexpr size_t BUILDING_SHADOWS_BYTES = 2288;
constexpr size_t BUILDING_SURFACE_BYTES = 448;
constexpr size_t BUILDING_MATERIAL_BYTES = 144;
constexpr size_t BUILDING_COORDINATES_BYTES = 32;
constexpr size_t BUILDING_PLACES_START_BYTES = 80;
constexpr size_t BUILDING_PLACE_BYTES = 112;

/// The size of the block of @p placements placements.
constexpr size_t BuildingPlacesBytes(size_t placements) {
    return BUILDING_PLACES_START_BYTES + placements * BUILDING_PLACE_BYTES;
}

/// Pixel stage, a block for the frame: the fogs, in view space, and the switches of the picture. Not the bytes of the
/// ground's: the strength of the baked light is in it.
bool FillBuildingScene(const BuildingFrame& frame, std::span<std::byte> to);

/// Pixel stage, a block for the frame: a second light from a direction. Nothing gives one, so it is dark.
bool FillBuildingExtraLight(const BuildingFrame& frame, std::span<std::byte> to);

/// Pixel stage, a block for the frame: the sun and the three ambient colours of outside. Not the bytes of the ground's
/// either. The one filled with a BuildingLight() and a BuildingMaterial() serves all batches but those BuildingLightIsOwn names.
bool FillBuildingLight(const BuildingFrame& frame, const BuildingLight& light, const BuildingMaterial& material, std::span<std::byte> to);

/// Whether a batch needs a light block of its own: it has a glow, a highlight or its own light of outside.
bool BuildingLightIsOwn(const BuildingLight& light, const BuildingMaterial& material);

/// Vertex stage, a block for the frame: from view space to the screen. The bytes of the ground's: one block serves both.
bool FillBuildingProjection(const BuildingFrame& frame, std::span<std::byte> to);

/// Pixel stage, a block for the frame: the size of the screen.
bool FillBuildingScreen(const BuildingFrame& frame, std::span<std::byte> to);

/// Pixel stage, a block for the frame: how the view is cut in cells. Read by the batches that find their lights by cells.
///
/// @param lights  false when there is no light: the programs then read neither list. The same without a nearest above 0 and
///                a farthest above it
bool FillBuildingCells(const BuildingCells& cells, bool lights, std::span<std::byte> to);

/// A light of the list of lamps, BUILDING_LAMP_BYTES each, one after the other in the buffer the programs bind (Layout.h).
bool FillBuildingLamp(const BuildingFrame& frame, const BuildingLamp& lamp, std::span<std::byte> to);

/// Pixel stage, a block for the frame: the maps of the sun. Read with BuildingWays::shadowMaps only.
bool FillBuildingShadows(const BuildingFrame& frame, const BuildingShadows& shadows, std::span<std::byte> to);

/**
 * Vertex stage, a block for each building in a frame, or for each draw of several: from the file to view space for each
 * placement, and how far the coordinates have moved. The program takes placement number instance - first instance.
 *
 * One block serves all batches of the building whose materials have the same shift: all that do not move. Those of shader
 * 8 have one of their own, for their second layer lies on the world as a layer of the ground does.
 *
 * @param placements  1 to BUILDING_MAX_PLACEMENTS; BuildingPlacesBytes(count) are written
 * @return false also when there are none or too many
 */
bool FillBuildingPlaces(const BuildingFrame& frame, std::span<const BuildingPlacement> placements, const BuildingMaterial& material, std::span<std::byte> to);

/// Pixel stage, a block for each pair of a group and a material: the light and the fogs of the group, how the alpha is
/// used, and what the surface gives itself. Materials that agree on blend, unlit, unfogged and glow share it. Of the frame it
/// holds how many fogs there are, no more.
bool FillBuildingSurface(const BuildingFrame& frame, const BuildingLight& light, const BuildingMaterial& material, const BuildingQuality& quality, std::span<std::byte> to);

/// Pixel stage, a block for each material: its shader and its tint.
bool FillBuildingMaterial(const BuildingMaterial& material, const BuildingQuality& quality, std::span<std::byte> to);

/// Vertex stage, a block for each material: where each set of coordinates of its shader comes from.
bool FillBuildingCoordinates(const BuildingMaterial& material, const BuildingQuality& quality, std::span<std::byte> to);

/// Where the caller has put the blocks of the pixel stage: addresses the graphics card reads, multiples of 16.
struct BuildingPixelBlocks {
    uint64_t surface = 0;
    uint64_t material = 0;
    uint64_t cells = 0;
    uint64_t scene = 0;
    uint64_t screen = 0;
    uint64_t extraLight = 0;
    uint64_t light = 0;
    /// The same as unread without BuildingWays::shadowMaps.
    uint64_t shadows = 0;
    /// Given to the registers these programs do not read.
    uint64_t unread = 0;
};

/// The same for the vertex stage: multiples of 16 as well.
struct BuildingVertexBlocks {
    uint64_t places = 0;
    uint64_t coordinates = 0;
    uint64_t projection = 0;
    uint64_t unread = 0;
};

/**
 * The record of a batch's draw for the pixel stage, RECORD_BYTES long (Layout.h): the addresses of its blocks and the
 * slots of its pictures and samplers.
 */
bool FillBuildingPixelRecord(const BuildingFrame& frame, const BuildingMaterial& material, const BuildingQuality& quality, const BuildingPixelBlocks& blocks, std::span<std::byte> to);

/// The record of a batch's draw for the vertex stage, RECORD_BYTES long.
bool FillBuildingVertexRecord(const BuildingFrame& frame, const BuildingVertexBlocks& blocks, std::span<std::byte> to);

} // namespace ModernPrograms
