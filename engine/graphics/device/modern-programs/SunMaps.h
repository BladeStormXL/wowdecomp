#pragma once

// The maps of the sun: how many, how large, which part of the world each holds, the programs that draw what casts a
// shadow into them, and what these programs read. One plan a frame gives the numbers to all who need them: the draws into
// the maps, the mask (Passes.h) and the batches that read the maps themselves (SunShadows, Scene.h). Nothing here knows a
// graphics device: the caller owns the maps, what is kept of them from one frame to the next, the lists of what casts and
// the order.
//
// A map is a layer of one picture of layers that holds depths, all layers square and of one size, cleared to 1. It is read
// through a sampler that compares (less or equal), filters and clamps. Depth 0 is at the side of the sun.
//
// Map i is read for the pixels whose distance along the view is past the split of map i - 1 and up to its own, never by
// "the place is inside the map". With PassSettings::shadowBlendCascades the last twentieth of a split reads map i + 1 as
// well, and the last map is read past its split too, where it fades: within a tenth of its side from each edge, and within
// a tenth of its depths from both ends.

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include "engine/graphics/device/modern-programs/Model.h"
#include "engine/graphics/device/modern-programs/Passes.h"
#include "engine/graphics/device/modern-programs/Scene.h"

namespace ModernPrograms {

// ---------------------------------------------------------------------------------------------------------------
// The picture
// ---------------------------------------------------------------------------------------------------------------

/// The sizes PassSettings::shadowTextureSize is held between.
constexpr uint32_t SMALLEST_SHADOW_MAP = 256;
/// Four maps of this size take 256 MB with depths of 32 bits.
constexpr uint32_t LARGEST_SHADOW_MAP = 4096;

/// The grid of a map is counted from a point of the world that lies on steps of this many of its texels.
constexpr uint32_t SUN_GRID_ANCHOR_TEXELS = 16384;

/// SunMapValues::softEdge is held under this.
constexpr float LARGEST_SOFT_EDGE = 1.0f;

enum class SunMapFormat : uint8_t {
    /// 32 bits with a point, 4 bytes a texel.
    Depth32,
    /// 16 bits, 0 to 1, 2 bytes a texel.
    Depth16,
};

/// The picture of the maps, for these settings. Whatever the caller keeps beside it is its own.
struct SunMapPicture {
    /// Texels across, and down.
    uint32_t size = 0;
    /// One a map.
    uint32_t layers = 0;
    SunMapFormat format = SunMapFormat::Depth32;
    /// What it holds where nothing casts, and what a picture of one texel holds to stand for it without maps.
    float neutral = 1.0f;
    uint64_t bytes = 0;
};

/// @return false without maps: PassSettings::shadowMaps at 0
bool DescribeSunMaps(const PassSettings& settings, SunMapPicture& picture);

// ---------------------------------------------------------------------------------------------------------------
// The plan
// ---------------------------------------------------------------------------------------------------------------

/// What the maps are made from beside the settings. Distances in the units of view space.
struct SunMapValues {
    /// With four maps, up to which distance along the view each is read. With fewer, the first and the last stay and the
    /// others are spread between them by a constant ratio; one map alone reaches the second. They have to grow. Chosen
    /// here, not read anywhere.
    std::array<float, MAX_SHADOW_MAPS> splits = { 18.0f, 55.0f, 160.0f, 450.0f };
    /// How far toward the sun, from the part of the view a map serves, the depths of what casts are kept apart. With the
    /// depth clamp of the device on for the draws into the maps, what is farther toward the sun still casts, flattened at
    /// depth 0: this is then no limit to what casts, and a smaller reach only spends the depths better. Without the clamp
    /// such things are cut away and cast nothing: the reach has to hold all that should cast. The readers add a share of the
    /// depths of a map to what they compare, so a smaller reach also makes that smaller. Chosen here.
    float casterReach = 400.0f;
    /// The square of a map is held on a grid of its own texels, so that the edge of a shadow stays where it is while the eye
    /// moves and turns. Off only to see what that is worth.
    ///
    /// The grid lies along the axes of the maps, which turn with the sun. It is counted from a point of the world near the
    /// map, itself on steps of SUN_GRID_ANCHOR_TEXELS texels: when the sun turns by a small angle the grid slips under a place
    /// by that angle times at most 0.87 of those texels, wherever the eye is in the world. A sun that turns in steps still
    /// keeps the edges stiller between two steps. When the eye passes from one such point to the next the grid is laid anew,
    /// once: the edges move by a part of a texel on that frame.
    bool snap = true;
    /// With PassSettings::shadowSoft: how wide the edge of a shadow is, across the light, from 10 to 90 percent of it.
    ///
    /// The mask reads its 32 points in a disc counted in texels, 4 / (the number of the map + 1) of them in radius, with one
    /// table for all the maps: no number of its block gives a map a width of its own. The size of the texel does. A map whose
    /// texels are too small for this width gets a larger square, and so larger texels; the maps before and after it stay as
    /// they are, and all those that can reach the width have the same. The points stay as close to each other as the program
    /// has them, so a wider edge shows no more grain. The square then holds more of what casts, which costs draws.
    /// Larger texels also lose the thinnest shadows, and a shadow starts a little farther from the foot of what casts it
    /// (SunMap::slopeBias counts in texels).
    ///
    /// A map whose texels are already larger keeps the square and the edge it has without this: the edge is never narrower
    /// than asked, and wider in the far maps and in small ones (SunMap::edge says how wide). 0: every map as the program and
    /// the splits make it, its edge narrower the larger PassSettings::shadowTextureSize is. Held under LARGEST_SOFT_EDGE.
    ///
    /// The default is measured in the newer client, with three maps of 2048 and its soft shadows on: 0.19 to 0.25 at 30 from
    /// the eye, 0.16 to 0.28 at 20 to 24, the same whether what casts is 1 or 270 away. Nothing was measured nearer than 20
    /// or farther than 35: that the near ground takes the same width is a choice made here.
    float softEdge = 0.22f;
};

/// A map the caller made itself, for instance one it keeps while it still covers its part of the view.
struct OwnSunMap {
    /// False: the plan makes this map.
    bool given = false;
    /// From ground space to the map: -1 to 1 across and down it, and in z the depth it holds, 0 to 1. It turns, scales and
    /// moves, it does not skew, and it scales across as it does down. Its ground space is that of the frame it is given
    /// with: after a change of Frame::origin the caller moves it.
    Matrix groundToMap;
    /// Up to which distance along the view it is read. Held above the split of the map before.
    float farthest = 0.0f;
    /// Texels across it, as it was drawn. A map of another size than the settings now give does not cover: the readers
    /// take one size for all the maps.
    uint32_t size = 0;
};

/// One map of the plan.
struct SunMap {
    /// The distances along the view between which it must hold all that is seen: where it is first read, and its split.
    float nearest = 0.0f;
    float farthest = 0.0f;
    /// From ground space to the map, for the draws into it: -1 to 1 across and down, z the depth, 0 to 1.
    Matrix groundToMap;
    /// From view space to the map, for those who read it. For a map of the plan it is made without going through ground
    /// space, so it does not lose what a far origin costs.
    Matrix viewToMap;
    /// The half of the side of its square, the side of a texel and the depths it holds, in the units of ground space.
    float halfSide = 0.0f;
    float texel = 0.0f;
    float depthRange = 0.0f;
    /// The middle of the square where its depths start, in ground space.
    Vector3 start;
    /// The slope depth bias of the draws into this map: what the device adds to a depth, times how much the depth changes
    /// from one texel to the next. The constant part is 0. It is as many texels as the readers go from a place: the
    /// points and the filter, less what the move along the normal already clears in this map, and never less than the
    /// points and the filter of the batches that read the maps themselves, which do not move along the normal. Without
    /// it a lit slope shadows itself, in bands. Its price: a shadow starts that many texels away from the foot of what
    /// casts it. For a map of the caller it is what a map of the plan with this texel would have.
    float slopeBias = 0.0f;
    /// How wide the mask makes the edge of a shadow in this map, as SunMapValues::softEdge counts it. For a map of the caller
    /// it is what its texel gives: nothing makes its square larger.
    float edge = 0.0f;
    /// It is the caller's.
    bool given = false;
    /// It holds all its part of the view with the margins the readers need (SunMapCovers). Always true for a map of the plan;
    /// for a map of the caller, false says it must be made again.
    bool covers = false;
};

/// The maps of a frame.
struct SunMaps {
    std::array<SunMap, MAX_SHADOW_MAPS> maps;
    /// 0: no shadow of the sun.
    uint32_t count = 0;
    /// Texels across a map.
    uint32_t size = 0;
    /// The axes of every map of the plan, in ground space, of length 1: across, down, and the way the sunlight travels.
    Vector3 across;
    Vector3 down;
    Vector3 along;
    /// The same maps for FillShadowMask and FillSunShadows: nothing else gives them their numbers.
    SunShadows shadows;
};

/**
 * The maps of a frame, from the settings and the view.
 *
 * Each map of the plan is a square around the ball that holds its part of the view, between SunMap::nearest and farthest. The
 * ball does not change while the eye moves and turns, so neither does the size of a texel, and the square moves by whole
 * texels of the world (SunMapValues::snap): Frame::origin may change freely. The square is larger than the ball by what the readers add: the move
 * of a place along its normal (a tenth of a unit, plus a hundredth of its distance), the points read around a place, one texel
 * for the grid, and for the last map the tenth at each edge where it fades. With PassSettings::shadowSoft it may be larger
 * still, for the width of the edges (SunMapValues::softEdge).
 *
 * Along the sun a map starts SunMapValues::casterReach before the ball and ends behind it; the last one keeps a tenth of its
 * depths free at both ends, where it fades.
 *
 * No map at all, and false, without a sun (a direction of length 0), with PassSettings::shadowMaps at 0, with splits that do
 * not grow from above 0, or with a view, a sun or a value that is not a number. A view narrower or wider than any screen
 * still gives maps of numbers: the tangents are held between 1 / 1024 and 1024.
 *
 * @param own   by map; those past its end are made by the plan. A given map is taken as it is, with its split. With
 *              PassSettings::shadowSoft the first map is read up to 4.5 texels around a place, the second 2.5: a map of
 *              the caller needs that margin too, or SunMap::covers says no
 * @param maps  written whole
 */
bool PlanSunMaps(const SceneFrame& frame, const PassView& view, const PassSettings& settings, const SunMapValues& values, std::span<const OwnSunMap> own,
    SunMaps& maps);

/**
 * Whether a map holds all that the view shows between two distances, with the margins of map @p index of @p count: so whether
 * a map that was kept can be read once more. Exact for the part of the view, a cut pyramid: its eight corners are tried.
 *
 * What it must hold: every corner, moved by the margin of the normal toward each side, inside the square less the points
 * and the texel of the filter; its depth between 0 and 1. For the last map, inside the middle 8 tenths of the square and of the
 * depths. It does not look at what casts, nor at the way the sun goes: a map made for another sun is the caller's to drop.
 * The map is taken to have the size of the settings: one drawn at another size is the caller's to drop as well, and
 * PlanSunMaps does so by OwnSunMap::size. Nor does it look at how large the texels are: after a change of
 * PassSettings::shadowSoft or SunMapValues::softEdge a map that was kept still covers, with the edge it was drawn for.
 *
 * @param nearest   0 for the first map; for the others the split of the map before, times 0.95 when two maps are mixed
 */
bool SunMapCovers(const SceneFrame& frame, const PassView& view, const PassSettings& settings, const Matrix& groundToMap, uint32_t index, uint32_t count,
    float nearest, float farthest);

/// Where map @p index of @p count is first read, for SunMapCovers: 0, or the split before with the mixing of two maps.
float SunMapNearest(const PassSettings& settings, uint32_t index, float splitBefore);

// ---------------------------------------------------------------------------------------------------------------
// What casts
// ---------------------------------------------------------------------------------------------------------------
//
// One file of vertex programs and one of pixel programs draw everything into a map: the ground, the buildings and the
// models. They read the place of a vertex, and for a cut out batch its first texture coordinates and the alpha of one
// picture, cut at 128 / 255. No texture matrix is applied and no other picture is read: a material that cuts by anything
// else than the alpha of its first picture at its first coordinates casts the shadow of that picture.
//
// Blended batches cast nothing: no program of the maps reads a colour. A model that fades in or out casts a share of its
// shadow, by a pattern of holes (SunCasterKind::fading).
//
// The draws: depth test less or equal, depth written, no colour target, no face culled, the depth clamp of the device on
// (SunMapValues::casterReach), a slope depth bias of SunMap::slopeBias with a constant part of 0 and no clamp: the bias the
// readers have of their own does not know the slope. The viewport is the whole layer, y down as the device has it, since
// the readers take the first line of a map for -1.

/// Where a draw finds the places of what it draws.
enum class SunCasterPlaces : uint8_t {
    /// One placement in the block, for all the copies of the draw: the ground, a building.
    One,
    /// Each copy names its placement by a number, in a buffer of placements that serves every draw of the frame: four rows
    /// of four floats each, the first three read as the rows of ModelBone are. The buffer is a storage buffer at binding
    /// SUN_CASTER_PLACEMENTS_BINDING of the set of the records.
    Numbered,
    /// A placement a copy, one after the other in the block: models without bones.
    Copies,
    /// As Copies, and each vertex by its first bone, or by its four bones and their weights.
    CopiesOneBone,
    CopiesFourBones,
};

enum class SunCasterCover : uint8_t {
    Opaque,
    CutOut,
    Blended,
};

/// A kind of batch, for the maps.
struct SunCasterKind {
    SunCasterPlaces places = SunCasterPlaces::One;
    SunCasterCover cover = SunCasterCover::Opaque;
    /// The batch writes depth in its colours. One that does not casts nothing.
    bool writesDepth = true;
    /// The vertices, or the bones, lead to view space: the programs of the maps start from ground space. The caller gives
    /// such a model bones to its own space for the maps, or it casts nothing.
    bool inView = false;
    /// The batch is drawn in part (a model that fades): the pixel program leaves holes, by a block of its own.
    bool fading = false;

