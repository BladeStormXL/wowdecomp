#pragma once

// The lit fog of the newer maps: a grid of three dimensions that follows the view, filled by compute programs from the fog
// bodies of the map, and one draw that lays it over the picture. Which pictures it needs, the steps of a frame as data, the
// programs of each step and what they read. Nothing here knows a graphics device: the caller owns the pictures, the
// memory, the order and the waits.
//
// The grid has the width and the height of its settings, whatever the screen, and one slice of depth after the other:
// slice k of n starts at far * (k / n) ^ 3 along the view. A cell first holds, in red, green and blue, the light its fog
// sends to the eye and, in alpha, how thick the fog is there; the last step sums them from the eye outwards, and the grid
// then holds the light that arrives from the eye up to the middle of each slice and, in alpha, how much of what lies behind
// is hidden. That is what its readers take: 0 in all four is no fog.
//
// Where it stands in a frame (the numbers of Passes.h):
//
//     1   depth and normals                the linear depth is read by the draw over the screen
//         the maps of the sun              read by the bodies the shadows cut
//         the lists of the lamps by cell   read by the step of the lamps
//     4b  the steps of the grid            compute; after the three above, before all who read the grid
//     5   colours of the solid things, sky
//     6   the fog over the screen          one draw over the colours, after 5 and before any blended thing
//     7   blended things, liquids, particles: they read the same grid themselves, at their own depth
//
// Two fogs stay side by side: the solid things keep their list of fogs by distance and height (Frame::fogs), in their own
// programs, and this pass adds the lit bodies over them. The blended things read both as well. Nothing here turns the
// list off.

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include "engine/graphics/device/modern-programs/Frame.h"
#include "engine/graphics/device/modern-programs/Layout.h"
#include "engine/graphics/device/modern-programs/Passes.h"
#include "engine/graphics/device/modern-programs/Scene.h"

namespace ModernPrograms {

// ---------------------------------------------------------------------------------------------------------------
// The settings
// ---------------------------------------------------------------------------------------------------------------

/// How the draw over the screen reads the grid between its cells: the four entries of its program.
enum class FogScreenFilter : uint8_t {
    /// One read, straight lines between the cells.
    Linear,
    /// Curves across and up the screen, straight in depth.
    CubicAcross,
    /// Curves on the three axes.
    Cubic,
    /// Curves across and up, and of the fifth order in depth.
    CubicFifth,
};

/// How a frame's grid is mixed with the grid of the frame before: a twentieth of the new one, the rest of the old one read
/// where each cell was in the view before. The three entries of its program differ in what they hold the old one between.
///
/// Plain alone settles, under a still camera, on the very picture a frame without a blend gives; after a jump that is not
/// told (FogInputs::startAgain) it keeps the old view for many frames. Near and NearInDepth cut the old value to what this
/// frame has around the cell: little is left after a jump, and a cell that stands out from its neighbours is softened for
/// good. Near softens and flickers the most; NearInDepth is the middle way, softer than Plain and with a shorter trail.
enum class FogBlend : uint8_t {
    /// No mixing: each frame stands alone, one picture less by two, and the columns are not moved in depth from frame to frame.
    Off,
    /// The old one is held between 0 and 1.
    Plain,
    /// The old one is held between the least and the most of this frame around the cell, across and up.
    Near,
    /// The same, in depth as well.
    NearInDepth,
};

/// The most bodies a frame takes, and the most records of fog without a body.
constexpr uint32_t MAX_FOG_BODIES = 64;
constexpr uint32_t MAX_GLOBAL_FOGS = 36;

/// The sizes FogSettings::gridWidth and gridHeight are held between.
constexpr uint32_t SMALLEST_FOG_GRID = 8;
constexpr uint32_t LARGEST_FOG_GRID = 512;

/**
 * What a player may do without. The defaults are the full picture, and every other value only lessens it.
 *
 * volumeFog, volumeFogLevel and graphicsComputeEffects are names of settings of the game, from memory: the names are a guess,
 * as is what each of them governs. The others are ours.
 */
struct FogSettings {
    /// Off: no picture, no step, no draw, and the readers take the flat picture of zeros (GiveFogGrid).
    bool volumeFog = true;
    /// The slices of the grid: 0 none, which is off as well; 1 to 4: 64, 96, 128, 192. The step that sums the grid has one
    /// program for each of the four and no other.
    uint32_t graphicsComputeEffects = 4;
    /// The bodies of a level above this are left out.
    uint32_t volumeFogLevel = 3;
    /// The cells across and up. Chosen. Never more than the screen has pixels.
    uint32_t gridWidth = 240;
    uint32_t gridHeight = 135;
    /// Chosen: the last of the four is the smoothest.
    FogScreenFilter screenFilter = FogScreenFilter::CubicFifth;
    /// Chosen: NearInDepth has less softening and flicker than Near, and a shorter trail than Plain.
    FogBlend blend = FogBlend::NearInDepth;
    /// A body is given to the cells its box can reach, and left out when it reaches none. Off, every body in reach runs
    /// over the whole grid: the same picture, only to see what the culling is worth.
    bool cullBodies = true;
    /// At most this many bodies a frame, held under MAX_FOG_BODIES: the nearest ones, when there are more.
    uint32_t maxBodies = MAX_FOG_BODIES;
    /// The bodies that ask for it are cut by the shadow of the sun. Off, they are lit all through.
    bool bodyShadows = true;
    /// The lamps light the fog around them.
    bool lamps = true;

