#pragma once

// The passes over the screen that the programs of the ground, the buildings and the models read: depth and normals, the
// occlusion of the corners, the mask of the sun's shadow, the picture of the local lights. Which pictures they need, which
// programs draw them, and what these programs read. Nothing here knows a graphics device: the caller owns the pictures,
// the memory, the order and the waits.
//
// The order of a frame, each step after what it reads:
//
//     1  depth and normals (the prepass)   ground, buildings, models: opaque and cut out batches
//     2  occlusion                         reads 1
//     3  mask                              reads 1, 2 and the maps of the sun
//     4  light image                       reads 1
//     5  colours                           read 3 and 4, and the depth buffer of 1
//
// 2 and 4 do not depend on each other. All of them are drawn at one sample a pixel.
//
// Every pass over the screen (2, 3, 4) is drawn with clip space as Direct3D has it, y up: on a device where y goes down,
// through a viewport of negative height. Their programs fix where a pixel reads the pictures, so this is no choice.

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include "engine/graphics/device/modern-programs/Frame.h"
#include "engine/graphics/device/modern-programs/Layout.h"
#include "engine/graphics/device/modern-programs/Scene.h"

namespace ModernPrograms {

// ---------------------------------------------------------------------------------------------------------------
// The settings
// ---------------------------------------------------------------------------------------------------------------

/// The format of the picture of the local lights.
enum class LightImageFormat : uint8_t {
    /// Four numbers of 16 bits, with a point: 8 bytes a pixel.
    Float16,
    /// Red and green of 11 bits, blue of 10, no alpha, never under 0: 4 bytes a pixel. The same picture within 1 of 255.
    Packed,
};

/**
 * What a player may do without. The defaults are the full picture. A pass that is off is not drawn and has no picture: the
 * flat picture of its neutral value stands for it (PictureDescription::neutral), so the programs of the colours stay as
 * they are, or the caller chooses those that do not read it (the qualities of Ground.h, Building.h and Model.h).
 *
 * The names of ssao, shadowTextureSize, shadowSoft and shadowBlendCascades are those of the newer client's settings, from
 * memory: a guess. The others are ours.
 */
struct PassSettings {
    /// The occlusion of the corners. 0: none. 1 to 3: more points read around each pixel, 4: as 3, with more of them where
    /// the picture changes most. Which number of the setting takes which of the four programs is a guess.
    uint32_t ssao = 4;
    /// How many times the occlusion is smoothed, 0 to 2. Level 4 smooths once at least. Ours.
    uint32_t ssaoBlur = 2;
    /// How many maps of the sun the mask reads, 0 to MAX_SHADOW_MAPS. 0: no shadow of the sun, and no map is read. The
    /// newer client's shadow settings give the number and the size of the maps; nothing here makes them.
    uint32_t shadowMaps = MAX_SHADOW_MAPS;
    /// How many texels a map is wide and high, held between SMALLEST_SHADOW_MAP and LARGEST_SHADOW_MAP (SunMaps.h).
    /// 4096 is sharper than 2048, and costs four times the memory and the texels. The points the readers take around a place
    /// are counted in texels: they lie closer in the world then. With shadowSoft the near maps are made larger for the edge of
    /// a shadow to keep its width (SunMapValues::softEdge), so that 4096 is sharper in the far maps alone.
    uint32_t shadowTextureSize = 2048;
    /// The mask reads 32 points of a map around each place, spread wider in the near maps, where it reads 5 without.
    /// The batches that read the maps themselves always read 5.
    bool shadowSoft = true;
    /// Where two maps meet, the mask mixes them over the last twentieth of the nearer one.
    bool shadowBlendCascades = true;
    /// The maps hold depths of 16 bits, half the bytes of the 32 they hold without. Ours.
    bool shadowDepth16 = false;
    /// The picture of the local lights.
    bool localLights = true;
    LightImageFormat lightFormat = LightImageFormat::Float16;
    /// Which kinds are in the prepass. Ours, to measure what each costs on a small card. A kind that is left out writes
    /// its depth with its colours, and the passes do not know it: see "A kind left out" below.
    bool prepassGround = true;
    bool prepassBuildings = true;
    bool prepassModels = true;
    /// The prepass writes how far each pixel moved. Nothing reads it yet, and nothing here fills what its programs read:
    /// they are only named (NameMotionPrograms). Leave it off.
    bool motion = false;
    /// Something drawn after the passes reads the linear depth: the soft edges of blended models, water, a fog over the
    /// screen. It asks for the prepass by itself. Without it, and with nothing else that asks for the prepass, those readers
    /// get the flat picture of NEUTRAL_DEPTH, the far end everywhere: no edge is softened, water is as deep at its shore
    /// as anywhere, and such a fog takes every pixel for the farthest: the caller draws them without, or not at all.
    ///
    /// The programs of the prepass always write both targets, so the normals are made with the linear depth even when
    /// only this asks for it: 4 bytes a pixel that nothing reads then.
    bool depthReadLater = true;