    bool operator==(const SunCasterKind&) const = default;
};

enum class SunCasterChoice : uint8_t {
    Chosen,
    /// Nothing to draw: the batch casts no shadow.
    Blended,
    NoDepth,
    /// No program: see SunCasterKind::inView.
    InView,
};

/// The pair of a kind. No file is opened: a caller that does not find the pair in the player's files draws nothing into the
/// maps for that kind, or draws it with a plain depth program of its own that writes what SunMap::groundToMap gives.
SunCasterChoice ChooseSunCasterPrograms(const SunCasterKind& kind, ProgramPair& programs);

enum class SunCasterInput : uint8_t {
    /// Three numbers.
    Place,
    /// One whole number of 32 bits without a sign, the same for all vertices of a copy (a rate of one an instance).
    PlacementNumber,
    /// Four numbers from 0 to 1.
    Weights,
    /// Four whole numbers without a sign.
    Bones,
    /// Two numbers.
    Coordinates,
};

constexpr uint32_t MAX_SUN_CASTER_INPUTS = 4;

/// What the vertex program of a kind reads at each location, from location 0 on.
///
/// @param to  room for MAX_SUN_CASTER_INPUTS
/// @return how many; 0 for a kind without programs or without room
uint32_t ListSunCasterInputs(const SunCasterKind& kind, std::span<SunCasterInput> to);

/// The buffer of SunCasterPlaces::Numbered.
constexpr uint32_t SUN_CASTER_PLACEMENTS_BINDING = BUFFERS_FIRST_BINDING + 2;
constexpr size_t SUN_CASTER_PLACEMENT_BYTES = 64;

/// The block of a draw into a map: what leads to the map, then the placements. It is made for one map: a batch that is in
/// three maps has three.
constexpr size_t SUN_CASTER_START_BYTES = 192;
constexpr size_t SUN_CASTER_MATRIX_BYTES = 48;
/// The programs read 4096 rows of 16 bytes at most.
constexpr uint32_t SUN_CASTER_MAX_MATRICES = 1361;
constexpr size_t SUN_CASTER_FADE_BYTES = 16;

/// The matrices of a copy: its placement, and its bones when they are in the block, one bone when it has none.
constexpr size_t SunCasterCopyMatrices(SunCasterPlaces places, bool bonesApart, size_t bones) {
    return places == SunCasterPlaces::Copies || bonesApart ? 1 : 1 + (bones ? bones : 1);
}

/// The size of the block of SunCasterPlaces::Copies and the two with bones.
constexpr size_t SunCasterCopiesBytes(SunCasterPlaces places, bool bonesApart, size_t copies, size_t bones) {
    return SUN_CASTER_START_BYTES + copies * SunCasterCopyMatrices(places, bonesApart, bones) * SUN_CASTER_MATRIX_BYTES;
}

/**
 * Vertex stage, the block of a draw of SunCasterPlaces::One and Numbered, SUN_CASTER_START_BYTES.
 *
 * @param toGround  from the space of the vertices to ground space. The programs of Numbered apply it after the placement
 *                  of the buffer: it is the identity when the placements lead to ground space
 */
bool FillSunCaster(const SunMap& map, const Matrix& toGround, std::span<std::byte> to);

/**
 * Vertex stage, the block of a draw of SunCasterPlaces::Copies, CopiesOneBone and CopiesFourBones. The program takes copy
 * number instance - first instance.
 *
 * With the bones apart (a vertex program translated with TranslateOptions::bonesApart and sunCaster) the block holds no bone:
 * the program reads those of the frame through the two addresses of its record, as the programs of the colours do. They
 * lead to the space of the model.
 *
 * @param toGround     a copy each, from the space of the model to ground space
 * @param bonesOfCopy  0: one bone that moves nothing is written for the kinds with bones, and their vertices name bone 0
 * @param bones        those of the first copy, then of the next; none with the bones apart or with Copies
 * @param to           SunCasterCopiesBytes are written
 * @return false also without a copy, with bones that are not as many as said, or with more than SUN_CASTER_MAX_MATRICES
 */
bool FillSunCasterCopies(const SunMap& map, SunCasterPlaces places, bool bonesApart, std::span<const Matrix> toGround, uint32_t bonesOfCopy,
    std::span<const ModelBone> bones, std::span<std::byte> to);

/// One placement of the buffer of SunCasterPlaces::Numbered, SUN_CASTER_PLACEMENT_BYTES.
bool FillSunCasterPlacement(const Matrix& toGround, std::span<std::byte> to);

/// Pixel stage, the block of a batch with SunCasterKind::fading: the share of it that is drawn, 0 to 1.
bool FillSunCasterFade(float drawnShare, std::span<std::byte> to);

/// Where the caller has put what a draw into a map reads: addresses the graphics card reads, multiples of 16.
struct SunCasterBlocks {
    uint64_t places = 0;
    /// With SunCasterKind::fading.
    uint64_t fade = 0;
    uint64_t unread = 0;
    /// With the bones apart: the bones of the frame and the first bones of the draw (Model.h). Both, or neither.
    uint64_t bones = 0;
    uint64_t firstBones = 0;
};

/// The records of a draw into a map, RECORD_BYTES each.
///
/// @param picture, sampler  for a cut out batch: the slots of its first picture and of the sampler of that picture
/// @param unreadPicture     given to the registers these programs do not read
bool FillSunCasterVertexRecord(const SunCasterBlocks& blocks, std::span<std::byte> to);
bool FillSunCasterPixelRecord(const SunCasterBlocks& blocks, uint32_t picture, uint32_t sampler, uint32_t unreadPicture, std::span<std::byte> to);

} // namespace ModernPrograms
