#pragma once

// The smoothing of the edges of the finished picture, by four compute programs: it looks for the pixels where two surfaces
// meet, follows the stairs they make, and mixes each pixel of a stair with its neighbour by how far along the step it is.
// Which programs, in which order, what they need beside the picture, and what each step reads and writes. Nothing here knows
// a graphics device: the caller owns the picture, the memory, the order and the waits.
//
// The programs are those of CMAA2, Intel's conservative morphological anti-aliasing (Apache License 2.0, the notice is in
// EdgeSmoothing.cpp): the sizes of the parts and of the groups, the order of the steps and the numbers told of the settings
// are those of its published code.
//
// It reads one picture of one sample a pixel and changes it in place. Only the pixels of an edge are written: nothing else
// of the picture is touched, so textures and flat areas stay as they are, to the bit.
//
// Where it stands in a frame: on the picture as it will be shown, once the fog, the blended things and the glow are in it,
// and before the interface, whose letters would lose their corners. The programs do not say where; this is chosen, for
// what they do say:
//
//     - They write numbers from 0 to 1 and mix those they read, without a step from one curve of brightness to another: the
//       picture is read and written in the same form. A view that turns what is stored into linear light while it is read
//       would leave the smoothed pixels far too bright.
//     - What they write is declared as numbers from 0 to 1, and what they mix is held under 2: the picture is the final one,
//       not a sum of light.
//     - Two neighbours are an edge by the difference of the square roots of their colours. On a picture that is stored as it
//       is shown, a step near black counts for more than it shows and one near white for about half.
//
// The alpha of a pixel that is smoothed becomes 0; the others keep theirs. What is drawn later must not read it.

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include "engine/graphics/device/modern-programs/Frame.h"
#include "engine/graphics/device/modern-programs/Layout.h"

namespace ModernPrograms {

// ---------------------------------------------------------------------------------------------------------------
// The settings
// ---------------------------------------------------------------------------------------------------------------

/// The values of SmoothingSettings::ffxAntiAliasingMode this library draws. 1 and 2 are two levels of another way and 3 an
/// older form of this one: they draw nothing here.
constexpr uint32_t SMOOTHING_OFF = 0;
constexpr uint32_t SMOOTHING_CMAA2 = 4;

/// The entries of the programs by SmoothingSettings::cmaa2Quality: how different two neighbours are before they are an edge.
constexpr uint32_t SMOOTHING_QUALITIES = 4;

/**
 * What a player may choose. The defaults are the full picture. The names are those of settings of the game; the defaults of
 * the last three are chosen, and each of their values is an entry of the programs.
 */
struct SmoothingSettings {
    /// SMOOTHING_CMAA2 smooths; everything else draws nothing and needs no memory.
    uint32_t ffxAntiAliasingMode = SMOOTHING_CMAA2;
    /// 0 to 3: an edge from a difference of 0.15, 0.10, 0.07 and 0.05 on, the brightness going from 0 to 1. A higher one
    /// smooths fainter edges too and takes longer. Above 3: 3.
    uint32_t cmaa2Quality = 3;
    /// Letters and thin shapes keep more of their corners, and long stairs a little more of their steps: an edge beside a
    /// stronger one is dropped sooner (0.15 of the stronger one is taken away in place of 0.10), and a single corner is
    /// mixed less (0.07 in place of 0.10).
    bool cmaa2ExtraSharpness = false;
    /// The programs that may count with 16 bits where the card gains from it: nearly the same picture.
    bool cmaa2HalfFloat = false;