    bool operator==(const PassSettings&) const = default;
};

/// The occlusion works on pictures of half the screen with four levels, which no device makes of a screen whose larger
/// side is under this. On such a screen the occlusion is off whatever PassSettings::ssao says, everywhere alike: none of
/// its pictures is described, its plan is empty, FillOcclusion refuses, the mask does not read it, and it asks neither
/// for the prepass nor for the mask.
constexpr uint32_t SMALLEST_OCCLUSION_SIDE = 15;

/// Whether anything reads the prepass on a screen of this size: without occlusion, shadow, local lights and a later
/// reader of the depth there is none, and no picture at all.
bool NeedsPrepass(const PassSettings& settings, uint32_t width, uint32_t height);

/// Whether the mask is drawn on a screen of this size: it carries the occlusion and the shadow of the sun.
bool NeedsShadowMask(const PassSettings& settings, uint32_t width, uint32_t height);

// ---------------------------------------------------------------------------------------------------------------
// The pictures
// ---------------------------------------------------------------------------------------------------------------

enum class Picture : uint8_t {
    /// Red: the distance along the view, in the units of view space, above 0.
    LinearDepth,
    /// Red, green, blue: the normal in view space (x right, y up, z forward), times 0.5 plus 0.5. Alpha: how much of the
    /// light of outside the pixel takes, 1 outside, 0 in a room.
    Normals,
    /// With PassSettings::motion only.
    Motion,
    /// The linear depth, one pixel in four each. They have OCCLUSION_DEPTH_LEVELS levels.
    HalfDepth0,
    HalfDepth1,
    HalfDepth2,
    HalfDepth3,
    /// Where the occlusion of one of the four is made, then smoothed.
    OcclusionWorkA,
    OcclusionWorkB,
    /// The four, a layer each. Red: the occlusion, green: the edges around the pixel.
    OcclusionLayers,
    /// Level 4 alone: where the occlusion changes most.
    OcclusionImportanceA,
    OcclusionImportanceB,
    /// Red: 1 where nothing is in the way.
    Occlusion,
    /// Red: how much of the sun arrives. Green: the occlusion, or 1. Blue: the share of outside. Alpha: 1.
    ShadowMask,
    /// The sum of the local lights, in linear light: above 1 at places.
    LightImage,
    /// The grid of lit fog and the two that are kept from frame to frame for its blend: of three dimensions and of a size of
    /// their own. They are not among those of DescribePictures: ScreenFog.h describes them.
    FogGrid,
    FogGridKeptA,
    FogGridKeptB,
};

/// Those of DescribePictures: all but the pictures of the fog.
constexpr uint32_t PICTURES = 15;
constexpr uint32_t OCCLUSION_LAYERS = 4;
constexpr uint32_t OCCLUSION_DEPTH_LEVELS = 4;

enum class PictureFormat : uint8_t {
    /// One number of 32 bits with a point.
    R32Float,
    /// One, and two, of 16 bits with a point.
    R16Float,
    RG16Float,
    /// One, two and four numbers of 8 bits, 0 to 1.
    R8,
    RG8,
    RGBA8,
    RGBA16Float,
    /// Red and green of 11 bits, blue of 10, with a point.
    B10G11R11Float,
};

/// The bytes of a pixel.
uint32_t PictureFormatBytes(PictureFormat format);

/// The size of a picture, from that of the screen: the whole, half of it rounded up, and half of that rounded up.
enum class PictureScale : uint8_t {
    Screen,
    Half,
    Quarter,
    /// A size of its own, which its settings give.
    Own,
};

/// A step of the frame, as a bit: who writes a picture, who reads it.
constexpr uint32_t PASS_PREPASS = 1u << 0;
constexpr uint32_t PASS_OCCLUSION = 1u << 1;
constexpr uint32_t PASS_SHADOW_MASK = 1u << 2;
constexpr uint32_t PASS_LIGHT_IMAGE = 1u << 3;
/// The colours of the opaque and cut out batches.
constexpr uint32_t PASS_COLOURS = 1u << 4;
/// What comes later in the frame and is not written here: the fog over the screen, the soft edges of blended models, water.
constexpr uint32_t PASS_LATER = 1u << 5;
/// The compute steps that fill the grid of lit fog, the draw that lays it over the screen, and the blended things, the
/// liquids and the particles, which read it themselves (ScreenFog.h).
constexpr uint32_t PASS_FOG_GRID = 1u << 6;
constexpr uint32_t PASS_FOG_SCREEN = 1u << 7;
constexpr uint32_t PASS_BLENDED = 1u << 8;

/**
 * A picture the passes need. Those of DescribePictures are never kept from the frame before: each is written whole in its
 * frame before it is read. Those with PictureDescription::kept are.
 */
struct PictureDescription {
    Picture picture = Picture::LinearDepth;
    /// For a log.
    std::string_view name;
    PictureFormat format = PictureFormat::R32Float;
    PictureScale scale = PictureScale::Screen;
    uint32_t width = 0;
    uint32_t height = 0;
    /// Each level is half the one before, rounded down, 1 at least.
    uint32_t levels = 1;
    uint32_t layers = 1;
    /// Above 1: a picture of three dimensions, this many slices deep.
    uint32_t depth = 1;
    /// It holds what the next frame reads: never cleared or freed between two frames. What it holds when nothing was kept
    /// does not matter, the frame that starts again does not read it.
    bool kept = false;
    /// PASS_ bits.
    uint32_t writer = 0;
    uint32_t readers = 0;
    /// What the picture holds where nothing was drawn, and what a flat picture of 1 by 1 holds to stand for it when its pass
    /// is off. The prepass clears its targets to this. Not for the pictures that only the occlusion reads: without that pass
    /// nothing reads them.
    std::array<float, 4> neutral = {};
    bool hasNeutral = false;
    /// All its levels, layers and slices.
    uint64_t bytes = 0;
};

/// The neutral values: farther than anything, for the depth; toward the eye and in a room, for the normals; nothing in the
/// way and outside, for the occlusion and the mask; no light.
constexpr float NEUTRAL_DEPTH = 6000.0f;

/// What describes a picture whatever the settings and the screen: its name, format, scale, writer, readers and neutral value.
/// For a picture of the fog: only its number, no name and no size (DescribeFogPictures has them).
PictureDescription DescribePicture(Picture picture, const PassSettings& settings);

/**
 * The pictures to make for these settings and this size of the screen, in the order of Picture. The caller makes them
 * when a setting or the size changes, and frees those that are no longer in the list. With everything off the list is
 * empty: no picture, no pass.
 *
 * The size is that of the picture the colours are drawn in, after any scale the caller has for it.
 *
 * @param to  room for PICTURES of them
 * @return how many were written; 0 as well when there is not enough room or the screen has no size
 */
uint32_t DescribePictures(const PassSettings& settings, uint32_t width, uint32_t height, std::span<PictureDescription> to);

/// The bytes of all the pictures of DescribePictures.
uint64_t PictureBytes(const PassSettings& settings, uint32_t width, uint32_t height);

/// The size of a picture of a scale, for a screen.
uint32_t ScaledSize(uint32_t screen, PictureScale scale);

// ---------------------------------------------------------------------------------------------------------------
// Depth and normals
// ---------------------------------------------------------------------------------------------------------------
//
// The programs come from the choices of the three kinds, asked with their prepass:
//
//     ground                        GroundKind::prepass (Ground.h); the vertices at other locations than for the colours
//     buildings, opaque, cut out    BuildingKind::prepass (Building.h)
//     models, opaque, cut out       ModelKind::prepass (Model.h), still or with bones as for their colours
//
// They read nothing but what the colours of the same batch read: the two records of its colour draw serve as they are,
// vertex and pixel, with the same blocks. A cut out batch takes the pixel container of its colours, chosen with the same
// quality: only its kind with prepass set names the right one.
//
// Targets: the depth buffer, cleared to its far end and written; Picture::LinearDepth at 0 and Picture::Normals at 1, both
// cleared to their neutral value; no blending. Faces are culled as for the colours. Nothing reads green, blue and alpha of
// the linear depth.
//
// What is drawn: the opaque and the cut out batches that write depth, of the kinds PassSettings switches on. Never a blended
// one. A cut out batch is cut once a pixel, where its alpha is under 128 / 255.
//
// The colours after it. A batch that was in the prepass may be drawn with the depth test "equal" and without writing
// depth: the programs of both passes compute the place of a vertex with the same operations in the same order, and the
// translation keeps them so. It may as well be drawn with "less or equal": the picture is the same, the equal test only
// saves the pixels that are hidden. A batch that was not in the prepass (its kind is off, its choice refused the prepass,
// or it is drawn by other programs without a depth draw) tests "less or equal" and writes its depth. With multisampling
// the colours have a depth buffer of their own and all of them do so.
//
// A kind left out, and any opaque batch that writes no depth before the passes: the three pictures made from the prepass
// do not know it. Where it is the nearest thing, the occlusion, the mask and the light image hold what is behind it, or
// their neutral values in front of the sky. Its own colours then read the shadow and the lamps of what it hides, and it
// throws no occlusion on its neighbours. For buildings and models this is right only if their colours are chosen with
// LightSource::Cells, which read no mask and no light image. The ground has no such programs: leaving it out is right only
// with occlusion, shadow and local lights all off, and then there is no prepass at all.
//
// What a batch of other programs must write to be known by the passes, in a depth draw of its own into the same three
// targets, before the occlusion:
//
//     target 0, red     the distance of the pixel along the view, in the units of view space: the z of its place in view
//                       space, not the value of the depth buffer
//     target 1, rgb     its normal in view space, of length 1, times 0.5 plus 0.5; toward the eye, (0.5, 0.5, 0), for
//                       vertices without one
//     target 1, alpha   the share of the light of outside: 1 outside, 0 in a room
//
// With the linear depth alone and a flat normal, lamps light every face as if it looked at the eye and the occlusion
// darkens flat ground: the real normal is needed wherever the batch reads the mask or the light image.

/// The locations of the vertices of the ground in the prepass: the place and the normal as for the colours, then the two
/// numbers the colours have at location 3. The colour of the vertices is not read.
constexpr uint32_t GROUND_PREPASS_PLACE_LOCATION = 0;
constexpr uint32_t GROUND_PREPASS_NORMAL_LOCATION = 1;
constexpr uint32_t GROUND_PREPASS_FAR_HEIGHT_LOCATION = 2;

/// Where the prepass writes.
constexpr uint32_t PREPASS_DEPTH_TARGET = 0;
constexpr uint32_t PREPASS_NORMALS_TARGET = 1;
constexpr uint32_t PREPASS_MOTION_TARGET = 2;

/**
 * The programs that write motion as well, for a pair of the prepass: by name only. They read the view and the places of
 * the frame before from blocks that nothing here fills yet.
 *
 * @return false for a pair that has none known: those of the cut out batches, which come from the containers of the colours
 */
bool NameMotionPrograms(const ProgramPair& prepass, ProgramPair& motion);

// ---------------------------------------------------------------------------------------------------------------
// What all passes over the screen share
// ---------------------------------------------------------------------------------------------------------------

/// How wide the view is: the tangent of half its angle, across and up. A place in view space at the right edge of the
/// picture has x = z times the first, at the top edge y = z times the second.
struct PassView {
    float tangentAcross = 1.0f;
    float tangentUp = 1.0f;
};

/// The tangents of a matrix from view space to the screen that is not skewed. The caller who made the matrix from the
/// angle has them without the rounding of this.
PassView ViewOf(const Matrix& viewToClip);

/**
 * Where the caller has put the pictures of the passes, and one sampler: slots in the shared arrays. The others come from
 * the frame: SceneFrame::viewDepth is Picture::LinearDepth, Frame::shadowMask and light0 are the mask and the light image,
 * SceneFrame::nearestSampler takes the nearest texel and clamps, Frame::clampSampler filters and clamps.
 *
 * A slot of a picture that the settings do not ask for is never read.
 */
struct PassSlots {
    uint32_t normals = 0;
    /// Picture::Occlusion, or the white picture with PassSettings::ssao at 0.
    uint32_t occlusion = 0;
    /// The four half depths with all their levels.
    std::array<uint32_t, OCCLUSION_LAYERS> halfDepth = {};
    /// Each of their levels but the last, alone: a level is read while the next one is written.
    std::array<std::array<uint32_t, OCCLUSION_DEPTH_LEVELS - 1>, OCCLUSION_LAYERS> halfDepthLevel = {};
    uint32_t workA = 0;
    uint32_t workB = 0;
    /// The four layers as one picture of layers.
    uint32_t layers = 0;
    uint32_t importanceA = 0;
    uint32_t importanceB = 0;
    /// A sampler that takes the nearest texel and mirrors.
    uint32_t mirrorSampler = 0;
};

// ---------------------------------------------------------------------------------------------------------------
// Occlusion
// ---------------------------------------------------------------------------------------------------------------
//
// The programs are those of ASSAO, Intel's adaptive screen space ambient occlusion (MIT, the notice is in Passes.cpp): the
// picture is cut in four, one pixel in four each, the occlusion of each quarter is made at half the size, smoothed, and
// the four are put together.
//
// Every draw is three vertices without a stream, numbers 0 to 2, which cover the target; no depth, no blending, and no
// face is culled.
//
// The programs that make a layer read the normals with whole pixel numbers and no bound: at an odd size one line and one
// column past the last, and at level 4 two pixels past each side. What they get there is undefined unless the device was
// made with robustImageAccess, which bounds these reads: the device must have it on, as it must have
// fragmentStoresAndAtomics for level 4.

/// The numbers of the occlusion.
struct OcclusionValues {
    /// From the tables of the map: how far around a pixel is looked at, in the units of view space, what multiplies the
    /// result, its power, and the most it may darken.
    float radius = 1.85f;
    float multiplier = 1.1f;
    float power = 1.34f;
    float clamp = 0.98f;
    /// Multiplies the multiplier: 1 as the table gives it. 2 is what this client has chosen.
    float strength = 2.0f;
    /// The occlusion fades between these two distances: the defaults of ASSAO, a guess for the newer client.
    float fadeFrom = 50.0f;
    float fadeTo = 300.0f;
    /// The defaults of ASSAO as well.
    float horizon = 0.06f;
    float sharpness = 0.98f;
    float detail = 0.5f;
    /// Level 4: the share of its points the whole picture may take. The default of ASSAO.
    float adaptiveLimit = 0.45f;
};

enum class OcclusionStep : uint8_t {
    /// The linear depth into level 0 of the four half depths, four targets.
    Depths,
    /// A level of the four from the level before, four targets.
    DepthLevel,
    /// Level 4: a first occlusion of a quarter, straight into its layer.
    Base,
    /// Level 4: where the first occlusion changes, into importance A; smoothed into B; smoothed back into A, with the sum
    /// of the picture added to the count.
    Importance,
    ImportanceSpread,
    ImportanceSum,
    /// The occlusion of a quarter, into work A, or into its layer without smoothing.
    Layer,
    /// Smooths from one work picture into the other, the last time into the layer.
    Blur,
    /// The four layers into Picture::Occlusion.
    Apply,
};

/// A level, or a layer, of a picture as a target.
struct PictureTarget {
    Picture picture = Picture::LinearDepth;
    uint32_t level = 0;
    uint32_t layer = 0;