    bool operator==(const FogSettings&) const = default;
};

/// Whether the fog is drawn at all with these settings.
bool HasFog(const FogSettings& settings);

/// The slices of the grid: 0 without fog.
uint32_t FogSlices(const FogSettings& settings);

// ---------------------------------------------------------------------------------------------------------------
// The pictures
// ---------------------------------------------------------------------------------------------------------------
//
// Picture::FogGrid is the one all read: the steps of a frame fill it, the last one sums it, and from then on it is read
// until the next frame. With a blend there are two more of the same size, FogGridKeptA and FogGridKeptB: one holds the
// mixed grid of the frame before, not summed, and the other takes that of this frame; they change roles each frame
// (FogKept::last). Both are PictureDescription::kept: they must not be cleared or freed between two frames.
//
// The caller owns the waits. The clear of FogGrid waits for the frame before to have finished reading it, the draw over
// the screen and the blended things included. The step that writes a kept picture waits for the blend of the frame before,
// which read it. Clear and Keep are done by the device: the three pictures must allow being copied from, copied to and
// cleared, beside being written by compute programs and sampled.
//
// The kept pictures and FogKept belong to one view: a second view of the same frame has its own three pictures and its own
// FogKept. After frames that did not run the grid, either give Frame::previousGroundToView of the last frame that did, or
// set FogInputs::startAgain.
//
// Two reads of the step of the fogs without a body go past the edge of the small picture they are given: the device must
// bound such reads (robustImageAccess, which Passes.h asks for already).
//
// All are of three dimensions, four numbers of 16 bits with a point, one level. The device must let a compute program read
// and write them as storage images that are declared without a format, and filter them when they are sampled.

constexpr uint32_t FOG_PICTURES = 3;

/**
 * The pictures of the fog for these settings and this screen, in the order of Picture. Empty with the fog off.
 *
 * @param to  room for FOG_PICTURES of them
 * @return how many were written; 0 as well when there is not enough room or the screen has no size
 */
uint32_t DescribeFogPictures(const FogSettings& settings, uint32_t width, uint32_t height, std::span<PictureDescription> to);

/// The bytes of all the pictures of DescribeFogPictures.
uint64_t FogPictureBytes(const FogSettings& settings, uint32_t width, uint32_t height);

// ---------------------------------------------------------------------------------------------------------------
// What the fog is made from
// ---------------------------------------------------------------------------------------------------------------

/**
 * A body of fog of a map, as its file of fogs gives it: a box, or a ball pressed into its box, with fog inside. The
 * defaults of the second half are those of a body whose file has no second part.
 *
 * Which number of the file feeds which number of the programs was measured on pictures of one map. Those marked "a guess"
 * below fitted no better than another reading, or were never seen to change a picture.
 *
 * What is given to the programs is held in bounds (FillFogBody): a colour between 0 and 1024 (the files go up to 255), the
 * density times its scale under 10 by unit of length, the share in the shadow between 0 and 1, the lobe of the sun
 * between 0 and 0.99, its strength between 0 and 16, the two powers between 1/64 and 64. Past them one body alone could
 * put into a cell what is no number, which the sum would carry down its whole column. Many bodies at these bounds in the
 * same cell could still pass what 16 bits hold: that is not ruled out.
 */
struct FogBody {
    /// The middle, in ground space, so minus Frame::origin.
    Vector3 place;
    /// How it is turned: x, y, z, w of a quaternion.
    std::array<float, 4> turn = { 0.0f, 0.0f, 0.0f, 1.0f };
    /// Its whole sizes along its own axes, in the units of ground space.
    Vector3 size = { 1.0f, 1.0f, 1.0f };
    /// The colour of the fog where the sun reaches it, and in the shadow.
    Vector3 colour = { 1.0f, 1.0f, 1.0f };
    Vector3 shadeColour = { 1.0f, 1.0f, 1.0f };
    /// How thick it is, as the file says it: FogValues::densityScale brings it to a unit of length.
    float density = 0.0f;
    /// The share of the density that stays in the shadow. A weak guess: one body alone set it.
    float shadeDensity = 1.0f;
    /// 0x10: a ball in its box, cut by the shadow of the sun. Without it: a box, lit all through.
    uint32_t flags = 0;
    uint32_t level = 0;
    /// What the sun adds toward itself: its colour, how narrow (0 the same on all sides, toward 1 a narrow cone), how strong.
    /// All three are a guess: which numbers of the file they are, and the row of the block the colour goes to.
    Vector3 sunColour = { 1.0f, 1.0f, 1.0f };
    float sunLobe = 0.0f;
    float sunStrength = 0.0f;
    /// The soft edge: over which share of half the longest side the fog comes in from the edge (a guess), and the power of
    /// that curve: over 1 the fog is thin for a long way in, under 1 the edge is a wall. ReadFogBody takes the power from the
    /// shape of the body, FOG_BALL_EDGE_POWER or FOG_BOX_EDGE_POWER, and not from the file.
    float edgeShare = 1.0e-6f;
    float edgePower = 1.0f;
    /// The fade toward the top: between these two heights, 0 at the bottom and 1 at the top, and its power. A guess.
    float topFrom = 2.0f;
    float topTo = 3.0f;
    float topPower = 1.0f;
    /// The fade near the eye: where it ends, over which length, and what stays at the eye.
    float nearDistance = 0.0f;
    float nearLength = 1.0f;
    float nearFloor = 1.0f;
    /// The change far away: where it is whole, over which length, and what multiplies the fog there.
    float farDistance = 0.0f;
    float farLength = 1.0f;
    float farFactor = 1.0f;
    /// For the moving noise, read with FogInputs::noise alone: two reads that drift, each by so much a unit of time along
    /// the axes of the world, over a picture that repeats every 100 units times the scale; and how hard the noise cuts,
    /// 1 as it is to 2 a step. All four are a guess: no picture of noise was ever seen to tell.
    Vector3 noiseDrift = { 1.0f, 1.0f, 1.0f };
    Vector3 noiseSecondDrift = { 1.0f, 1.0f, 1.0f };
    float noiseScale = 1.0f;
    float noiseContrast = 1.0f;
};

constexpr uint32_t FOG_BODY_CUT_BY_SHADOW = 0x10;

/// FogBody::edgePower of a ball and of a box, told apart by FOG_BODY_CUT_BY_SHADOW. Both are measured on pictures of one map,
/// together with FogValues::densityScale, and are not read from the file: one changed without the others is wrong. They held on
/// two views that were left out of the measure: six balls gave 0.95 to 1.55, three boxes 2.25 to 2.5.
///
/// The file has a number right behind the share of the edge, 0.3 to 12, which looks like this power and is not: neither that
/// number, nor one over it, nor a curve that grows with it fits those pictures, and balls of 0.3 and of 12 ask for the same.
/// What it means is not known. All the boxes measured had 5 there, so whether a box of another number has another power is not known.
constexpr float FOG_BALL_EDGE_POWER = 1.1f;
constexpr float FOG_BOX_EDGE_POWER = 2.5f;

constexpr size_t FOG_FILE_BODY_BYTES = 104;
constexpr size_t FOG_FILE_MORE_BYTES = 96;
constexpr size_t FOG_FILE_SECOND_BYTES = 176;

/**
 * A body from the three parts a file of fogs has for it, matched by the caller on the number each part carries: one record
 * of the first chunk, and the content of its two chunks of more, either of which may be missing (empty).
 *
 * @param origin  Frame::origin: the file holds world places
 * @return false, with a body of defaults, when a part given is too short
 */
bool ReadFogBody(std::span<const std::byte> first, std::span<const std::byte> more, std::span<const std::byte> second, const Vector3& origin, FogBody& body);

/// The number that joins the parts of a body, in each part. False when the part is too short.
bool FogBodyNumber(std::span<const std::byte> first, uint32_t& number);
bool FogMoreNumber(std::span<const std::byte> more, uint32_t& number);
bool FogSecondNumber(std::span<const std::byte> second, uint32_t& number);

constexpr uint32_t GLOBAL_FOG_ROWS = 9;

/**
 * A fog without a body, which fills the view by distance and height: nine rows of four numbers, given to the programs as
 * they are. Nothing is known to hold them in a file: they are an input, none by default.
 *
 * What the plainest of its programs reads of them, the rest being read by the others alone and not known:
 *
 *     row 0   x, as a whole number, switches: 0x20 the heights of row 2 count at all, 0x40 the low one, 0x80 the high one
 *             y the distance from the eye at which it starts; z how thick it is by unit of length
 *             w where its colour by the angle to the sun is read down a picture, 0 to 1 (FogSlots::sunRamp)
 *     row 1   x, y, z its colour; w multiplies what that picture gives
 *     row 2   x, y: under the world height y it thins out at the rate x; z, w: over the height w at the rate z
 *     row 5   x, y, z the colour that picture is multiplied by, and added
 *     row 8   x, y: it thickens with the distance, by y times (the distance over the far end) to the power x
 */
struct GlobalFog {
    std::array<std::array<float, 4>, GLOBAL_FOG_ROWS> rows = {};
};

/// What is chosen or measured and is no setting.
struct FogValues {
    /// The distance of the last slice. Chosen. It is also SceneFrame::fogGridFar.
    float farEnd = 1000.0f;
    /// What brings FogBody::density to a unit of length. Measured on pictures of one map, 0.07 to 0.08, for the powers
    /// FOG_BALL_EDGE_POWER and FOG_BOX_EDGE_POWER alone.
    float densityScale = 0.07f;
    /// How the lamps light the fog: 0 the same on all sides, toward 1 only toward the eye; and how strongly. Chosen.
    float lampLobe = 0.0f;
    float lampStrength = 1.0f;
};

/// What moves from frame to frame.
struct FogMoment {
    /// For the moving noise, in the unit the drifts are counted by, taken as seconds: from any start the caller likes, the
    /// start of the session or of the map. It never needs to wrap: each drift is brought back to one repeat of the noise
    /// in doubles, so nothing jumps however long it runs.
    double time = 0.0;
    /// The number of the frame. With a blend it moves every column of the grid by another part of a slice each frame,
    /// which the blend then evens out; without a blend it is not read, so that the picture stands still.
    uint32_t frameNumber = 0;
};

/// What the caller has this frame.
struct FogInputs {
    std::span<const FogBody> bodies;
    std::span<const GlobalFog> globalFogs;
    /// SunShadows::count of the frame: without a map no body is cut by the shadow.
    uint32_t sunMaps = 0;
    /// The lists of the lamps by cell are made, and the lamps that light the fog are written by FillFogLamp.
    bool lamps = false;
    /// A picture of noise is at FogSlots::noise. Without one the bodies are even inside.
    bool noise = false;
    /// The view is not the one of the frame before moved a little: after a jump, a cut of the camera or a new map.
    bool startAgain = false;
};

/**
 * What the kept pictures hold, for the next frame: the caller keeps the one of the plan it ran and gives it back. One made
 * of defaults holds nothing.
 */
struct FogKept {
    /// False: nothing is kept, the next frame starts again.
    bool holds = false;
    /// Which of the two kept pictures holds the grid of that frame: 0 FogGridKeptA, 1 FogGridKeptB.
    uint32_t last = 0;
    /// What it was made with. A frame with any other starts again by itself.
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t slices = 0;
    uint32_t screenWidth = 0;
    uint32_t screenHeight = 0;
    float farEnd = 0.0f;
    PassView view;