    bool operator==(const SmoothingSettings&) const = default;
};

/// The programs write the place of a pixel in 14 bits.
constexpr uint32_t LARGEST_SMOOTHED_SIDE = 16384;

/// Whether a picture of this size is smoothed with these settings.
bool HasSmoothing(const SmoothingSettings& settings, uint32_t width, uint32_t height);

// ---------------------------------------------------------------------------------------------------------------
// What the steps work on
// ---------------------------------------------------------------------------------------------------------------

/// What the programs write, by the number of its register: its binding in the set of what programs write (Layout.h).
enum class SmoothingPart : uint8_t {
    /// The picture itself, of the caller. Read as an image of the shared array, one texel at a time, and written here as a
    /// storage image without a format.
    Colour,
    /// The edges found: a picture of half the width, one whole number of 8 bits, two pixels in each.
    Edges,
    /// The pixels with an edge both across and down, where a shape may start.
    Candidates,
    /// The squares of two by two pixels that have something to mix.
    Squares,
    /// The colours to mix in: chains of them, one chain a pixel's square.
    Mixes,
    /// The first of the chain of each square, line after line.
    Heads,
    /// How many of the three lists are filled. Set to 0 by the first step of each frame.
    Counters,
    /// How many groups the next step is run over: the three numbers of an indirect dispatch, at byte 0.
    Groups,
};

constexpr uint32_t SMOOTHING_PARTS = 8;

/// A part as a bit, for SmoothingStep::reads and writes.
constexpr uint32_t PartBit(SmoothingPart part) {
    return 1u << static_cast<uint32_t>(part);
}

/// A part the caller makes. None is kept from the frame before, and nothing but the counters needs a first value.
struct SmoothingPartDescription {
    SmoothingPart part = SmoothingPart::Edges;
    /// For a log.
    std::string_view name;
    /// The part is a picture of whole numbers of 8 bits without a sign, one level, of this size: the only one, Edges. The
    /// others are buffers.
    bool picture = false;
    uint32_t width = 0;
    uint32_t height = 0;
    /// The whole of it. The programs ask a buffer for its size and hold the length of its list under it: what is bound is this
    /// many bytes, no more and no fewer.
    uint64_t bytes = 0;
};

constexpr uint32_t SMOOTHING_OWN_PARTS = SMOOTHING_PARTS - 1;

/**
 * The parts to make for these settings and this size of the picture: all but SmoothingPart::Colour, in their order. To be
 * made again when the size changes. Empty when nothing is smoothed.
 *
 * The three lists are shorter than the worst picture could fill: a quarter of the pixels may be candidates, a sixth of them
 * squares, and there is half a colour to mix for each pixel. Past that the programs lose edges, and they write behind the end
 * of all three, whose length no program looks at before it writes. The device must keep such writes away from everything else:
 * robustBufferAccess, with a buffer of its own for each part, since it only promises that nothing outside the buffer is
 * written; or robustBufferAccess2, which drops the write. The same for the texels outside the pictures (robustImageAccess).
 *
 * @param to  room for SMOOTHING_OWN_PARTS of them
 * @return how many were written; 0 as well when there is not enough room
 */
uint32_t DescribeSmoothingParts(const SmoothingSettings& settings, uint32_t width, uint32_t height, std::span<SmoothingPartDescription> to);

/// The bytes of all the parts of DescribeSmoothingParts.
uint64_t SmoothingBytes(const SmoothingSettings& settings, uint32_t width, uint32_t height);

// ---------------------------------------------------------------------------------------------------------------
// The steps of a frame
// ---------------------------------------------------------------------------------------------------------------
//
// Each step starts once the one before has ended and what it wrote can be read. An indirect step reads its three numbers from
// SmoothingPart::Groups, which the step before wrote.

enum class SmoothingStage : uint8_t {
    /// SmoothingPart::Counters is set to 0, all of it. No program.
    Clear,
    /// Finds the edges, and the candidates among them; empties the chains.
    FindEdges,
    /// How many groups the next step needs.
    CountCandidates,
    /// Follows the stairs from each candidate and puts what is to be mixed into the chains.
    FollowShapes,
    CountSquares,
    /// Mixes the chain of each pixel and writes it into the picture. The first step that writes there.
    Mix,
};

constexpr uint32_t SMOOTHING_STEPS = 6;

struct SmoothingStep {
    SmoothingStage stage = SmoothingStage::Clear;
    /// A compute program with the record of FillSmoothingRecord. None for Clear.
    ProgramName program;
    /// How many groups it is run over; 0 in all three when they are read from SmoothingPart::Groups.
    std::array<uint32_t, 3> groups = {};
    bool indirect = false;
    /// PartBit bits. Colour among reads: through the record, as a sampled image; among writes: at its binding.
    uint32_t reads = 0;
    uint32_t writes = 0;
};

struct SmoothingPlan {
    /// False: no step, and the picture is shown as it is.
    bool drawn = false;
    std::array<SmoothingStep, SMOOTHING_STEPS> steps;
    uint32_t stepCount = 0;
};

SmoothingPlan PlanSmoothing(const SmoothingSettings& settings, uint32_t width, uint32_t height);

/**
 * The record of every step that has a program, RECORD_BYTES long: the same for all four. They read no constant block and no
 * sampler.
 *
 * @param colour   the slot of the picture in the shared image array, as it is stored
 * @param unread   an address for the blocks that nothing reads
 * @param sampler  a slot in the sampler array for the samplers that nothing reads
 */
bool FillSmoothingRecord(uint32_t colour, uint64_t unread, uint32_t sampler, std::span<std::byte> to);

} // namespace ModernPrograms
