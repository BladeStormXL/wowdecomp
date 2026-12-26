#pragma once

// The standing grass and the flowers of the ground: the plants of a chunk as the card reads them, the programs that draw
// them and what they read, and the picture of the lamps seen from above that lights them. Nothing here knows a graphics
// device or opens a file, and nothing here says what grows where: the caller gives the list of the plants of a chunk
// (GrassPlant), and owns the pictures, the memory, the draws and the waits.
//
// What is kept and what moves:
//
//     a chunk      PlantGrass, once, from the caller's list: the plants and their runs by model. Never changed until the
//                  chunk goes. Places are relative to the chunk, so every view of a frame that draws plants, a mirrored
//                  one included, shares it.
//     a view       FillGrassPlaces for each chunk drawn, FillGrassFade and the records of the plants.
//     a frame      GrassMoment: the time of the wind and who pushes the plants aside. PlanGrassLamps, once, with the main
//                  view, and the blocks and records of its draws: a mirrored view reads the same picture of the lamps,
//                  and planning for it as well would make both draws again each frame.
//
// Where it stands in a frame (the numbers of Passes.h):
//
//     1   the maps of the sun               read by the plants themselves, one read of five points
//         the lists of the lamps by cell    read by the second step of the picture of the lamps
//     2   depth and normals                 the plants are not in it: no program draws them there
//     4c  the picture of the lamps          two draws, only when PlanGrassLamps says so
//     5   colours of the solid things
//     5b  the plants                        after the solid things, before the fog over the screen and any blended thing;
//                                           they write the colour and, in a second target, the linear depth
//     6   the fog over the screen           it finds the plants in the linear depth
//
// The plants take no occlusion and read no shadow mask; they cast no shadow: no program is known to draw them into a map
// of the sun, so the views of the sun draw none.

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include "engine/graphics/device/modern-programs/Frame.h"
#include "engine/graphics/device/modern-programs/Layout.h"
#include "engine/graphics/device/modern-programs/Passes.h"
#include "engine/graphics/device/modern-programs/Scene.h"

namespace ModernPrograms {

// ---------------------------------------------------------------------------------------------------------------
// The settings
// ---------------------------------------------------------------------------------------------------------------

/// The density the plants of a chunk are planted with: the most a player can ask for.
constexpr uint32_t GRASS_FULL_DENSITY = 256;
/// The sizes GrassSettings::lampPictureSize is held between.
constexpr uint32_t SMALLEST_GRASS_LAMP_PICTURE = 64;
/// 2048 is 80 MB of pictures: more is refused, so that no setting can take the memory of a small card.
constexpr uint32_t LARGEST_GRASS_LAMP_PICTURE = 2048;

/**
 * What a player chooses. The defaults are the picture the proofs were made with. Most other values lessen it; two go
 * above it, and cost more:
 *
 *     groundEffectDist above 320   plants farther away: the chunks planted and drawn grow with its square, and the
 *                                  picture of the lamps covers twice that distance with the same texels. No upper bound
 *                                  here: the caller holds it to what its map keeps loaded.
 *     lampPictureSize above 1024   a finer light of the lamps: 20 bytes a texel, 80 MB at 2048, the most taken.
 *
 * groundEffectDensity, groundEffectDist and groundEffectFade are names of settings of the game; what the third one counts is
 * a guess. The others are ours.
 */
struct GrassSettings {
    /// How much of what is planted is drawn, GRASS_FULL_DENSITY for all of it, counted by GRASS_DENSITY_STEP: a
    /// number between two steps is the lower one. Under one step, 0 to 15: no grass at all, nothing planted, no picture, no
    /// step of the lamps, no draw.
    uint32_t groundEffectDensity = GRASS_FULL_DENSITY;
    /// How far from the eye plants are drawn. 0 or less: no grass at all.
    float groundEffectDist = 320.0f;
    /// Where the plants start to fade, by a dither, up to groundEffectDist; 0 or less: from the eye on. At
    /// groundEffectDist or past it they end at once, on a line that shows: how long the fade is at least is the caller's
    /// to hold. The default is chosen: the last eighth of the way.
    float groundEffectFade = 280.0f;
    /// The density of the chunks at groundEffectDist: from thinFrom on, a chunk takes fewer plants the farther it is.
    /// The same as groundEffectDensity or more: no thinning. Counted by GRASS_DENSITY_STEP as well; under one step the
    /// farthest chunks draw nothing.
    ///
    /// A chunk changes density by whole steps as the eye moves, with no fade of its own: the plants of a step come and go
    /// at once. Past groundEffectFade the dither hides it; nearer, it shows.
    uint32_t farDensity = GRASS_FULL_DENSITY;
    /// The share of groundEffectDist at which the thinning starts.
    float thinFrom = 0.5f;
    /// The plants read the shadow of the sun from its maps (SceneWays::shadowMaps). Off, they are lit all over.
    bool sunShadows = true;
    /// The lamps light the plants, through a picture seen from above. Off: no picture, no step, plants lit by sun and
    /// sky alone.
    bool lamps = true;
    /// The side of that picture, in texels.
    uint32_t lampPictureSize = 1024;

