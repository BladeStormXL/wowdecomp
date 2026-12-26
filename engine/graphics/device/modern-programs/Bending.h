#pragma once

// The particles that bend what is behind them: drops, bubbles, waves of heat. They have no colour of their own. All of a view
// are added up in one picture of heights, how thick the glass is at each pixel, and one draw over the screen then reads the
// scene through that glass. What each step needs, its programs, what they read, and what the caller must do itself. Nothing
// here knows a graphics device: the caller owns the pictures, the memory, the draws and the waits.
//
// What the programs do:
//
//     a particle  height = 4 * red of the texture at its first coordinates * green at its second * blue at its third
//                          * (1 - distance along the view / 100)
//                 It writes red = height * red of the corner, and alpha = height * alpha of the corner, times a soft edge
//                 where the program reads the depth. No fog, no light: the colour of the corner says how thick it is.
//     the screen  slope of the heights between the four neighbours of the pixel, a height past one half counted downwards
//                 again (one half over it); a ray straight into the picture is bent by that slope and the scene is read
//                 where it lands. A pixel with a neighbour of height 0 keeps its own colour, and so does one whose ray
//                 lands outside the glass.
//
// Where it stands in a frame (the numbers of Passes.h):
//
//     5   colours of the solid things, sky
//     6   the fog over the screen
//     7   blended things, liquids, particles          an emitter that bends is left out of these draws
//         the four steps of this file                 BendStep, once for the whole view, whatever the number of emitters
//     8   what works on the finished picture: the glow, the smoothing of the edges
//
// That it is one draw for the whole view is what the programs say: the second one knows no emitter. That it comes after all
// blended things is deduced: it reads one copy of the finished scene. Blended things nearer than the glass are bent as well.

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include "engine/graphics/device/modern-programs/Frame.h"
#include "engine/graphics/device/modern-programs/Scene.h"

namespace ModernPrograms {

// ---------------------------------------------------------------------------------------------------------------
// Which emitters
// ---------------------------------------------------------------------------------------------------------------

/// The flag of an emitter of a newer file that bends, and the one of an emitter of three textures, which is stronger.
constexpr uint32_t EMITTER_BENDS = 0x00100000;
constexpr uint32_t EMITTER_THREE_TEXTURES = 0x10000000;

/**
 * Whether an emitter of a newer file bends what is behind it. It is then never drawn as a colour, whatever the settings: its
 * texture is no picture to be seen. The flag means nothing in the file of an older model.
 */
constexpr bool EmitterBends(uint32_t flags) {
    return (flags & (EMITTER_BENDS | EMITTER_THREE_TEXTURES)) == EMITTER_BENDS;
}

/// Past this distance along the view a particle bends nothing.
constexpr float FARTHEST_BENDING = 100.0f;

// ---------------------------------------------------------------------------------------------------------------
// Settings
// ---------------------------------------------------------------------------------------------------------------

/// The quality, under the name and with the numbers of a setting of the game: 0 at the two lowest levels of its depth effects, 1 at
/// the next, 2 at the highest. WaterSettings::refraction is the same one. The default is the best.
struct BendSettings {
    /// 0: nothing is bent, and the emitters that bend are not drawn at all. That they are not drawn otherwise is deduced: without the
    /// draw over the screen the programs have nothing to show of them. 1: a low resolution, by the words of the game. That it is
    /// the heights, at half the width and half the height, is a guess. 2: the size of the screen. Above 2: 2.
    uint32_t refraction = 2;

    bool operator==(const BendSettings&) const = default;
};

/// What the caller has, which is no quality.
struct BendHas {
    /// The picture of the depth along the view (SceneFrame::viewDepth). Without it the particles have hard edges, and the heights
    /// are drawn at the size of the screen against its depth buffer. False as well where the player wants no soft edges:
    /// DepthBasedOpacity 0 in the game.
    bool viewDepth = true;
    /// The caller can copy the colours of the scene. Without it nothing is bent.
    bool sceneCopy = true;
    /// The eye is under the surface of a liquid: nothing is bent then. As a public description of the game has it.
    bool underLiquid = false;