    bool operator==(const FogKept& other) const;
};

// ---------------------------------------------------------------------------------------------------------------
// The steps of a frame
// ---------------------------------------------------------------------------------------------------------------
//
// Each step reads what the ones before wrote, and all the bodies add to the same cells: each ends before the next starts.
// The first step starts after the maps of the sun and the lists of the lamps are whole; the draw over the screen and every
// reader of the grid come after the last.

enum class FogStep : uint8_t {
    /// Picture::FogGrid is set to 0 in all four. No program.
    Clear,
    /// The fogs without a body add theirs.
    Global,
    /// One body adds its fog to the cells it reaches.
    Body,
    /// The lamps light the fog the cells hold by now.
    Lamps,
    /// This frame's grid and the kept one of the frame before, into the other kept one.
    Blend,
    /// A copy of the whole picture, by the device, no program: FogGridStep::from into FogGridStep::written. After a blend it
    /// brings the mixed grid back to be summed; in a frame that starts again it keeps this frame's grid in the blend's place.
    Keep,
    /// The grid is summed from the eye outwards, in place.
    Sum,
};

/// What a step reads beside its blocks, as bits.
constexpr uint32_t FOG_READS_DITHER = 1u << 0;
constexpr uint32_t FOG_READS_NOISE = 1u << 1;
constexpr uint32_t FOG_READS_SUN_MAPS = 1u << 2;
constexpr uint32_t FOG_READS_LAMP_LISTS = 1u << 3;
constexpr uint32_t FOG_READS_GRID = 1u << 4;
constexpr uint32_t FOG_READS_KEPT = 1u << 5;
constexpr uint32_t FOG_READS_SUN_RAMP = 1u << 6;

/// The blocks a step reads, as bits: those of FogBlocks.
constexpr uint32_t FOG_BLOCK_GRID = 1u << 0;
constexpr uint32_t FOG_BLOCK_BODY = 1u << 1;
constexpr uint32_t FOG_BLOCK_SUN_SHADOWS = 1u << 2;
constexpr uint32_t FOG_BLOCK_LIGHT_CELLS = 1u << 3;

/// Where a compute program finds the picture it writes: this binding of the set of what programs write (Layout.h), as a
/// storage image of three dimensions without a format. The steps that are summed or added to read it there as well.
constexpr uint32_t FOG_WRITTEN_BINDING = 0;

struct FogGridStep {
    FogStep step = FogStep::Clear;
    /// A compute program, with its record (FillFogStepRecord). None for Clear and Keep.
    ProgramName program;
    /// The picture at FOG_WRITTEN_BINDING; for Clear the one set to 0, for Keep the one copied to.
    Picture written = Picture::FogGrid;
    /// It is read there as well as written.
    bool inPlace = false;
    /// Blend: the kept picture it reads through its record. Keep: the picture copied from.
    Picture from = Picture::FogGrid;
    /// How many groups the program is run over, along the three axes of the grid.
    std::array<uint32_t, 3> groups = {};
    /// FOG_READS_ and FOG_BLOCK_ bits.
    uint32_t reads = 0;
    uint32_t blocks = 0;
    /// Body: which of FogPlan::bodies.
    uint32_t body = 0;
};

/// A body the frame takes.
struct FogPlannedBody {
    /// Its place in FogInputs::bodies.
    uint32_t index = 0;
    /// The entry of the program of the bodies: 1 with noise, 2 cut by the shadow, 4 a ball.
    uint32_t entry = 0;
    /// The cells it is run over: the first, and how many, along the three axes.
    std::array<uint32_t, 3> firstCell = {};
    std::array<uint32_t, 3> cells = {};
};

constexpr uint32_t MAX_FOG_STEPS = MAX_FOG_BODIES + 6;

/// The fog of one frame.
struct FogPlan {
    /// False: the fog is off. No step, no draw over the screen, and the readers take the flat picture of zeros.
    bool drawn = false;
    /// The grid.
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t slices = 0;
    float farEnd = 0.0f;
    std::array<FogGridStep, MAX_FOG_STEPS> steps;
    uint32_t stepCount = 0;
    std::array<FogPlannedBody, MAX_FOG_BODIES> bodies;
    uint32_t bodyCount = 0;
    uint32_t globalFogs = 0;
    /// This frame is mixed with the one before.
    bool blends = false;
    /// The settings ask for a blend and this frame has none: nothing was kept, the caller asked to start again, the size, the
    /// slices, the far end or the width of the view changed, or the view before is no view.
    bool startsAgain = false;
    /// The columns are moved in depth by the number of the frame.
    bool moved = false;
    /// What the kept pictures hold once the steps have run: to be given to the plan of the next frame.
    FogKept kept;
};

/**
 * The steps of the grid for a frame. Frame::groundToView and previousGroundToView give the view of this frame and of the one
 * before, both from the ground space of this frame.
 *
 * With numbers that are no numbers in the view, or a far end that is not above 0, the grid is only cleared: no fog, and
 * nothing is kept. A body with such numbers, without a size or without fog, is left out.
 *
 * @param before  FogPlan::kept of the frame before; one of defaults for the first frame
 */
FogPlan PlanFog(const FogSettings& settings, const SceneFrame& frame, const PassView& view, const FogValues& values, const FogInputs& inputs,
    const FogKept& before);

// ---------------------------------------------------------------------------------------------------------------
// The filling
// ---------------------------------------------------------------------------------------------------------------
//
// As every filling of this library: a block is built apart and copied over once, the memory given is never read, and
// false is returned, with nothing written, when it is too small.

constexpr size_t FOG_GRID_BYTES = 5568;
constexpr size_t FOG_BODY_BYTES = 432;
constexpr size_t FOG_SCREEN_BYTES = 144;

/// A block for the frame, read by every step: the view, the view before, the grid, and the fogs without a body.
bool FillFogGrid(const SceneFrame& frame, const PassView& view, const FogPlan& plan, const FogValues& values, const FogMoment& moment,
    std::span<const GlobalFog> globalFogs, std::span<std::byte> to);

/// A block for each body of the plan.
///
/// @param planned  one of FogPlan::bodies
/// @param body     the body it names in FogInputs::bodies
bool FillFogBody(const SceneFrame& frame, const FogPlannedBody& planned, const FogBody& body, const FogValues& values, const FogMoment& moment,
    std::span<std::byte> to);

/// Pixel stage, a block for the draw over the screen.
bool FillFogScreen(const FogPlan& plan, std::span<std::byte> to);

/**
 * Where the caller has put the pictures of the fog, and what it reads beside them: slots in the two shared arrays.
 */
struct FogSlots {
    /// The three pictures, each of three dimensions.
    uint32_t grid = 0;
    uint32_t keptA = 0;
    uint32_t keptB = 0;
    /// What moves each column in depth by a part of a slice: a picture of 128 by 128 that repeats, red alone read, at whole
    /// texels. One flat value will do, the columns then all move alike. Its sampler takes the nearest texel.
    uint32_t dither = 0;
    uint32_t ditherSampler = 0;
    /// With FogInputs::noise: a picture of three dimensions that repeats on its three axes, red alone read, and a sampler
    /// that repeats and filters.
    uint32_t noise = 0;
    uint32_t noiseSampler = 0;
    /// With fogs without a body: their colour by the angle to the sun, across, one line a fog. The flat black picture
    /// leaves them their own colour.
    uint32_t sunRamp = 0;
};

/// Where the caller has put the blocks: addresses the graphics card reads, multiples of 16.
struct FogBlocks {
    uint64_t grid = 0;
    /// That of the step's body.
    uint64_t body = 0;
    /// The block of FillSunShadows, or that of the mask, which starts with it.
    uint64_t sunShadows = 0;
    /// The block of FillLightCells.
    uint64_t lightCells = 0;
    uint64_t unread = 0;
};

/**
 * The record of a step that has a program, RECORD_BYTES long. The step of the lamps reads the two lists of the lamps at
 * the bindings of the set of the records where the colours read them (LightCells, Scene.h).
 *
 * @return false as well for a step without a program
 */
bool FillFogStepRecord(const SceneFrame& frame, const FogSlots& slots, const FogBlocks& blocks, const FogGridStep& step, std::span<std::byte> to);

/// A lamp of the list of lamps as FillLamp writes it, LAMP_BYTES, marked as one that lights the fog: the step of the lamps
/// takes only those, and never a cone. The colours of the things were not seen to read the mark.
bool FillFogLamp(const SceneFrame& frame, const Lamp& lamp, std::span<std::byte> to);

// ---------------------------------------------------------------------------------------------------------------
// The fog over the screen
// ---------------------------------------------------------------------------------------------------------------
//
// One draw of three vertices without a stream over the colours, after all solid things and the sky and before any blended
// one; no depth, no face culled, clip space with y up as the other passes over the screen. It reads the linear depth of the
// prepass (SceneFrame::viewDepth, nearest texel) and the grid, and gives the light of the grid and its alpha: the colours
// are blended with one for what the draw gives and one minus its alpha for what is there.
//
// Past the far end the last slice serves: the sky, where the linear depth is the neutral value, takes it too.

/// The two programs of the draw over the screen.
ProgramPair FogScreenPrograms(const FogSettings& settings);

/// The records of the draw, RECORD_BYTES each. The vertex stage reads nothing.
///
/// @param screen  the address of the block of FillFogScreen, a multiple of 16
bool FillFogScreenPixelRecord(const SceneFrame& frame, const FogSlots& slots, uint64_t screen, uint64_t unread, std::span<std::byte> to);
bool FillFogScreenVertexRecord(uint64_t unread, std::span<std::byte> to);

// ---------------------------------------------------------------------------------------------------------------
// Who else reads the grid
// ---------------------------------------------------------------------------------------------------------------
//
// The blended batches of buildings and models, those that write no depth, liquids and particles are drawn after the draw
// over the screen and read Picture::FogGrid themselves at their own depth, through Frame::fogGrid and
// SceneFrame::fogGridFar: the qualities BuildingQuality::fogGrid and ModelQuality::fogGrid switch it. The solid and the cut
// out ones never read it. All keep their list of fogs.

/// Gives the frame the grid its blended things read: the picture of the plan and its far end, or with the fog off the flat
/// picture of zeros, SceneFrame::blackVolume.
void GiveFogGrid(const FogPlan& plan, const FogSlots& slots, const FogValues& values, SceneFrame& frame);

} // namespace ModernPrograms