    bool operator==(const GrassSettings&) const = default;
};

/// Whether any plant is drawn with these settings.
bool HasGrass(const GrassSettings& settings);

/// Where the fade starts and ends, with the settings brought back to numbers that draw.
float GrassFadeStart(const GrassSettings& settings);
float GrassFadeEnd(const GrassSettings& settings);

/**
 * The density of a chunk whose nearest point is this far from the eye: 0 past groundEffectDist, the setting up to
 * thinFrom, then a straight line down to farDensity, brought to the nearest step. Always a multiple of
 * GRASS_DENSITY_STEP, so that GrassCount is exact for it: with the defaults a chunk has one of 16 densities, and with a
 * thinning as many as lie between the two settings.
 */
uint32_t GrassDensityAt(const GrassSettings& settings, float distance);

/// What the caller has to give, which is no quality.
struct GrassWays {
    /// The plants write the linear depth in a second target, Picture::LinearDepth, for the fog over the screen and the soft
    /// edges that come after. Off, for a caller without that picture: one target.
    bool depthTarget = true;
    /// The plants read the grid of lit fog themselves (Frame::fogGrid): for a caller that draws them after the fog over
    /// the screen. Before it, as in the order above, off: that draw fogs them.
    bool fogGrid = false;
    /// The sun reaches no plant more than its GrassPlant::sun says: for a caller that gives it, from the shadow its map stores.
    /// Off, that number is not read. On, plants that are all left at 1 look as they do with it off.
    bool bakedShadow = false;