    bool operator==(const BendHas&) const = default;
};

/// What is chosen or guessed and is no setting. A value that is no number, or is out of its bounds, is taken as the default.
struct BendValues {
    /// A guess: the index of air over that of the glass, above 0 and under 1: 1 bends nothing. 0.75 is that of water.
    float ratio = 0.75f;
    /// A guess: how far behind the glass the scene lies, in heights of the picture, for a picture of 1080 lines: 0 or more. At
    /// 0.2 a soft drop 160 lines wide moves what is behind it by 5 to 16 lines where it is steepest, one half as wide twice as
    /// far. The bend has the same share of the picture whatever the size of the picture.
    float distance = 0.2f;
    /// A guess: the form of the soft edge, 0 to 1: from the power 1.2 of the distance to what is behind to the power 0.7.
    float edgeForm = 0.0f;
};

// ---------------------------------------------------------------------------------------------------------------
// The choice of programs
// ---------------------------------------------------------------------------------------------------------------

struct BendChoice {
    /// False: no step, no memory, and the emitters that bend are left out.
    bool drawn = false;
    /// The programs of a particle, and those of the draw over the screen.
    ProgramPair heights;
    ProgramPair apply;
    /// The program of a particle reads the depth along the view. It gives no height behind a solid thing, so no depth buffer is
    /// needed. False: the draw tests the depth of the scene, less or equal, without writing it.
    bool readsDepth = false;
    /// The heights are drawn at half the width and half the height.
    bool halfHeights = false;

    bool operator==(const BendChoice&) const = default;
};

/// Pure; every answer it can give is in the list of programs.
BendChoice ChooseBending(const BendSettings& settings, const BendHas& has);

// ---------------------------------------------------------------------------------------------------------------
// The pictures
// ---------------------------------------------------------------------------------------------------------------

/// The picture of the heights: one number of 16 bits in floating point a pixel, which goes above 1. A guess: the programs do
/// not say in what form it is kept; eight bits would hold every height past 1 at 1, and leave steps in the slopes. Nothing is
/// kept from the frame before.
struct BendPicture {
    uint32_t width = 0;
    uint32_t height = 0;
    uint64_t bytes = 0;

