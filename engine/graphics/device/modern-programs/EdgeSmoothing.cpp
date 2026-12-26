#include "engine/graphics/device/modern-programs/EdgeSmoothing.h"

#include <algorithm>
#include "engine/graphics/device/modern-programs/FrameBlocks.h"

namespace ModernPrograms {

namespace {

constexpr std::string_view EDGES_CONTAINER = "cmaa2_edgescolor2x2";
constexpr std::string_view COUNT_CONTAINER = "cmaa2_computedispatchargs";
constexpr std::string_view SHAPES_CONTAINER = "cmaa2_processcandidates";
constexpr std::string_view MIX_CONTAINER = "cmaa2_deferredcolorapply2x2";

/// The entries. Bit 0 of all three files packs the colours to mix for a picture that goes far above 1, with fewer steps
/// between 0 and 1: never for a picture of 8 bits.
constexpr uint32_t HALF_FLOAT = 2;
constexpr uint32_t SHARPER = 4;
constexpr uint32_t QUALITY = 8;

// What follows CMAA2 (https://github.com/GameTechDev/CMAA2, CMAA2.hlsl and vaCMAA2DX11.cpp), written again and changed: the
// numbers of the groups, the lengths of the lists in DescribeSmoothingParts, and the order and the groups of the steps in
// PlanSmoothing. Changed: each list has a least and a greatest length, the heads are a buffer with a line more in place of a
// picture, one sample a pixel alone, and the steps are a plan the caller runs. Not from it: the names of the files, their
// entries and the record. The notice of CMAA2, whose licence is in third-party/cmaa2/LICENSE:
//
// Copyright (c) 2018, Intel Corporation
//
// Licensed under the Apache License, Version 2.0 ( the "License" );
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
// http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
//
// Author of CMAA2: Filip Strugar (filip.strugar@intel.com)

/// The pixels a group of the first step looks at, across and down: squares of two by two, less the border it shares with
/// the groups beside it.
constexpr uint32_t PIXELS_OF_A_GROUP = 28;
/// How many candidates and squares a group of the two others takes.
constexpr uint32_t CANDIDATES_OF_A_GROUP = 128;
constexpr uint32_t SQUARES_OF_A_GROUP = 32;
/// The most groups along an axis every device takes. The programs hold the count under the length of the list.
constexpr uint64_t MOST_GROUPS = 65535;

constexpr uint64_t WORD = 4;
constexpr uint64_t MIX_BYTES = 8;
constexpr uint64_t COUNTER_BYTES = 16 * WORD;
constexpr uint64_t GROUPS_BYTES = 4 * WORD;

} // namespace

bool HasSmoothing(const SmoothingSettings& settings, uint32_t width, uint32_t height) {
    return settings.ffxAntiAliasingMode == SMOOTHING_CMAA2 && width != 0 && height != 0 && width <= LARGEST_SMOOTHED_SIDE && height <= LARGEST_SMOOTHED_SIDE;
}

uint32_t DescribeSmoothingParts(const SmoothingSettings& settings, uint32_t width, uint32_t height, std::span<SmoothingPartDescription> to) {
    if (!HasSmoothing(settings, width, height) || to.size() < SMOOTHING_OWN_PARTS) {
        return 0;
    }

    const uint64_t pixels = static_cast<uint64_t>(width) * height;
    const uint32_t half = (width + 1) / 2;
    const uint64_t candidates = std::clamp<uint64_t>(pixels / 4, 1, MOST_GROUPS * CANDIDATES_OF_A_GROUP);
    const uint64_t squares = std::clamp<uint64_t>((pixels + 3) / 6, 1, MOST_GROUPS * SQUARES_OF_A_GROUP);
    const uint64_t mixes = std::max<uint64_t>(pixels / 2, 1);
    // One line more than the picture has: with an even height its last line of pixels makes an edge with what is under it, and
    // the head of the square there is written too. One word more for the same beside the last pixel of the last line: with an
    // even width that square is behind the line.
    const uint64_t heads = static_cast<uint64_t>(half) * (height / 2 + 1) + 1;

    to[0] = { SmoothingPart::Edges, "smoothing edges", true, half, height, static_cast<uint64_t>(half) * height };
    to[1] = { SmoothingPart::Candidates, "smoothing candidates", false, 0, 0, candidates * WORD };
    to[2] = { SmoothingPart::Squares, "smoothing squares", false, 0, 0, squares * WORD };
    to[3] = { SmoothingPart::Mixes, "smoothing mixes", false, 0, 0, mixes * MIX_BYTES };
    to[4] = { SmoothingPart::Heads, "smoothing heads", false, 0, 0, heads * WORD };
    to[5] = { SmoothingPart::Counters, "smoothing counters", false, 0, 0, COUNTER_BYTES };
    to[6] = { SmoothingPart::Groups, "smoothing groups", false, 0, 0, GROUPS_BYTES };
    return SMOOTHING_OWN_PARTS;
}

uint64_t SmoothingBytes(const SmoothingSettings& settings, uint32_t width, uint32_t height) {
    std::array<SmoothingPartDescription, SMOOTHING_OWN_PARTS> parts;
    const uint32_t count = DescribeSmoothingParts(settings, width, height, parts);
    uint64_t bytes = 0;

    for (uint32_t i = 0; i < count; i++) {
        bytes += parts[i].bytes;
    }

    return bytes;
}

SmoothingPlan PlanSmoothing(const SmoothingSettings& settings, uint32_t width, uint32_t height) {
    using enum SmoothingPart;

    SmoothingPlan plan;

    if (!HasSmoothing(settings, width, height)) {
        return plan;
    }

    const uint32_t half = settings.cmaa2HalfFloat ? HALF_FLOAT : 0;
    const uint32_t sharper = settings.cmaa2ExtraSharpness ? SHARPER : 0;
    const uint32_t quality = std::min(settings.cmaa2Quality, SMOOTHING_QUALITIES - 1) * QUALITY;
    const auto across = [](uint32_t pixels) { return (pixels + PIXELS_OF_A_GROUP - 1) / PIXELS_OF_A_GROUP; };
    const auto add = [&](const SmoothingStep& step) { plan.steps[plan.stepCount++] = step; };
    constexpr std::array<uint32_t, 3> FROM_THE_COUNT = {};
    // The program that counts tells its two uses apart by the group that runs: the second one across, or the second one down.
    constexpr std::array<uint32_t, 3> OF_CANDIDATES = { 2, 1, 1 };
    constexpr std::array<uint32_t, 3> OF_SQUARES = { 1, 2, 1 };

    plan.drawn = true;
    add({ SmoothingStage::Clear, {}, {}, false, 0, PartBit(Counters) });
    add({ SmoothingStage::FindEdges, { EDGES_CONTAINER, half + sharper + quality, Stage::Compute }, { across(width), across(height), 1 }, false,
        PartBit(Colour) | PartBit(Counters), PartBit(Edges) | PartBit(Candidates) | PartBit(Heads) | PartBit(Counters) });
    add({ SmoothingStage::CountCandidates, { COUNT_CONTAINER, 0, Stage::Compute }, OF_CANDIDATES, false, PartBit(Counters), PartBit(Counters) | PartBit(Groups) });
    add({ SmoothingStage::FollowShapes, { SHAPES_CONTAINER, half + sharper, Stage::Compute }, FROM_THE_COUNT, true,
        PartBit(Colour) | PartBit(Edges) | PartBit(Candidates) | PartBit(Heads) | PartBit(Counters) | PartBit(Groups),
        PartBit(Squares) | PartBit(Mixes) | PartBit(Heads) | PartBit(Counters) });
    add({ SmoothingStage::CountSquares, { COUNT_CONTAINER, 0, Stage::Compute }, OF_SQUARES, false, PartBit(Counters), PartBit(Counters) | PartBit(Groups) });
    add({ SmoothingStage::Mix, { MIX_CONTAINER, half, Stage::Compute }, FROM_THE_COUNT, true,
        PartBit(Squares) | PartBit(Mixes) | PartBit(Heads) | PartBit(Counters) | PartBit(Groups), PartBit(Colour) });
    return plan;
}

bool FillSmoothingRecord(uint32_t colour, uint64_t unread, uint32_t sampler, std::span<std::byte> to) {
    return Give(MakeUnreadRecord(unread, colour, sampler), to);
}

} // namespace ModernPrograms