    bool operator==(const GrassWays&) const = default;
};

/// What is chosen and is no setting.
struct GrassValues {
    /// The side of the square the picture of the lamps covers, in the units of ground space. 0: twice groundEffectDist,
    /// so that every plant drawn is inside it.
    float lampSpan = 0.0f;
    /// The picture is seen from this far above the eye, and holds what lies down to lampDeep under that.
    float lampAbove = 1500.0f;
    float lampDeep = 3000.0f;
    /// The centre of the picture follows the eye by steps of this length, so that its first step is made again only when the
    /// eye has gone that far. 0: it is the eye itself, and the ground from above is drawn again each time the eye moves.
    /// Past the edge of the picture a plant takes the light of the edge.
    ///
    /// 0 is the default because a step is not the same picture: the texels then lie elsewhere under the plants, and in two
    /// views about one pixel in a hundred changed, by two levels at most, with a step of one texel as with one of sixteen.
    /// A caller that takes that for the draw it saves gives a whole number of texels, GrassLampPlan::side / size each.
    float lampCentreStep = 0.0f;
    /// Multiplies the size of every plant.
    float plantScale = 1.0f;
};

// ---------------------------------------------------------------------------------------------------------------
// The plants of a chunk
// ---------------------------------------------------------------------------------------------------------------

/// A chunk has this many cells across and down.
constexpr uint32_t GRASS_CELLS = 8;
constexpr uint32_t GRASS_CHUNK_VERTICES = 145;
constexpr uint32_t GRASS_NO_MODEL = UINT32_MAX;
/// A chunk has at most this many doodads, so at most this many runs.
constexpr uint32_t GRASS_MAX_RUNS = 64;
/// The side of a chunk and of one of its cells, in the units of the world.
constexpr float GRASS_CHUNK_SIDE = 100.0f / 3.0f;
constexpr float GRASS_CELL_SIDE = GRASS_CHUNK_SIDE / 8.0f;

/// GrassDoodad::flags.
constexpr uint32_t GRASS_LEANS_WITH_GROUND = 1;
constexpr uint32_t GRASS_OWN_COLOUR = 2;

/// A kind of plant.
struct GrassDoodad {
    /// Any number the caller knows the model by; the runs of a chunk are by this number. GRASS_NO_MODEL: its model is not
    /// there: its plants are left out, and every other one stays as it is, its phase in the wind as well.
    ///
    /// The vertices of a model carry the sway of its doodad (GrassVertex): two doodads that share a file and sway
    /// differently are two models here.
    uint32_t model = GRASS_NO_MODEL;
    /// GRASS_LEANS_WITH_GROUND, GRASS_OWN_COLOUR (it does not take the colour of the ground's vertices).
    uint32_t flags = 0;
    /// How far the plant is pushed aside by who walks through it: 0 to 4, since it is kept as a byte of a quarter of it.
    /// That quarter is a guess: the program takes a quarter of the byte again (see GrassMoment).
    float push = 1.0f;
};

/**
 * A chunk of ground, as its map file gives it. Vertex number row * 17 + column is a corner of the cells (9 a row, 9 rows),
 * row * 17 + 9 + column the middle of a cell (8 a row): the order of the file.
 */
struct GrassChunk {
    /// Where the chunk is on its map, in chunks: 16 times the number of its tile plus its place in the tile. The first
    /// number of a tile's name goes with column.
    uint32_t column = 0;
    uint32_t row = 0;
    /// The world place of the corner the file gives for the chunk: its greatest x and y. Plants are set on the numbers a
    /// world place can hold, then given relative to this corner: nothing is lost by it.
    Vector3 corner;
    /// GRASS_CHUNK_VERTICES heights over corner.z. Fewer: nothing is planted.
    std::span<const float> heights;
    /// As many colours, red, green and blue, 127 for a ground that changes nothing. Empty: all 127.
    std::span<const std::array<uint8_t, 3>> colours;
    /// What grows here, GRASS_MAX_RUNS at most: what is past them is not looked at.
    std::span<const GrassDoodad> doodads;
};

/**
 * A plant of a chunk, as the caller sets it. Its height, its normal and its colour are those of the triangle of ground
 * under it, and are not given.
 */
struct GrassPlant {
    /// The cell it stands in, 0 to GRASS_CELLS - 1: rows go down the world's x and columns down its y, from the corner.
    uint8_t row = 0;
    uint8_t column = 0;
    /// Its number in GrassChunk::doodads.
    uint8_t doodad = 0;
    /// When the plant comes as the density grows, under GrassPlanting::density: 0 is the last to go. GrassCount brings a
    /// density down to a whole part of the planted one, of GRASS_DENSITY_STEPS, so the plant is drawn from the first of these
    /// above this number on. It never falls along the list, and is under GrassPlanting::density: a plant with a lower one
    /// than the plant before it is taken to have the same, one that is too high the highest.
    uint8_t density = 0;
    /// Its place in the cell, along the rows and along the columns, 0 to GRASS_CELL_SIDE.
    float down = 0.0f;
    float across = 0.0f;
    /// Its turn about the vertical, in radians, 0 to 2 pi.
    float turn = 0.0f;
    /// 0 to 2: a size is kept as a byte of half of it, and a greater one is held to 2.
    float size = 1.0f;
    /// The most of the sun that may reach it, 0 for none to 1 for all: the shadow the map stores for the ground under it. Read
    /// with GrassWays::bakedShadow alone. The light of the sun is multiplied by the lower of this and of what the maps of the
    /// sun and the clouds let through, so a plant in both shadows is no darker than in the deeper one; the light of the sky
    /// and of the lamps stays whole.
    float sun = 1.0f;
};

/// Which way the ground under a place of a cell faces, one long, as PlantGrass gives it to a plant there: for a caller that
/// plants no steep ground. All 0 for a cell that is not there and a chunk without all its heights.
Vector3 GrassGroundNormal(const GrassChunk& chunk, uint32_t row, uint32_t column, float down, float across);

/// What GrassPlanting::phaseStart is added to for a chunk: a number made from its column and row.
uint32_t GrassChunkPhase(uint32_t column, uint32_t row);

/// How a chunk is planted.
struct GrassPlanting {
    /// The density the list of the caller is made for, held under GRASS_FULL_DENSITY: GRASS_FULL_DENSITY, so that every
    /// lower setting is a part of what is planted. The same for every chunk of a caller. 0: nothing is planted.
    uint32_t density = GRASS_FULL_DENSITY;
    /// The phase of a plant in the wind is made from its rank in the list of its chunk, GrassChunkPhase of the chunk and
    /// this number: left at 0 everywhere, two chunks still do not sway alike. A caller that wants a count of its own for a
    /// chunk gives that count minus GrassChunkPhase.
    uint32_t phaseStart = 0;
};

/**
 * A plant, as the card reads it, one for each copy of its model: 28 bytes.
 *
 *     byte  0  location 7   three floats: the place, relative to GrassChunk::corner, in the axes of the world
 *     byte 12  location 4   four bytes, 0 to 1: the normal of the ground times 0.5 plus 0.5, then GrassDoodad::push / 4,
 *                           a guess
 *     byte 16  location 5   four bytes, 0 to 1: red, green, blue of the ground under it, doubled by the program; GrassPlant::sun
 *              location 6   the same bytes: the program names the input and does not read it
 *     byte 20  location 8   four bytes, 0 to 1: the axis it is turned about times 0.5 plus 0.5, then the angle / pi
 *     byte 24  location 9   four bytes, 0 to 1: its size / 2, its phase in the wind / 2 pi, two unused
 */
struct GrassInstance {
    std::array<float, 3> place = {};
    std::array<uint8_t, 3> normal = {};
    uint8_t push = 0;
    std::array<uint8_t, 4> colour = {};
    std::array<uint8_t, 3> axis = {};
    uint8_t angle = 0;
    uint8_t size = 0;
    uint8_t phase = 0;
    std::array<uint8_t, 2> unused = {};
};

constexpr size_t GRASS_INSTANCE_BYTES = 28;
static_assert(sizeof(GrassInstance) == GRASS_INSTANCE_BYTES);

constexpr uint32_t GRASS_NORMAL_LOCATION = 4;
constexpr uint32_t GRASS_COLOUR_LOCATION = 5;
constexpr uint32_t GRASS_COLOUR_AGAIN_LOCATION = 6;
constexpr uint32_t GRASS_PLACE_LOCATION = 7;
constexpr uint32_t GRASS_TURN_LOCATION = 8;
constexpr uint32_t GRASS_SIZE_LOCATION = 9;

/**
 * A vertex of a model of a plant, as the card reads it: 36 bytes. The caller makes them from the file of the model, which
 * has one section and one batch.
 *
 *     byte  0  location 0   three floats: the place in the model
 *     byte 12  location 1   two floats: where its picture is read
 *     byte 20  location 2   two floats: 1 if the vertex sways and 0 if it stands (GrassSways), then the sway of the doodad
 *     byte 28  location 3   two floats: the second pair of the file, which the programs drawn here do not read
 */
struct GrassVertex {
    std::array<float, 3> place = {};
    std::array<float, 2> texture = {};
    float sways = 0.0f;
    float sway = 1.0f;
    std::array<float, 2> second = {};
};

constexpr size_t GRASS_VERTEX_BYTES = 36;
static_assert(sizeof(GrassVertex) == GRASS_VERTEX_BYTES);

/// Whether a vertex this high in its model sways: above half a unit. A guess: the files carry no such mark.
constexpr bool GrassSways(float height) {
    return height > 0.5f;
}

/// How many parts the full density is cut in: a run knows how many of its plants each part brings.
constexpr uint32_t GRASS_DENSITY_STEPS = 16;
constexpr uint32_t GRASS_DENSITY_STEP = GRASS_FULL_DENSITY / GRASS_DENSITY_STEPS;

/**
 * The plants of one model in a chunk: one draw of GrassRun::count copies from the copy GrassRun::first on.
 *
 * Inside a run the plants are in the order of the caller's list, so a lower density is the start of the run: a plant
 * kept at a lower density stands exactly where it stands at the full one, and a setting or the distance changes a count.
 */
struct GrassRun {
    uint32_t model = GRASS_NO_MODEL;
    uint32_t first = 0;
    uint32_t count = 0;
    /// upTo[s]: how many of them the first (s + 1) of GRASS_DENSITY_STEPS parts of the planted density bring.
    std::array<uint32_t, GRASS_DENSITY_STEPS> upTo = {};
};

/// How many plants of a run a density draws. Exact for a multiple of a sixteenth of the planted density; any other is
/// brought down to one.
uint32_t GrassCount(const GrassRun& run, const GrassPlanting& planting, uint32_t density);

struct GrassPlanted {
    /// Written, or needed when there was not enough room.
    uint32_t plants = 0;
    uint32_t runs = 0;
};

/**
 * Makes the plants of a chunk from the list of the caller: sorted in runs by model, set on the ground, turned and coloured.
 * The same list gives the same bytes in every run and on every thread; nothing is kept and no memory is taken beyond what
 * is given and a few kilobytes of the stack.
 *
 * A plant that is in no cell of the chunk, whose doodad is not there or has no model, or whose ground has a height that is no
 * number or without end, is left out, and keeps its rank in the count of the phases.
 *
 * @param list    a plant of a low GrassPlant::density first; a good list spreads those of each density over the whole chunk
 * @param plants  room for the plants, as many as @p list has at most; ordered by run
 * @param runs    room for GRASS_MAX_RUNS runs; in the order of their model numbers
 * @return false, with nothing written and what is needed in @p planted, when there is not enough room
 */
bool PlantGrass(const GrassChunk& chunk, std::span<const GrassPlant> list, const GrassPlanting& planting, std::span<GrassInstance> plants, std::span<GrassRun> runs,
    GrassPlanted& planted);

// ---------------------------------------------------------------------------------------------------------------
// The programs of the plants
// ---------------------------------------------------------------------------------------------------------------

/**
 * The two programs of every plant. Their state: depth tested less or equal and written, no blending (the fade and the cut
 * of the picture drop pixels), no face culled unless the material of the model is one sided, then the back ones, a front
 * face being the one whose corners turn counter clockwise on a screen whose y goes down, and two targets with
 * GrassWays::depthTarget: the colour, then Picture::LinearDepth, both kept as they are where no plant is.
 */
ProgramPair ChooseGrassPrograms(const GrassSettings& settings, const GrassWays& ways, const SceneWays& scene);

/// What moves from frame to frame.
struct GrassMoment {
    /// The time of the wind, in seconds from any start: it is brought back to one turn of the sway here, in doubles, so
    /// nothing jumps however long it runs. A plant sways once in 6.3 seconds.
    double time = 0.0;
    /// How strong the wind is. What a weather should give is not known. The program moves a vertex that sways by
    ///
    ///     max(0.06 * GrassVertex::sway * GrassVertex::sway * wind, 0.06)
    ///
    /// of a unit to each side: 0.06 is its floor, not a rest at 0. A plant of sway 1 so sways as much at 0 as at 1, and more only
    /// above 1; one of a smaller sway needs a stronger wind to pass the floor. Grass that stands still is a time that does
    /// not go on: each plant then stays bent by about as much, its own way. Upright and still is GrassVertex::sways at 0,
    /// which is in the vertices of the model.
    float wind = 1.0f;
    /// Who pushes the plants aside: the place of its feet, in ground space, how strongly and from how far. Without a reach
    /// and a strength above 0: nobody.
    ///
    /// A vertex of a plant moves away from the pusher, level with the ground, by
    ///
    ///     pushStrength * GrassDoodad::push / 16 * (its height above pusher.z) * min(max(pushReach - d, 0), 1)
    ///
    /// with d from the pusher to the root of the plant: whole up to pushReach - 1, fading over the last unit, nothing past
    /// pushReach; the higher above the feet a vertex is, the farther it goes, and one below them comes nearer.
    ///
    /// A plant whose root is exactly under or over the pusher, in x and in y, has no way to go: the program divides by
    /// that distance, and the plant is not drawn that frame. Nothing here can prevent it, since the places of the plants
    /// are not known when the block is filled; it takes the two floats to be the same.
    Vector3 pusher;
    float pushStrength = 0.0f;
    float pushReach = 0.0f;
};

// The filling: as every filling of this library, a block is built apart and copied over once, the memory given is never
// read, and false is returned, with nothing written, when it is too small.

constexpr size_t GRASS_PLACES_BYTES = 128;
constexpr size_t GRASS_FADE_BYTES = 16;
constexpr size_t GRASS_SURFACE_BYTES = 16;
constexpr size_t GRASS_FOG_CHOICE_BYTES = 80;

struct GrassLampPlan;

/**
 * Vertex stage, a block for each chunk drawn in a view: from the chunk to the view, the square of the picture of the
 * lamps, the wind and who pushes.
 *
 * @param corner  GrassChunk::corner minus Frame::origin, a subtraction the caller makes in doubles
 * @param lamps   the plan of the frame; one of defaults without lamps
 */
bool FillGrassPlaces(const SceneFrame& frame, const Vector3& corner, const GrassLampPlan& lamps, const GrassValues& values, const GrassMoment& moment,
    std::span<std::byte> to);

/// Vertex stage, one for a view: where the plants fade.
bool FillGrassFade(const GrassSettings& settings, std::span<std::byte> to);

/// Pixel stage, one for all plants of the same ways: whether they are held under GrassPlant::sun.
bool FillGrassSurface(const GrassWays& ways, std::span<std::byte> to);

/// Pixel stage, one for a view: which fogs of the scene block the plants mix, and whether they read the grid.
bool FillGrassFogChoice(const SceneFrame& frame, const GrassWays& ways, std::span<std::byte> to);

/// Slots in the two shared arrays that the frame does not name.
struct GrassSlots {
    /// GrassPicture::Lamps. Not read when the plan draws none: the black picture stands for it.
    uint32_t lamps = 0;
    /// GrassPicture::LampDepth and LampNormals, read by the second step of the picture of the lamps alone.
    uint32_t lampDepth = 0;
    uint32_t lampNormals = 0;
};

/// The addresses of the blocks of a draw of plants. The scene block, the screen, the two lights and the maps of the sun are
/// those of the buildings and the models (Scene.h), the projection as well.
struct GrassPixelBlocks {
    uint64_t surface = 0;
    uint64_t fogChoice = 0;
    uint64_t scene = 0;
    uint64_t screen = 0;
    uint64_t extraLight = 0;
    uint64_t light = 0;
    /// FillSunShadows. Read with the shadow of the sun alone.
    uint64_t sunShadows = 0;
    /// Any block of zeros, 80 bytes at least: for what the programs name and nothing here feeds, the shadows of clouds.
    uint64_t unread = 0;
};

struct GrassVertexBlocks {
    uint64_t places = 0;
    uint64_t fade = 0;
    uint64_t projection = 0;
    uint64_t unread = 0;
};

/**
 * The record of the pixel stage of a draw of plants.
 *
 * @param picture  the slot of the picture of the model; its sampler is Frame::layerSampler, which repeats
 * @param lamps    the plan of the frame; one of defaults without lamps
 */
bool FillGrassPixelRecord(const SceneFrame& frame, const GrassSlots& slots, const GrassLampPlan& lamps, const GrassPixelBlocks& blocks, uint32_t picture,
    std::span<std::byte> to);
bool FillGrassVertexRecord(const GrassVertexBlocks& blocks, std::span<std::byte> to);

// ---------------------------------------------------------------------------------------------------------------
// The picture of the lamps
// ---------------------------------------------------------------------------------------------------------------
//
// The plants do not look for the lamps themselves: they read their light in a square picture laid flat around the eye,
// at their own x and y. Two draws make it. The first draws the ground seen from above into two pictures, its depth from
// above and its normal. The second covers a third picture: for each texel it takes the place of the ground there, carries
// it to the view of the frame, finds its cell of lamps and sums them. So it holds the light of the lamps on the ground,
// and a plant takes it over its whole height.
//
// The second step finds the lamps through the cells of the view: outside the view its texels hold nothing of use, and it
// is made again whenever the view, the lamps or the first step change. The first step changes only with the ground under
// the square and with the square itself.
//
// Both draws have y up in their clip space, as the programs were written for: the device turns the viewport over if its
// own y goes down. The first is drawn with a depth buffer of the same size, of any format, cleared to far, tested less or
// equal and written; its two targets are cleared to 0. The second has no depth and no blending.

enum class GrassPicture : uint8_t {
    /// Red: how far under the plane above the ground lies.
    LampDepth,
    /// The normal of the ground times 0.5 plus 0.5.
    LampNormals,
    /// The sum of the lamps on the ground, in linear light.
    Lamps,
};

constexpr uint32_t GRASS_PICTURES = 3;

struct GrassPictureDescription {
    GrassPicture picture = GrassPicture::LampDepth;
    /// For a log.
    std::string_view name;
    PictureFormat format = PictureFormat::R32Float;
    /// Square, one level.
    uint32_t size = 0;
    /// Kept from frame to frame: the steps a plan leaves out have their pictures from an earlier frame.
    bool kept = true;
    uint64_t bytes = 0;
};

/**
 * The pictures of the lamps for these settings. None with the grass or its lamps off.
 *
 * @param to  room for GRASS_PICTURES of them
 * @return how many were written; 0 as well when there is not enough room
 */
uint32_t DescribeGrassPictures(const GrassSettings& settings, std::span<GrassPictureDescription> to);

/// Their bytes, with those of a depth buffer of 32 bits for the first step.
uint64_t GrassPictureBytes(const GrassSettings& settings);

enum class GrassLampStep : uint8_t {
    /// The ground from above, into LampDepth and LampNormals: every chunk of ground that touches the square, its vertices
    /// with their place at GRASS_LAMP_GROUND_PLACE_LOCATION and their normal at GRASS_LAMP_GROUND_NORMAL_LOCATION.
    Ground,
    /// One rectangle of GRASS_LAMP_RECTANGLE_VERTICES vertices (FillGrassLampRectangle) into Lamps.
    Lamps,
};

constexpr uint32_t GRASS_LAMP_GROUND_PLACE_LOCATION = 0;
constexpr uint32_t GRASS_LAMP_GROUND_NORMAL_LOCATION = 1;
constexpr uint32_t GRASS_LAMP_RECTANGLE_VERTICES = 6;
constexpr size_t GRASS_LAMP_RECTANGLE_VERTEX_BYTES = 28;
constexpr size_t GRASS_LAMP_RECTANGLE_BYTES = GRASS_LAMP_RECTANGLE_VERTICES * GRASS_LAMP_RECTANGLE_VERTEX_BYTES;
/// The rectangle: three floats at location 0, two at 1, two at 2.
constexpr uint32_t GRASS_LAMP_RECTANGLE_PLACE_LOCATION = 0;
constexpr uint32_t GRASS_LAMP_RECTANGLE_SQUARE_LOCATION = 1;
constexpr uint32_t GRASS_LAMP_RECTANGLE_TEXEL_LOCATION = 2;
/// Where the second step reads the lists of the lamps, in set 1, for a caller that does not choose another place
/// (ListChoices::grassLampsBinding).
constexpr uint32_t GRASS_LAMPS_BINDING = 3;
constexpr uint32_t GRASS_LAMP_CELLS_BINDING = 4;

struct GrassLampDraw {
    GrassLampStep step = GrassLampStep::Ground;
    ProgramPair programs;
    std::array<GrassPicture, 2> targets = {};
    uint32_t targetCount = 0;
    /// The draw needs the depth buffer.
    bool depth = false;
    /// The pixel program reads the two lists of the lamps (Scene.h), and not where the colours read them: the lamps at
    /// GRASS_LAMPS_BINDING and the cells at GRASS_LAMP_CELLS_BINDING of set 1, or where ListChoices::grassLampsBinding has them.
    bool readsLampLists = false;
    /// How many texels it covers at most: what its cost follows. The second step reads up to LAMPS_IN_A_CELL lamps for
    /// each of them.
    uint64_t texels = 0;
};

/// What the caller has this frame for the picture of the lamps.
struct GrassLampInputs {
    /// The eye of the main view, in ground space: the one Frame::groundToView of the frame given was made from.
    Vector3 eye;
    /// The lists of the lamps by cell are made this frame. Without them no picture: the plants take no lamp.
    bool lampLists = false;
    /// Any number that changes when a lamp, or the way the view is cut in cells, changes. A caller that does not know
    /// gives the number of the frame: the second step is then made each frame.
    uint64_t lampStamp = 0;
    /// Any number that changes when the ground under the square changes: a chunk came or went.
    uint64_t groundStamp = 0;
    /// The pictures hold nothing: they were just made, or lost.
    bool startAgain = false;
};

/// What the pictures of the lamps hold, for the next frame. One of defaults holds nothing.
struct GrassLampKept {
    bool holds = false;
    uint32_t size = 0;
    float side = 0.0f;
    Vector3 centre;
    float deep = 0.0f;
    Matrix groundToView;
    Matrix viewToClip;
    Vector3 origin;
    uint64_t lampStamp = 0;
    uint64_t groundStamp = 0;