    bool operator==(const PictureTarget&) const = default;
};

/// One draw of the occlusion.
struct OcclusionDraw {
    OcclusionStep step = OcclusionStep::Depths;
    ProgramPair programs;
    std::array<PictureTarget, OCCLUSION_LAYERS> targets;
    uint32_t targetCount = 0;
    /// The size of the targets, and of the viewport.
    uint32_t width = 0;
    uint32_t height = 0;
    /// Which quarter, 0 to 3: its block is the one given to the record. 0 where the step has none.
    uint32_t quarter = 0;
    /// DepthLevel: the level that is written.
    uint32_t level = 0;
    /// Blur: the work picture that is read.
    Picture from = Picture::OcclusionWorkA;
    /// Level 4. The count is a buffer of OCCLUSION_COUNT_BYTES: one whole number of 32 bits without a sign (R32_UINT).
    /// A draw that reads it has it as a texel buffer at binding OCCLUSION_COUNT_READ_BINDING of the set of the records;
    /// the one that writes it, as a storage texel buffer at binding OCCLUSION_COUNT_WRITTEN_BINDING of the set of what
    /// programs write (Layout.h). The caller sets it to 0 before the draw that writes it, in every frame. The device
    /// must let a pixel program write a buffer (fragmentStoresAndAtomics).
    bool readsCount = false;
    bool writesCount = false;
};

constexpr uint32_t OCCLUSION_COUNT_BYTES = 16;
constexpr uint32_t OCCLUSION_COUNT_READ_BINDING = BUFFERS_FIRST_BINDING + 2;
constexpr uint32_t OCCLUSION_COUNT_WRITTEN_BINDING = 4;
/// The most draws a frame has.
constexpr uint32_t MAX_OCCLUSION_DRAWS = 24;

/**
 * The draws of the occlusion, in their order: each reads what the ones before wrote, so each ends before the next starts.
 * Nothing with PassSettings::ssao at 0.
 *
 * @param to  room for MAX_OCCLUSION_DRAWS of them
 * @return how many were written; 0 as well when there is not enough room or the screen has no size
 */
uint32_t PlanOcclusion(const PassSettings& settings, uint32_t width, uint32_t height, std::span<OcclusionDraw> to);

constexpr size_t OCCLUSION_BYTES = 240;

/**
 * Pixel stage, a block for each quarter, OCCLUSION_LAYERS in all: the sizes, the view and the numbers. Frame::width and
 * height are read from the frame. The draws without a quarter take the block of quarter 0.
 *
 * As every filling here: it builds its block apart, copies it over once and never reads the memory it was given. It
 * returns false, with nothing written, when the memory is smaller than the block or the screen has no size.
 */
bool FillOcclusion(const SceneFrame& frame, const PassView& view, const PassSettings& settings, const OcclusionValues& values, uint32_t quarter,
    std::span<std::byte> to);

/**
 * The record of a draw of the occlusion, RECORD_BYTES long (Layout.h). The vertex stage reads nothing: it may be given
 * this record as well.
 *
 * @param block   the address of the block of the draw's quarter, a multiple of 16
 * @param unread  given to the registers these programs do not read
 */
bool FillOcclusionRecord(const SceneFrame& frame, const PassSlots& slots, const OcclusionDraw& draw, uint64_t block, uint64_t unread,
    std::span<std::byte> to);

// ---------------------------------------------------------------------------------------------------------------
// The mask
// ---------------------------------------------------------------------------------------------------------------
//
// One draw of three vertices without a stream over Picture::ShadowMask; no depth, no blending, no face culled. It reads the normals, the
// linear depth, the occlusion, and the maps of the sun through a sampler that compares (SceneFrame::shadowMaps and
// shadowSampler, as SunShadows describes them in Scene.h).
//
// Without maps the program still names them: SceneFrame::shadowMaps is then the slot of any picture of layers that holds a
// depth, one texel will do, and the sampler stays one that compares. Nothing is read from it.
//
// Where the alpha of the normals is 0, the sky and the rooms, red is 1 and no map is read.

/// The two programs of the mask.
ProgramPair ShadowMaskPrograms();

constexpr size_t SHADOW_MASK_BYTES = 2336;
constexpr size_t SHADOW_MASK_CLOUDS_BYTES = 80;
constexpr size_t SHADOW_MASK_VIEW_BYTES = 64;

/**
 * Pixel stage, a block for the frame: the maps of the sun as FillSunShadows lays them, any matrix and any split, then the
 * way the sunlight travels (Frame::light) and the switches.
 *
 * @param shadows  the first PassSettings::shadowMaps of its maps are read; with none of them, or none in the settings, red
 *                 is 1 everywhere and the mask only carries the occlusion
 */
bool FillShadowMask(const SceneFrame& frame, const PassSettings& settings, const SunShadows& shadows, std::span<std::byte> to);

/// Pixel stage, a block for the frame: the shadows of clouds. Nothing gives any, so there are none.
bool FillShadowMaskClouds(std::span<std::byte> to);

/// Vertex stage, a block for the frame: from the corners of the screen to the view.
bool FillShadowMaskView(const PassView& view, std::span<std::byte> to);

/// Where the caller has put the blocks of the mask: addresses the graphics card reads, multiples of 16.
struct ShadowMaskBlocks {
    uint64_t mask = 0;
    uint64_t clouds = 0;
    uint64_t view = 0;
    uint64_t unread = 0;
};

/// The records of the draw of the mask, RECORD_BYTES each.
bool FillShadowMaskPixelRecord(const SceneFrame& frame, const PassSlots& slots, const ShadowMaskBlocks& blocks, std::span<std::byte> to);
bool FillShadowMaskVertexRecord(const ShadowMaskBlocks& blocks, std::span<std::byte> to);

// ---------------------------------------------------------------------------------------------------------------
// The light image
// ---------------------------------------------------------------------------------------------------------------
//
// Picture::LightImage is cleared to 0, then each lamp adds its light: one draw of a rectangle a lamp, six vertices of a
// stream, blending one plus one for the colours, no depth, no face culled. The lamps are those of the lists of LightCells (Scene.h), the
// same Lamp records. A pixel gets the lamps of the opaque thing the prepass saw there, whatever its material: the programs
// of unlit materials do not read the picture.
//
// A cone is not drawn: its program is not written yet.

/// The two programs of a lamp.
ProgramPair LightImagePrograms();

enum class LampOnScreen : uint8_t {
    Drawn,
    /// It lights nothing in the view: wholly behind the eye or beside the picture, without a reach above 0, or with a
    /// place, a start or an end that is not a number.
    OutOfView,
    /// Lamp::cone: not written yet.
    Cone,
};

/// A lamp as the view sees it.
struct PlacedLamp {
    /// Its place in view space.
    Vector3 place;
    /// The rectangle around all it lights, -1 to 1 across and up the picture: left, bottom, right, top.
    std::array<float, 4> rectangle = {};
};

/// Where a lamp falls in the picture. A lamp nearer to the eye than its reach takes the whole of it.
LampOnScreen PlaceLamp(const SceneFrame& frame, const PassView& view, const Lamp& lamp, PlacedLamp& placed);

constexpr size_t LIGHT_IMAGE_SCREEN_BYTES = 16;
constexpr size_t LIGHT_IMAGE_LAMP_BYTES = 144;
constexpr size_t LIGHT_IMAGE_VERTEX_BYTES = 24;
constexpr uint32_t LIGHT_IMAGE_VERTICES = 6;
constexpr size_t LIGHT_IMAGE_RECTANGLE_BYTES = LIGHT_IMAGE_VERTICES * LIGHT_IMAGE_VERTEX_BYTES;

/// The locations of a vertex of a rectangle: three numbers each, the place on the screen and the way from the eye through it.
constexpr uint32_t LIGHT_IMAGE_PLACE_LOCATION = 0;
constexpr uint32_t LIGHT_IMAGE_RAY_LOCATION = 1;

/// Vertex stage, a block for the frame: from the screen to the pictures.
bool FillLightImageScreen(std::span<std::byte> to);

/// Pixel stage, a block for each lamp: its place, its colour and how it falls with the distance. It lights rooms and
/// outside alike: which lamps the newer client keeps out of rooms is not known. The start is held between 0 and the end.
///
/// @return false as well for a lamp that PlaceLamp leaves out of the view
bool FillLightImageLamp(const Lamp& lamp, const PlacedLamp& placed, std::span<std::byte> to);

/// The six vertices of the rectangle of a lamp, two triangles.
bool FillLightImageRectangle(const PassView& view, const PlacedLamp& placed, std::span<std::byte> to);

/// The records of the draw of a lamp, RECORD_BYTES each.
///
/// @param lamp    the address of the block of the lamp, a multiple of 16; for the vertex stage, that of the screen
/// @param unread  given to the registers these programs do not read
bool FillLightImagePixelRecord(const SceneFrame& frame, const PassSlots& slots, uint64_t lamp, uint64_t unread, std::span<std::byte> to);
bool FillLightImageVertexRecord(uint64_t screen, uint64_t unread, std::span<std::byte> to);

} // namespace ModernPrograms