    bool operator==(const BendPicture&) const = default;
};

/// The other picture is a copy of the colours of the scene, of the format and the size of the scene, which other steps may
/// share when it is taken again here (BendStep::CopyScene).
///
/// @return a picture without a size when nothing is drawn
BendPicture DescribeHeights(const BendChoice& choice, uint32_t width, uint32_t height);

// ---------------------------------------------------------------------------------------------------------------
// The steps of a frame
// ---------------------------------------------------------------------------------------------------------------

enum class BendStep : uint8_t {
    /// The heights are set to 0.
    ClearHeights,
    /// One draw an emitter, in any order: triangles of BendVertex, BendChoice::heights, both faces. Blended: what is there +
    /// source * source alpha, the alpha of the program being no part of the picture. The viewport is the one of the scene, its
    /// shift with it, brought to the size of the heights.
    DrawHeights,
    /// The colours of the scene, with the blended things and the liquids in them.
    CopyScene,
    /// Three vertices without a vertex buffer, BendChoice::apply, into the colours of the scene: no blending, no depth, both faces.
    /// Its clip space goes up, as that of every draw over the screen, and the viewport is the one of the whole picture. A pixel
    /// that is not bent gets its own colour back, so a scissor around the particles drawn above changes nothing but the cost. The
    /// copy may be held to the same box: a ray that lands outside the glass is not followed.
    Apply,
};

constexpr uint32_t BEND_STEPS = 4;

struct BendPlan {
    std::array<BendStep, BEND_STEPS> steps = {};
    uint32_t count = 0;
};

/// @param emitters  how many emitters that bend have a particle to draw in this view. With 0 there is no step
BendPlan PlanBending(const BendChoice& choice, uint32_t emitters);

// ---------------------------------------------------------------------------------------------------------------
// The corners of the particles
// ---------------------------------------------------------------------------------------------------------------

/// A corner as the vertex program reads it: locations 0 to 5. In view space, as the other particles are given.
struct BendVertex {
    float place[3];
    /// Red says how thick the glass is, alpha how much of it there is: their product counts. Green and blue are not read. The colour
    /// and the opacity of the particle over its life, as for any other.
    float colour[4];
    /// In the red of the texture: the tile of the particle.
    float first[2];
    /// In its green, and in its blue: the places the second and the third texture of an emitter of three have, with the scale and
    /// the scroll of the same fields of the file. There is one texture, read three times. That these pairs are the ones of the
    /// second and the third texture is deduced; in nearly every texture both colours are whole, and it does not show.
    float second[2];
    float third[2];
    float unread[2];
};

constexpr size_t BEND_VERTEX_BYTES = 60;
static_assert(sizeof(BendVertex) == BEND_VERTEX_BYTES);

// ---------------------------------------------------------------------------------------------------------------
// The filling
// ---------------------------------------------------------------------------------------------------------------
//
// As for the ground (Ground.h): every function writes one block or record, builds it apart, copies it over once and never
// reads the memory it was given. It returns false, with nothing written, when the memory is too small. One of each serves a
// view, but the pixel record of the heights: one a texture.

constexpr size_t BEND_PLACES_BYTES = 288;
constexpr size_t BEND_SURFACE_BYTES = 128;
constexpr size_t BEND_SCREEN_BYTES = 32;
constexpr size_t BEND_APPLY_VERTEX_BYTES = 32;
constexpr size_t BEND_APPLY_PIXEL_BYTES = 32;

/// Heights, vertex stage, register 0: the corners stay where they are, in view space.
bool FillBendPlaces(std::span<std::byte> to);
/// Heights, pixel stage, register 0: the form of the soft edge.
bool FillBendSurface(const BendValues& values, std::span<std::byte> to);
/// Heights, pixel stage, register 6: from a pixel of the heights to its place in the picture of the depth. The program takes the
/// place of the pixel itself, so the shift of a viewport does not count. Not FillScreen, which is for the size of the screen.
bool FillBendScreen(const BendPicture& heights, std::span<std::byte> to);
/**
 * Apply, vertex stage, register 1. The program finds the place of its pixel from the clip space.
 *
 * @param width          of the picture that is drawn, in pixels
 * @param viewportShift  how far to the right and down the viewport moves what is drawn, in pixels. Without it, a viewport half
 *                       a pixel off reads between two pixels, and the whole picture is blurred
 */
bool FillBendApplyVertex(uint32_t width, uint32_t height, float viewportShift, std::span<std::byte> to);
/// Apply, pixel stage, register 1: the step from a height to its neighbours, how far the scene lies, the ratio.
bool FillBendApplyPixel(const BendPicture& heights, const BendValues& values, std::span<std::byte> to);

/// The addresses of the blocks the records name.
struct BendBlocks {
    uint64_t places = 0;
    uint64_t surface = 0;
    uint64_t screen = 0;
    uint64_t applyVertex = 0;
    uint64_t applyPixel = 0;
    /// The two of the scene: the fogs (FillBuildingScene), which the vertex program works out and nobody reads, and the projection
    /// (FillProjection).
    uint64_t scene = 0;
    uint64_t projection = 0;
    /// Any block: the registers no program reads.
    uint64_t unread = 0;
};

/// The texture of an emitter, read as it is stored: its numbers are no colours, never a picture the card brings to linear.
struct BendTexture {
    uint32_t picture = 0;
    /// By the flags of the texture in the file.
    bool clampU = false;
    bool clampV = false;
};

/// The records, RECORD_BYTES each.
bool FillBendHeightsVertexRecord(const SceneFrame& frame, const BendBlocks& blocks, std::span<std::byte> to);
bool FillBendHeightsPixelRecord(const SceneFrame& frame, const BendChoice& choice, const BendTexture& texture, const BendBlocks& blocks, std::span<std::byte> to);
bool FillBendApplyVertexRecord(const SceneFrame& frame, const BendBlocks& blocks, std::span<std::byte> to);
/**
 * @param sceneCopy  the slot of the copy of the scene in the shared image array, read in the form it is drawn in
 * @param heights    the slot of the picture of the heights
 */
bool FillBendApplyPixelRecord(const SceneFrame& frame, uint32_t sceneCopy, uint32_t heights, const BendBlocks& blocks, std::span<std::byte> to);

} // namespace ModernPrograms