    bool operator==(const GrassLampKept& other) const;
};

constexpr uint32_t MAX_GRASS_LAMP_DRAWS = 2;

/// The picture of the lamps of one frame.
struct GrassLampPlan {
    /// False: the plants take no lamp, no picture is read and none need exist.
    bool drawn = false;
    /// The draws to make this frame, in order: both, the second alone, or none when the pictures are still right.
    std::array<GrassLampDraw, MAX_GRASS_LAMP_DRAWS> draws;
    uint32_t drawCount = 0;
    /// The middle of the square in ground space, and in z the height of the plane it is seen from.
    Vector3 centre;
    /// GrassLampInputs::eye.
    Vector3 eye;
    /// The side of the square, how deep under the plane it holds the ground, and its texels a side.
    float side = 0.0f;
    float deep = 0.0f;
    uint32_t size = 0;
    /// What the pictures hold once the draws have run: to be given to the plan of the next frame.
    GrassLampKept kept;
};

/**
 * The draws of the picture of the lamps for a frame.
 *
 * @param before  GrassLampPlan::kept of the frame before; one of defaults for the first frame
 */
GrassLampPlan PlanGrassLamps(const GrassSettings& settings, const SceneFrame& frame, const GrassValues& values, const GrassLampInputs& inputs,
    const GrassLampKept& before);

/// Whether a chunk of ground touches the square of a plan: those are drawn in its first step.
///
/// @param corner  the chunk's corner of greatest x and y, in ground space
bool GrassLampSquareTouches(const GrassLampPlan& plan, const Vector3& corner);

constexpr size_t GRASS_LAMP_GROUND_BYTES = 128;
constexpr size_t GRASS_LAMP_VIEW_BYTES = 160;

/// Vertex stage of the first step, a block for each placement of ground vertices: from a vertex to the view from above,
/// and from there to the square.
///
/// @param toGround  from the space of the vertices to ground space; the identity when they are in it
bool FillGrassLampGround(const GrassLampPlan& plan, const Matrix& toGround, std::span<std::byte> to);

/// Pixel stage of the second step: from the view from above to the view of the frame, and from there to the screen.
bool FillGrassLampView(const SceneFrame& frame, const GrassLampPlan& plan, std::span<std::byte> to);

/// The six vertices of the second step.
bool FillGrassLampRectangle(const GrassLampPlan& plan, std::span<std::byte> to);

/**
 * The records of a draw of the plan.
 *
 * @param block   FillGrassLampGround for the first step, vertex stage; FillGrassLampView for the second, pixel stage
 * @param cells   FillLightCells, read by the second step
 * @param unread  any block
 */
bool FillGrassLampVertexRecord(const GrassLampDraw& draw, uint64_t block, uint64_t unread, std::span<std::byte> to);
bool FillGrassLampPixelRecord(const SceneFrame& frame, const GrassSlots& slots, const GrassLampDraw& draw, uint64_t block, uint64_t cells, uint64_t unread,
    std::span<std::byte> to);

} // namespace ModernPrograms
