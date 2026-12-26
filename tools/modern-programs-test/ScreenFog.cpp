// The checks of the fog grid and of the fog over the screen that need no graphics device: the pictures by setting, the steps
// of a frame and their order, the blend with the frame before and when it starts again, the places of what the blocks hold,
// written here a second time as rows, the records, and with a player's files what the programs read.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <set>
#include <vector>
#include "engine/graphics/device/modern-programs/Container.h"
#include "engine/graphics/device/modern-programs/Passes.h"
#include "engine/graphics/device/modern-programs/ScreenFog.h"
#include "engine/graphics/device/modern-programs/Translate.h"
#include "tools/modern-programs-test/Blocks.h"
#include "tools/modern-programs-test/Test.h"

namespace ModernProgramsTest {

using namespace ModernPrograms;

namespace {

uint32_t g_failures = 0;

void Expect(bool right, const char* what) {
    if (!right) {
        g_failures++;
        printf("wrong: fog: %s\n", what);
    }
}

void ExpectOf(bool right, const char* what, uint32_t of) {
    if (!right) {
        g_failures++;
        printf("wrong: fog: %s (%u)\n", what, of);
    }
}

constexpr std::byte UNTOUCHED{ 0xA5 };
constexpr uint64_t UNREAD = 0x1000;
/// Where the step of the lamps reads their two lists, in the set of the records.
constexpr uint32_t LAMPS_BINDING = 22;
constexpr uint32_t LAMP_INDICES_BINDING = 23;
constexpr float NO_NUMBER = std::numeric_limits<float>::quiet_NaN();
constexpr float ENDLESS = std::numeric_limits<float>::infinity();

/// Fills memory of the right size with a guard behind it, then memory one byte short, which must stay as it was.
template <typename Fill>
Bytes Filled(size_t size, const Fill& fill, const char* what) {
    constexpr size_t GUARD = 32;
    Bytes bytes(size + GUARD, UNTOUCHED);
    Expect(fill(std::span<std::byte>(bytes.data(), size)), what);
    Expect(std::all_of(bytes.begin() + static_cast<ptrdiff_t>(size), bytes.end(), [](std::byte byte) { return byte == UNTOUCHED; }), "a fill wrote past its size");

    Bytes small(size, UNTOUCHED);
    Expect(!fill(std::span<std::byte>(small.data(), size - 1)), "a fill refuses memory that is too small");
    Expect(std::all_of(small.begin(), small.end(), [](std::byte byte) { return byte == UNTOUCHED; }), "a refused fill writes nothing");

    bytes.resize(size);
    return bytes;
}

/// The view of SomeFrame: from (10, 20, 30) in ground space along x, right is -y, up is z.
constexpr PassView SOME_VIEW = { 0.8f, 0.4f };

/// Slots that all differ, and from those of SomeFrame.
FogSlots SomeSlots() {
    FogSlots slots;
    slots.grid = 70;
    slots.keptA = 71;
    slots.keptB = 72;
    slots.dither = 73;
    slots.ditherSampler = 31;
    slots.noise = 74;
    slots.noiseSampler = 32;
    slots.sunRamp = 75;
    return slots;
}

constexpr FogBlocks SOME_BLOCKS = { 0x2000, 0x3000, 0x4000, 0x5000, UNREAD };

/// A box of fog straight ahead of the eye of SomeFrame, at the given distance.
FogBody BodyAhead(float distance) {
    FogBody body;
    body.place = { 10.0f + distance, 20.0f, 30.0f };
    body.size = { 10.0f, 20.0f, 30.0f };
    body.density = 0.5f;
    return body;
}

std::vector<FogStep> StepsOf(const FogPlan& plan) {
    std::vector<FogStep> steps;

    for (uint32_t i = 0; i < plan.stepCount; i++) {
        steps.push_back(plan.steps[i].step);
    }

    return steps;
}

const FogGridStep* StepOf(const FogPlan& plan, FogStep step) {
    for (uint32_t i = 0; i < plan.stepCount; i++) {
        if (plan.steps[i].step == step) {
            return &plan.steps[i];
        }
    }

    return nullptr;
}

/// A plan with one body ahead, from what the frame before kept.
FogPlan PlanOne(const FogSettings& settings, const SceneFrame& frame, const FogKept& before, const FogInputs& more = {}, const PassView& view = SOME_VIEW, const FogValues& values = {}) {
    static const FogBody body = BodyAhead(50.0f);
    FogInputs inputs = more;

    if (inputs.bodies.empty()) {
        inputs.bodies = std::span(&body, 1);
    }

    return PlanFog(settings, frame, view, values, inputs, before);
}

// ---------------------------------------------------------------------------------------------------------------
// The pictures
// ---------------------------------------------------------------------------------------------------------------

void CheckPictures() {
    std::array<PictureDescription, FOG_PICTURES> pictures;
    const FogSettings best;
    const uint64_t cell = 8;

    Expect(DescribeFogPictures(best, 1920, 1080, pictures) == 3 && FogPictureBytes(best, 1920, 1080) == 3 * 240ull * 135 * 192 * cell, "the defaults make the grid and the two kept ones");

    for (uint32_t i = 0; i < 3; i++) {
        const PictureDescription& one = pictures[i];
        Expect(one.width == 240 && one.height == 135 && one.depth == 192 && one.levels == 1 && one.layers == 1, "the size of a picture of the fog");
        Expect(one.format == PictureFormat::RGBA16Float && one.scale == PictureScale::Own && one.bytes == 240ull * 135 * 192 * cell, "the cells of a picture of the fog");
        Expect(one.writer == PASS_FOG_GRID && one.hasNeutral && one.neutral == std::array<float, 4>{}, "who writes a picture of the fog, and its nothing");
    }

    Expect(pictures[0].picture == Picture::FogGrid && !pictures[0].kept && pictures[0].readers == (PASS_FOG_GRID | PASS_FOG_SCREEN | PASS_BLENDED), "the grid and who reads it");
    Expect(pictures[1].picture == Picture::FogGridKeptA && pictures[1].kept && pictures[1].readers == PASS_FOG_GRID, "the first kept picture");
    Expect(pictures[2].picture == Picture::FogGridKeptB && pictures[2].kept && pictures[2].readers == PASS_FOG_GRID, "the second kept picture");
    Expect(DescribeFogPictures(best, 1920, 1080, std::span(pictures).first(2)) == 0, "no picture without room for all");
    Expect(DescribeFogPictures(best, 0, 1080, pictures) == 0 && DescribeFogPictures(best, 1920, 0, pictures) == 0, "no picture for a screen without a size");

    // Off, by either setting: nothing at all.
    FogSettings off;
    off.volumeFog = false;
    FogSettings none;
    none.graphicsComputeEffects = 0;

    for (const FogSettings& settings : { off, none }) {
        Expect(!HasFog(settings) && FogSlices(settings) == 0 && DescribeFogPictures(settings, 1920, 1080, pictures) == 0 && FogPictureBytes(settings, 1920, 1080) == 0, "no picture with the fog off");
        const FogPlan plan = PlanOne(settings, SomeFrame(), {});
        Expect(!plan.drawn && plan.stepCount == 0 && plan.bodyCount == 0 && !plan.kept.holds && !plan.blends, "no step with the fog off");
        Bytes bytes(FOG_GRID_BYTES, UNTOUCHED);
        Expect(!FillFogGrid(SomeFrame(), SOME_VIEW, plan, {}, {}, {}, bytes) && !FillFogScreen(plan, bytes), "no block with the fog off");
        Expect(std::all_of(bytes.begin(), bytes.end(), [](std::byte byte) { return byte == UNTOUCHED; }), "a refused block writes nothing");
        SceneFrame frame = SomeFrame();
        GiveFogGrid(plan, SomeSlots(), {}, frame);
        Expect(frame.frame.fogGrid == frame.blackVolume && frame.fogGridFar > 0.0f, "with the fog off the readers take the flat picture of zeros");
    }

    // The table of the other passes does not know them, and says so with a picture without a size.
    for (const Picture picture : { Picture::FogGrid, Picture::FogGridKeptA, Picture::FogGridKeptB }) {
        const PictureDescription none = DescribePicture(picture, {});
        Expect(none.picture == picture && none.width == 0 && none.height == 0 && none.bytes == 0 && none.name.empty() && none.writer == 0 && none.readers == 0,
            "the table of the other passes gives no picture of the fog");
    }

    // The slices by level, and no blend: one picture.
    const uint32_t slices[] = { 64, 96, 128, 192, 192 };

    for (uint32_t level = 1; level <= 5; level++) {
        FogSettings settings;
        settings.graphicsComputeEffects = level == 5 ? 900 : level;
        settings.blend = FogBlend::Off;
        ExpectOf(FogSlices(settings) == slices[level - 1] && DescribeFogPictures(settings, 1920, 1080, pictures) == 1 && pictures[0].depth == slices[level - 1]
            && FogPictureBytes(settings, 1920, 1080) == 240ull * 135 * slices[level - 1] * cell, "the slices of a level, and one picture without a blend", level);
    }

    // The size: held between the least and the most, and never more than the screen.
    const auto size = [&](uint32_t gridWidth, uint32_t gridHeight, uint32_t width, uint32_t height) {
        FogSettings settings;
        settings.gridWidth = gridWidth;
        settings.gridHeight = gridHeight;
        const uint32_t count = DescribeFogPictures(settings, width, height, pictures);
        const FogPlan plan = PlanOne(settings, [&] { SceneFrame frame = SomeFrame(); frame.frame.width = width; frame.frame.height = height; return frame; }(), {});
        Expect(count == 3 && plan.width == pictures[0].width && plan.height == pictures[0].height && plan.slices == pictures[0].depth, "the plan has the size of the pictures");
        return std::pair(pictures[0].width, pictures[0].height);
    };

    Expect(size(1, 0, 1920, 1080) == std::pair(8u, 8u) && size(100000, 513, 1920, 1080) == std::pair(512u, 512u), "the grid is held between its least and its most");
    Expect(size(240, 135, 1, 1) == std::pair(1u, 1u) && size(240, 135, 7, 3) == std::pair(7u, 3u) && size(240, 135, 239, 1081) == std::pair(239u, 135u), "the grid of a tiny or odd screen");
    Expect(size(160, 90, 1920, 1080) == std::pair(160u, 90u), "the grid of the settings");
}

// ---------------------------------------------------------------------------------------------------------------
// The steps
// ---------------------------------------------------------------------------------------------------------------

void CheckPlan() {
    using enum FogStep;
    const SceneFrame frame = SomeFrame();
    const FogSettings best;
    FogSettings alone;
    alone.blend = FogBlend::Off;

    // Nothing to draw: the grid is cleared and summed all the same, so that its readers find zeros.
    {
        const FogPlan plan = PlanFog(alone, frame, SOME_VIEW, {}, {}, {});
        Expect(plan.drawn && StepsOf(plan) == std::vector{ Clear, Sum } && plan.bodyCount == 0 && !plan.blends && !plan.startsAgain && !plan.moved && !plan.kept.holds, "the steps without a body and without a blend");
        const FogPlan blended = PlanFog(best, frame, SOME_VIEW, {}, {}, {});
        Expect(StepsOf(blended) == std::vector{ Clear, Keep, Sum } && blended.startsAgain && blended.kept.holds, "the steps without a body, first frame of a blend");
    }

    // The frames of a blend, one after the other.
    const FogPlan first = PlanOne(best, frame, {});
    Expect(StepsOf(first) == std::vector{ Clear, Body, Keep, Sum } && first.startsAgain && !first.blends && first.moved, "the first frame keeps and does not blend");
    Expect(first.steps[2].from == Picture::FogGrid && first.steps[2].written == Picture::FogGridKeptA && first.steps[2].program.container.empty(), "the first frame keeps its grid as it is before the sum");
    Expect(first.kept.holds && first.kept.last == 0 && first.kept.width == 240 && first.kept.height == 135 && first.kept.slices == 192 && first.kept.screenWidth == 800
        && first.kept.screenHeight == 400 && first.kept.farEnd == 1000.0f && first.kept.view.tangentAcross == 0.8f && first.kept.view.tangentUp == 0.4f, "what the first frame says it kept");

    const FogPlan second = PlanOne(best, frame, first.kept);
    Expect(StepsOf(second) == std::vector{ Clear, Body, Blend, Keep, Sum } && second.blends && !second.startsAgain && second.kept.last == 1, "the second frame blends");
    Expect(second.steps[2].written == Picture::FogGridKeptB && second.steps[2].from == Picture::FogGridKeptA && !second.steps[2].inPlace
        && second.steps[2].reads == (FOG_READS_GRID | FOG_READS_KEPT) && second.steps[2].blocks == FOG_BLOCK_GRID, "the blend reads the kept picture and writes the other");
    Expect(second.steps[2].program.entry == 2 && second.steps[2].program.stage == Stage::Compute && second.steps[2].groups == std::array<uint32_t, 3>{ 60, 34, 48 }, "the program of the blend and its groups");
    Expect(second.steps[3].from == Picture::FogGridKeptB && second.steps[3].written == Picture::FogGrid, "the blended grid comes back to be summed");

    const FogPlan third = PlanOne(best, frame, second.kept);
    Expect(third.blends && third.steps[2].written == Picture::FogGridKeptA && third.steps[2].from == Picture::FogGridKeptB && third.steps[3].from == Picture::FogGridKeptA && third.kept.last == 0,
        "the kept pictures change roles each frame");

    for (uint32_t i = 0; i < third.stepCount; i++) {
        const FogGridStep& step = third.steps[i];
        // A step never reads through its record the picture it writes.
        Expect(step.step != Blend || (step.written != step.from && step.written != Picture::FogGrid), "the blend writes a third picture");
        Expect((step.step == Clear || step.step == Keep) == step.program.container.empty(), "the steps with a program");
        Expect(step.inPlace == (step.step == Global || step.step == Body || step.step == Lamps || step.step == Sum), "the steps that read what they write");
    }

    // The entry of the blend by setting.
    for (const FogBlend blend : { FogBlend::Plain, FogBlend::Near, FogBlend::NearInDepth }) {
        FogSettings settings;
        settings.blend = blend;
        const FogPlan started = PlanOne(settings, frame, {});
        const FogPlan plan = PlanOne(settings, frame, started.kept);
        Expect(plan.blends && StepOf(plan, Blend) && StepOf(plan, Blend)->program.entry == static_cast<uint32_t>(blend) - 1, "the program of each blend");
    }

    // Start again: asked for, or by itself when what was kept is another grid or the view before is none.
    {
        FogInputs again;
        again.startAgain = true;
        const FogPlan plan = PlanOne(best, frame, second.kept, again);
        Expect(!plan.blends && plan.startsAgain && StepsOf(plan) == std::vector{ Clear, Body, Keep, Sum } && plan.kept.holds && plan.kept.last == 0
            && plan.steps[2].from == Picture::FogGrid && plan.steps[2].written == Picture::FogGridKeptA, "a frame that starts again reads nothing kept");
        Expect(PlanOne(best, frame, plan.kept).blends, "the frame after a start blends again");
    }

    const auto startsAgain = [&](const FogSettings& settings, const SceneFrame& now, const PassView& view, const FogValues& values, const char* what) {
        const FogPlan plan = PlanOne(settings, now, first.kept, {}, view, values);
        Expect(plan.drawn && !plan.blends && plan.startsAgain && !StepOf(plan, Blend), what);
    };

    {
        FogSettings settings = best;
        settings.gridWidth = 239;
        startsAgain(settings, frame, SOME_VIEW, {}, "another width of the grid starts again");
        settings = best;
        settings.gridHeight = 134;
        startsAgain(settings, frame, SOME_VIEW, {}, "another height of the grid starts again");
        settings = best;
        settings.graphicsComputeEffects = 3;
        startsAgain(settings, frame, SOME_VIEW, {}, "other slices start again");
        SceneFrame now = frame;
        now.frame.width = 801;
        startsAgain(best, now, SOME_VIEW, {}, "another width of the screen starts again");
        now = frame;
        now.frame.height = 399;
        startsAgain(best, now, SOME_VIEW, {}, "another height of the screen starts again");
        startsAgain(best, frame, { 0.81f, 0.4f }, {}, "a wider view starts again");
        startsAgain(best, frame, { 0.8f, 0.39f }, {}, "a lower view starts again");
        FogValues values;
        values.farEnd = 999.0f;
        startsAgain(best, frame, SOME_VIEW, values, "another far end starts again");
        now = frame;
        now.frame.previousGroundToView.m[13] = NO_NUMBER;
        startsAgain(best, now, SOME_VIEW, {}, "a view before that is none starts again");
        FogKept wrong = first.kept;
        wrong.last = 2;
        Expect(!PlanOne(best, frame, wrong).blends, "a kept picture that is none starts again");
        // The blend switched off and on again: nothing was kept meanwhile.
        const FogPlan between = PlanOne(alone, frame, first.kept);
        Expect(!between.kept.holds && !PlanOne(best, frame, between.kept).blends, "a frame without a blend keeps nothing");
    }

    // The sum by level, and the groups of the steps over the columns.
    for (uint32_t level = 1; level <= 4; level++) {
        FogSettings settings;
        settings.graphicsComputeEffects = level;
        const FogPlan plan = PlanOne(settings, frame, {});
        const FogGridStep& sum = plan.steps[plan.stepCount - 1];
        ExpectOf(sum.step == Sum && sum.program.entry == 2 * level - 1 && sum.groups == std::array<uint32_t, 3>{ 30, 17, 1 } && sum.inPlace && sum.written == Picture::FogGrid
            && sum.blocks == FOG_BLOCK_GRID && sum.reads == 0, "the sum of a level", level);
    }

    // A body ahead: over the cells it can reach, no more, and those hold it.
    {
        const FogPlan plan = PlanOne(alone, frame, {});
        const FogPlannedBody& body = plan.bodies[0];
        Expect(plan.bodyCount == 1 && body.index == 0 && body.entry == 0, "a box, lit all through, without noise");
        // Its sides are 20 across and 30 up at 45 to 55 from the eye: 0.36 to 0.64 of the width, 0.08 to 0.92 of the height,
        // and the slices of the cube root of 0.045 to 0.055.
        Expect(body.firstCell[0] <= 86 && body.firstCell[0] >= 80 && body.firstCell[0] + body.cells[0] >= 154 && body.firstCell[0] + body.cells[0] <= 160, "the cells of a body across");
        Expect(body.firstCell[1] <= 11 && body.firstCell[1] + body.cells[1] >= 124 && body.firstCell[1] + body.cells[1] <= 135, "the cells of a body up");
        Expect(body.firstCell[2] <= 68 && body.firstCell[2] >= 62 && body.firstCell[2] + body.cells[2] >= 74 && body.firstCell[2] + body.cells[2] <= 80, "the slices of a body");
        const FogGridStep& step = plan.steps[1];
        Expect(step.step == Body && step.body == 0 && step.program.entry == 0 && step.blocks == (FOG_BLOCK_GRID | FOG_BLOCK_BODY) && step.reads == FOG_READS_DITHER, "the step of a body");
        Expect(step.groups == std::array<uint32_t, 3>{ (body.cells[0] + 3) / 4, (body.cells[1] + 3) / 4, (body.cells[2] + 3) / 4 }, "the groups of a body cover its cells");

        // Not culled: the whole grid.
        FogSettings whole = alone;
        whole.cullBodies = false;
        const FogPlan all = PlanOne(whole, frame, {});
        Expect(all.bodyCount == 1 && all.bodies[0].firstCell == std::array<uint32_t, 3>{} && all.bodies[0].cells == std::array<uint32_t, 3>{ 240, 135, 192 }
            && all.steps[1].groups == std::array<uint32_t, 3>{ 60, 34, 48 }, "a body that is not culled runs over the whole grid");
    }

    // The entry of a body: 4 a ball cut by the shadow, 2 with a map of the sun and the setting, 1 with a picture of noise.
    {
        FogBody ball = BodyAhead(50.0f);
        ball.flags = FOG_BODY_CUT_BY_SHADOW | 0x3;
        FogInputs inputs;
        inputs.bodies = std::span(&ball, 1);
        Expect(PlanFog(alone, frame, SOME_VIEW, {}, inputs, {}).bodies[0].entry == 4, "a ball without a map of the sun");
        inputs.sunMaps = 3;
        const FogPlan cut = PlanFog(alone, frame, SOME_VIEW, {}, inputs, {});
        Expect(cut.bodies[0].entry == 6 && cut.steps[1].blocks == (FOG_BLOCK_GRID | FOG_BLOCK_BODY | FOG_BLOCK_SUN_SHADOWS) && cut.steps[1].reads == (FOG_READS_DITHER | FOG_READS_SUN_MAPS),
            "a ball cut by the shadow");
        FogSettings lit = alone;
        lit.bodyShadows = false;
        Expect(PlanFog(lit, frame, SOME_VIEW, {}, inputs, {}).bodies[0].entry == 4, "a ball with the shadows of the bodies off");
        inputs.noise = true;
        const FogPlan noisy = PlanFog(alone, frame, SOME_VIEW, {}, inputs, {});
        Expect(noisy.bodies[0].entry == 7 && noisy.steps[1].reads == (FOG_READS_DITHER | FOG_READS_SUN_MAPS | FOG_READS_NOISE), "a ball with noise");
        const FogBody box = BodyAhead(50.0f);
        inputs.bodies = std::span(&box, 1);
        Expect(PlanFog(alone, frame, SOME_VIEW, {}, inputs, {}).bodies[0].entry == 1, "a box is never cut by the shadow");
    }

    // The bodies that are left out, each between two that are taken.
    {
        const auto taken = [&](const FogBody& body, const FogSettings& settings = FogSettings()) {
            const FogBody bodies[] = { BodyAhead(40.0f), body, BodyAhead(60.0f) };
            FogInputs inputs;
            inputs.bodies = bodies;
            const FogPlan plan = PlanFog(settings, frame, SOME_VIEW, {}, inputs, {});
            Expect(plan.bodyCount >= 2 && plan.bodies[0].index == 0 && plan.bodies[plan.bodyCount - 1].index == 2, "the bodies around one left out are taken");
            return plan.bodyCount == 3;
        };

        FogBody body = BodyAhead(50.0f);
        Expect(taken(body), "a body is taken");
        body.density = 0.0f;
        Expect(!taken(body), "a body without fog is left out");
        body = BodyAhead(50.0f);
        body.size.y = 0.0f;
        Expect(!taken(body), "a body without a size is left out");
        body = BodyAhead(50.0f);
        body.level = 4;
        Expect(!taken(body), "a body of a level above the setting is left out");
        body.level = 3;
        Expect(taken(body), "a body of the level of the setting is taken");
        FogSettings low;
        low.volumeFogLevel = 0;
        Expect(!taken(body, low), "a lower level leaves more out");
        // Behind the eye, with no corner ahead.
        body = BodyAhead(-100.0f);
        Expect(!taken(body), "a body behind the eye is left out");
        FogSettings whole;
        whole.cullBodies = false;
        Expect(taken(body, whole), "not culled, a body behind the eye in reach is run");
        // Beyond the far end.
        body = BodyAhead(1100.0f);
        Expect(!taken(body) && !taken(body, whole), "a body beyond the far end is left out");
        // The far end is a depth, not a distance: a ball 200 wide, 850 to the right and 950 ahead, is 1275 from the eye and
        // still reaches the right edge of a wide view.
        {
            FogBody corner = BodyAhead(950.0f);
            corner.place.y -= 850.0f;
            corner.size = { 200.0f, 200.0f, 200.0f };
            corner.flags = FOG_BODY_CUT_BY_SHADOW;
            const FogBody bodies[] = { corner };
            FogInputs inputs;
            inputs.bodies = bodies;
            const PassView wide = { 0.906f, 0.51f };
            const FogPlan plan = PlanFog({}, frame, wide, {}, inputs, {});
            Expect(plan.bodyCount == 1 && plan.bodies[0].firstCell[0] + plan.bodies[0].cells[0] == 240 && plan.bodies[0].firstCell[0] > 200
                && plan.bodies[0].firstCell[2] + plan.bodies[0].cells[2] == 192, "a body in the far corner of the view is taken");
            Expect(PlanFog(whole, frame, wide, {}, inputs, {}).bodyCount == 1, "not culled, a body in the far corner is taken");
            // On the other side of a narrow view it reaches nothing.
            Expect(PlanFog({}, frame, SOME_VIEW, {}, inputs, {}).bodyCount == 1 && PlanFog({}, frame, { 0.3f, 0.3f }, {}, inputs, {}).bodyCount == 0, "the same body beside a narrow view is left out");
        }

        // Beside the view: 600 to the side at 50 ahead.
        body = BodyAhead(50.0f);
        body.place.y += 600.0f;
        Expect(!taken(body), "a body beside the view is left out");

        // Numbers that are none, one at a time.
        for (uint32_t which = 0; which < 12; which++) {
            for (const float bad : { NO_NUMBER, ENDLESS, -ENDLESS }) {
                body = BodyAhead(50.0f);
                float* const numbers[] = { &body.place.x, &body.size.z, &body.turn[2], &body.density, &body.colour.y, &body.shadeColour.x, &body.sunColour.z, &body.edgePower, &body.topTo,
                    &body.nearLength, &body.farFactor, &body.noiseDrift.x };
                *numbers[which] = bad;
                ExpectOf(!taken(body) && !taken(body, whole), "a body with a number that is none is left out", which);
                Bytes bytes(FOG_BODY_BYTES, UNTOUCHED);
                ExpectOf(!FillFogBody(frame, {}, body, {}, {}, bytes) && bytes[0] == UNTOUCHED, "such a body fills no block", which);
            }
        }

        body = BodyAhead(50.0f);
        body.turn = {};
        Expect(taken(body), "a turn of zeros is no turn");
    }

    // A body round the eye: every column, from the first slice.
    {
        FogBody body = BodyAhead(0.0f);
        body.size = { 400.0f, 400.0f, 400.0f };
        FogInputs inputs;
        inputs.bodies = std::span(&body, 1);
        const FogPlan plan = PlanFog(alone, frame, SOME_VIEW, {}, inputs, {});
        Expect(plan.bodyCount == 1 && plan.bodies[0].firstCell == std::array<uint32_t, 3>{} && plan.bodies[0].cells[0] == 240 && plan.bodies[0].cells[1] == 135, "a body round the eye takes every column");
        // Its far corners are 200 ahead: the slices up to the cube root of a fifth, and not all.
        Expect(plan.bodies[0].cells[2] >= 113 && plan.bodies[0].cells[2] <= 118, "a body round the eye ends at its far side");
        // The eye on its edge.
        body.place.x = 10.0f + 200.0f;
        const FogPlan edge = PlanFog(alone, frame, SOME_VIEW, {}, inputs, {});
        Expect(edge.bodyCount == 1 && edge.bodies[0].firstCell[2] == 0 && edge.bodies[0].cells[0] == 240 && edge.bodies[0].cells[1] == 135, "a body that starts at the eye takes every column");
    }

    // More bodies than the limit: the nearest ones, in the order they were given.
    {
        std::vector<FogBody> bodies;

        for (uint32_t i = 0; i < 90; i++) {
            // Out of order, no two at the same distance.
            const uint32_t place = i * 37 % 90;
            bodies.push_back(BodyAhead(30.0f + 9.0f * static_cast<float>(place)));
            bodies.back().size = { 4.0f, 4.0f, 4.0f };
        }

        const auto indices = [&](uint32_t limit) {
            FogSettings settings;
            settings.maxBodies = limit;
            FogInputs inputs;
            inputs.bodies = bodies;
            inputs.lamps = true;
            const GlobalFog global;
            inputs.globalFogs = std::span(&global, 1);
            const FogPlan started = PlanFog(settings, frame, SOME_VIEW, {}, inputs, {});
            const FogPlan plan = PlanFog(settings, frame, SOME_VIEW, {}, inputs, started.kept);
            Expect(plan.stepCount == plan.bodyCount + 6 && plan.stepCount <= MAX_FOG_STEPS && plan.steps[plan.stepCount - 1].step == Sum, "the steps of a full frame have room");
            std::vector<uint32_t> taken;

            for (uint32_t i = 0; i < plan.bodyCount; i++) {
                taken.push_back(plan.bodies[i].index);
                Expect(plan.steps[2 + i].step == Body && plan.steps[2 + i].body == i, "the steps of the bodies follow their order");
            }

            return taken;
        };

        const auto nearest = [&](uint32_t limit) {
            std::vector<uint32_t> order(bodies.size());

            for (uint32_t i = 0; i < order.size(); i++) {
                order[i] = i;
            }

            std::sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) { return bodies[a].place.x < bodies[b].place.x; });
            order.resize(std::min<size_t>(limit, order.size()));
            std::sort(order.begin(), order.end());
            return order;
        };

        Expect(indices(64) == nearest(64) && indices(1000) == nearest(64), "over the limit the 64 nearest bodies are taken, in their order");
        Expect(indices(5) == nearest(5) && indices(1) == nearest(1), "a lower limit takes the nearest");
        Expect(indices(0).empty(), "a limit of none takes none");
    }

    // The fogs without a body and the lamps: where they stand.
    {
        std::vector<GlobalFog> global(40);
        const FogBody body = BodyAhead(50.0f);
        FogInputs inputs;
        inputs.bodies = std::span(&body, 1);
        inputs.globalFogs = global;
        inputs.lamps = true;
        const FogPlan plan = PlanFog(best, frame, SOME_VIEW, {}, inputs, first.kept);
        Expect(StepsOf(plan) == std::vector{ Clear, Global, Body, Lamps, Blend, Keep, Sum } && plan.globalFogs == MAX_GLOBAL_FOGS, "the order of all the steps");
        Expect(plan.steps[1].program.entry == 0 && plan.steps[1].groups == std::array<uint32_t, 3>{ 30, 17, 192 } && plan.steps[1].reads == (FOG_READS_DITHER | FOG_READS_SUN_RAMP)
            && plan.steps[1].blocks == FOG_BLOCK_GRID, "the step of the fogs without a body");
        Expect(plan.steps[3].program.entry == 0 && plan.steps[3].groups == std::array<uint32_t, 3>{ 30, 17, 192 } && plan.steps[3].reads == (FOG_READS_DITHER | FOG_READS_LAMP_LISTS)
            && plan.steps[3].blocks == (FOG_BLOCK_GRID | FOG_BLOCK_LIGHT_CELLS), "the step of the lamps");
        FogSettings dark = best;
        dark.lamps = false;
        Expect(!StepOf(PlanFog(dark, frame, SOME_VIEW, {}, inputs, {}), Lamps), "no step of the lamps with the setting off");
        inputs.lamps = false;
        Expect(!StepOf(PlanFog(best, frame, SOME_VIEW, {}, inputs, {}), Lamps), "no step of the lamps without their lists");
        inputs = {};
        inputs.lamps = true;
        Expect(!StepOf(PlanFog(best, frame, SOME_VIEW, {}, inputs, {}), Lamps), "no step of the lamps without fog to light");
    }

    // A view that is none: the grid is cleared, nothing else runs and nothing is kept.
    {
        const auto cleared = [&](const SceneFrame& now, const PassView& view, const FogValues& values, const char* what) {
            const FogPlan plan = PlanOne(best, now, first.kept, {}, view, values);
            Expect(plan.drawn && StepsOf(plan) == std::vector{ Clear } && plan.bodyCount == 0 && !plan.kept.holds && !plan.blends && plan.farEnd > 0.0f && std::isfinite(plan.farEnd), what);
            Bytes bytes(FOG_SCREEN_BYTES);
            Expect(FillFogScreen(plan, bytes) && FloatAt(bytes, 8, 0) > 0.0f, "the draw over the screen still has a far end");
        };

        for (const float bad : { NO_NUMBER, ENDLESS }) {
            SceneFrame now = frame;
            now.frame.groundToView.m[5] = bad;
            cleared(now, SOME_VIEW, {}, "a view with a number that is none only clears");
            cleared(frame, { bad, 0.4f }, {}, "a width of the view that is none only clears");
            cleared(frame, { 0.8f, bad }, {}, "a height of the view that is none only clears");
            FogValues values;
            values.farEnd = bad;
            cleared(frame, SOME_VIEW, values, "a far end that is none only clears");
            values = {};
            values.densityScale = bad;
            cleared(frame, SOME_VIEW, values, "a scale that is none only clears");
        }

        FogValues values;
        values.farEnd = 0.0f;
        cleared(frame, SOME_VIEW, values, "a far end of nothing only clears");
        values.farEnd = -5.0f;
        cleared(frame, SOME_VIEW, values, "a far end behind only clears");
        cleared(frame, { 0.0f, 0.4f }, {}, "a view without a width only clears");
        cleared(frame, { 0.8f, -1.0f }, {}, "a view without a height only clears");
    }

    // Tiny and odd screens: every step has a group at least, and no body leaves the grid.
    for (const std::pair<uint32_t, uint32_t> screen : { std::pair(1u, 1u), std::pair(3u, 5u), std::pair(7u, 9u), std::pair(1u, 1081u), std::pair(1921u, 1u), std::pair(801u, 399u) }) {
        SceneFrame now = frame;
        now.frame.width = screen.first;
        now.frame.height = screen.second;
        const FogBody bodies[] = { BodyAhead(50.0f), BodyAhead(0.0f), BodyAhead(300.0f) };
        FogInputs inputs;
        inputs.bodies = bodies;
        const FogPlan started = PlanFog(best, now, SOME_VIEW, {}, inputs, {});
        const FogPlan plan = PlanFog(best, now, SOME_VIEW, {}, inputs, started.kept);
        Expect(plan.drawn && plan.blends && plan.width == std::min(screen.first, 240u) && plan.height == std::min(screen.second, 135u) && plan.bodyCount == 3, "the plan of a tiny screen");

        for (uint32_t i = 0; i < plan.stepCount; i++) {
            const FogGridStep& step = plan.steps[i];
            Expect(step.program.container.empty() || (step.groups[0] >= 1 && step.groups[1] >= 1 && step.groups[2] >= 1), "a step has a group at least");
        }

        for (uint32_t i = 0; i < plan.bodyCount; i++) {
            const FogPlannedBody& body = plan.bodies[i];
            Expect(body.cells[0] >= 1 && body.firstCell[0] + body.cells[0] <= plan.width && body.cells[1] >= 1 && body.firstCell[1] + body.cells[1] <= plan.height
                && body.cells[2] >= 1 && body.firstCell[2] + body.cells[2] <= plan.slices, "a body stays in the grid");
        }
    }
}

// ---------------------------------------------------------------------------------------------------------------
// The blocks
// ---------------------------------------------------------------------------------------------------------------

void CheckBlocks() {
    const SceneFrame frame = SomeFrame();
    const FogSettings best;
    const FogPlan first = PlanOne(best, frame, {});
    const FogPlan second = PlanOne(best, frame, first.kept);
    FogValues values;
    values.lampLobe = 0.25f;
    values.lampStrength = 3.0f;
    const FogMoment moment = { 12.5f, 1024 + 77 };

    // The block of the frame, second frame of a blend.
    {
        const Bytes block = Filled(FOG_GRID_BYTES, [&](std::span<std::byte> to) { return FillFogGrid(frame, SOME_VIEW, second, values, moment, {}, to); }, "the block of the grid");
        // From view space to the world: across is -y, up is z, ahead is x, and the eye at (10, 20, 30) plus the origin.
        Expect(RowIs(block, 4, 0.0f, 0.0f, 1.0f, 110.0f) && RowIs(block, 5, -1.0f, 0.0f, 0.0f, 220.0f) && RowIs(block, 6, 0.0f, 1.0f, 0.0f, 30.0f), "from the view to the world");
        // The view before stood one behind along its depth.
        Expect(RowIs(block, 8, 1.0f, 0.0f, 0.0f, 0.0f) && RowIs(block, 9, 0.0f, 1.0f, 0.0f, 0.0f) && RowIs(block, 10, 0.0f, 0.0f, 1.0f, 1.0f), "from this view to the one before");
        Expect(RowIsNear(block, 16, -0.6f, -0.8f, 0.0f, 0.0f), "the way of the sun in the view");
        Expect(RowIs(block, 17, 1.6f, 0.8f, 1.0f, 0.0f), "the size of the view");
        Expect(RowIs(block, 18, 1000.0f, 0.0f, 192.0f, 77.0f), "the far end, the slices and the number of the frame");
        Expect(RowIs(block, 19, 0.25f, 3.0f, 0.0f, 0.0f), "how the lamps light the fog");
        Expect(RowIs(block, 20, 1.0f / 240.0f, 1.0f / 135.0f, 0.0f, 0.0f), "the size of a cell");
        Expect(WordsAre(block, 21, 239, 134, 191, 0), "the last cells");
        Expect(RowIs(block, 22, 0.0f, 1.0f, 0.0f, 0.0f), "the time of the noise is in the drifts of the bodies");
        Expect(WordsAre(block, 23, 0, 0, 0, 0), "no fog without a body, no limit by column");
        Expect(RowsAreZero(block, 0, 3) && RowsAreZero(block, 7, 7) && RowsAreZero(block, 11, 15) && RowsAreZero(block, 24, FOG_GRID_BYTES / ROW - 1), "the rest of the block of the grid is zeros");

        // A frame that starts again knows no view before; one without a blend does not move its columns.
        const Bytes started = Filled(FOG_GRID_BYTES, [&](std::span<std::byte> to) { return FillFogGrid(frame, SOME_VIEW, first, values, moment, {}, to); }, "the block of a first frame");
        Expect(RowsThatDiffer(block, started) == std::set<size_t>{ 8, 9, 10 } && RowsAreZero(started, 8, 10), "a frame that starts again has no view before");
        FogSettings alone;
        alone.blend = FogBlend::Off;
        const FogPlan plain = PlanOne(alone, frame, {});
        Bytes still(FOG_GRID_BYTES);
        Expect(FillFogGrid(frame, SOME_VIEW, plain, values, moment, {}, still) && RowsThatDiffer(started, still) == std::set<size_t>{ 18 } && RowIs(still, 18, 1000.0f, 0.0f, 192.0f, 0.0f),
            "without a blend the number of the frame is not given");

        // A view before that turned and moved: a place of this view arrives where the view before saw it.
        SceneFrame turned = frame;
        // The view before looked along y from (12, 18, 33): right is x, up is z.
        turned.frame.previousGroundToView.m = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, -12.0f, -33.0f, -18.0f, 1.0f };
        Bytes other(FOG_GRID_BYTES);
        Expect(FillFogGrid(turned, SOME_VIEW, second, values, moment, {}, other), "the block with a view that turned");
        // The place (2, 3, 40) of this view is (50, 18, 33) on the ground: (38, 0, 0) in the view before.
        const auto through = [&](size_t row) { return FloatAt(other, row, 0) * 2.0f + FloatAt(other, row, 1) * 3.0f + FloatAt(other, row, 2) * 40.0f + FloatAt(other, row, 3); };
        Expect(Near(through(8), 38.0f) && Near(through(9), 0.0f) && Near(through(10), 0.0f), "a place of this view in the view before");

        // Far from the origin the two moves nearly cancel: the difference stays whole.
        SceneFrame far = frame;
        far.frame.groundToView.m[14] = -16000.25f;
        far.frame.previousGroundToView = far.frame.groundToView;
        far.frame.previousGroundToView.m[14] = -16000.0f;
        Expect(FillFogGrid(far, SOME_VIEW, second, values, moment, {}, other) && RowIs(other, 10, 0.0f, 0.0f, 1.0f, 0.25f), "the move between two views far from the origin");

        // Numbers that are none where they would spread.
        FogValues bad;
        bad.lampLobe = NO_NUMBER;
        bad.lampStrength = ENDLESS;
        Expect(FillFogGrid(frame, SOME_VIEW, second, bad, { NO_NUMBER, 5 }, {}, other) && RowIs(other, 19, 0.0f, 0.0f, 0.0f, 0.0f) && RowIs(other, 22, 0.0f, 1.0f, 0.0f, 0.0f)
            && RowIs(other, 18, 1000.0f, 0.0f, 192.0f, 5.0f), "a lamp value that is none is 0");
        // A way of the sun that is none.
        for (const float none : { NO_NUMBER, ENDLESS }) {
            SceneFrame dark = frame;
            dark.frame.light.sunDirection.y = none;
            Expect(FillFogGrid(dark, SOME_VIEW, second, values, moment, {}, other) && RowIs(other, 16, 0.0f, 0.0f, 0.0f, 0.0f), "a way of the sun that is none is no way");
        }
        bad = {};
        bad.lampLobe = 5.0f;
        Expect(FillFogGrid(frame, SOME_VIEW, second, bad, moment, {}, other) && FloatAt(other, 19, 0) < 1.0f, "the lobe of the lamps stays under 1");
        // A view wider than any: held.
        Expect(FillFogGrid(frame, { 5000.0f, 1.0e-9f }, second, values, moment, {}, other) && RowIs(other, 17, 2048.0f, 2.0f / 1024.0f, 1.0f, 0.0f), "the width of the view is held");
    }

    // The fogs without a body: given as they are, the count beside them.
    {
        std::vector<GlobalFog> global(40);

        for (uint32_t i = 0; i < global.size(); i++) {
            for (uint32_t row = 0; row < GLOBAL_FOG_ROWS; row++) {
                global[i].rows[row] = { 1000.0f * static_cast<float>(i) + static_cast<float>(row), 0.25f, -3.0f, static_cast<float>(row * 4 + 3) };
            }
        }

        global[1].rows[2][1] = NO_NUMBER;
        global[1].rows[8][3] = -ENDLESS;
        FogInputs inputs;
        inputs.globalFogs = std::span(global).first(3);
        const FogPlan three = PlanFog(best, frame, SOME_VIEW, {}, inputs, {});
        const Bytes block = Filled(FOG_GRID_BYTES, [&](std::span<std::byte> to) { return FillFogGrid(frame, SOME_VIEW, three, values, moment, inputs.globalFogs, to); }, "the block with fogs without a body");
        Expect(WordsAre(block, 23, 3, 0, 0, 0), "the count of the fogs without a body");
        Expect(RowIs(block, 24, 0.0f, 0.25f, -3.0f, 3.0f) && RowIs(block, 24 + 8, 8.0f, 0.25f, -3.0f, 35.0f) && RowIs(block, 24 + 9, 1000.0f, 0.25f, -3.0f, 3.0f)
            && RowIs(block, 24 + 18 + 5, 2005.0f, 0.25f, -3.0f, 23.0f), "the rows of the fogs without a body");
        Expect(RowIs(block, 24 + 9 + 2, 1002.0f, 0.0f, -3.0f, 11.0f) && RowIs(block, 24 + 9 + 8, 1008.0f, 0.25f, -3.0f, 0.0f), "a number that is none in such a fog is 0");
        Expect(RowsAreZero(block, 24 + 27, FOG_GRID_BYTES / ROW - 1), "nothing behind the last fog without a body");

        inputs.globalFogs = global;
        const FogPlan all = PlanFog(best, frame, SOME_VIEW, {}, inputs, {});
        Bytes full(FOG_GRID_BYTES);
        Expect(FillFogGrid(frame, SOME_VIEW, all, values, moment, global, full) && WordsAre(full, 23, 36, 0, 0, 0) && RowIs(full, 24 + 35 * 9 + 8, 35008.0f, 0.25f, -3.0f, 35.0f),
            "no more fogs without a body than the block holds");
        // Fewer given to the fill than the plan saw: no row of another frame is read.
        Expect(FillFogGrid(frame, SOME_VIEW, all, values, moment, std::span(global).first(2), full) && WordsAre(full, 23, 2, 0, 0, 0) && RowsAreZero(full, 24 + 18, FOG_GRID_BYTES / ROW - 1),
            "the fill counts the fogs it is given");
    }

    // The block of a body.
    {
        FogBody body = BodyAhead(50.0f);
        body.colour = { 0.1f, 0.2f, 0.3f };
        body.shadeColour = { 0.4f, 0.5f, 0.6f };
        body.sunColour = { 0.7f, 0.8f, 0.9f };
        body.shadeDensity = 0.75f;
        body.sunLobe = 0.35f;
        body.sunStrength = 1.5f;
        body.edgeShare = 0.2f;
        body.edgePower = 4.0f;
        body.topFrom = 2.5f;
        body.topTo = 6.5f;
        body.topPower = 1.25f;
        body.nearDistance = 7.0f;
        body.nearLength = 8.0f;
        body.nearFloor = 0.125f;
        body.farDistance = 90.0f;
        body.farLength = 30.0f;
        body.farFactor = 0.5f;
        body.noiseDrift = { 1.0f, 2.0f, 3.0f };
        body.noiseSecondDrift = { 4.0f, 5.0f, 6.0f };
        body.noiseScale = 1.75f;
        body.noiseContrast = 1.5f;
        FogPlannedBody planned;
        planned.firstCell = { 5, 6, 7 };
        planned.cells = { 9, 9, 9 };
        FogValues scale;
        scale.densityScale = 0.1f;
        const FogMoment later = { 12.5, 3 };
        const Bytes block = Filled(FOG_BODY_BYTES, [&](std::span<std::byte> to) { return FillFogBody(frame, planned, body, scale, later, to); }, "the block of a body");
        // The middle of the box is 50 ahead: 0 in the box. Its sides are 10 along the depth, 20 across, 30 up.
        Expect(RowIsNear(block, 4, 0.0f, 0.0f, 0.1f, -5.0f) && RowIsNear(block, 5, -0.05f, 0.0f, 0.0f, 0.0f) && RowIsNear(block, 6, 0.0f, 1.0f / 30.0f, 0.0f, 0.0f), "from the view to the box of a body");
        Expect(RowIs(block, 12, 10.0f, 20.0f, 30.0f, 0.0f) && RowIs(block, 14, 0.7f, 0.8f, 0.9f, 0.0f) && RowIs(block, 15, 0.1f, 0.2f, 0.3f, 0.0f) && RowIs(block, 16, 0.4f, 0.5f, 0.6f, 0.0f),
            "the size and the colours of a body");
        Expect(RowIsNear(block, 17, 0.05f, 0.0f, 0.0f, 0.75f) && RowIs(block, 18, 1.0f, 1.0f, 1.0f, 0.0f), "how thick a body is");
        Expect(RowsAreZero(block, 19, 20) && RowIs(block, 21, 0.0f, 0.0f, 0.2f, 4.0f), "a body without noise, and its edge");
        Expect(RowIs(block, 22, 2.5f, 6.5f, 1.25f, 0.0f) && RowIs(block, 23, 7.0f, 8.0f, 0.125f, 0.0f) && RowIs(block, 24, 90.0f, 30.0f, 0.5f, 0.0f) && RowIs(block, 25, 0.35f, 1.5f, 0.0f, 0.0f),
            "the fades of a body and its share of the sun");
        Expect(WordsAre(block, 26, 5, 6, 7, 0) && RowsAreZero(block, 0, 3) && RowsAreZero(block, 7, 11) && RowsAreZero(block, 13, 13), "the first cell of a body, and zeros elsewhere");

        planned.entry = 1;
        Bytes noisy(FOG_BODY_BYTES);
        // The drifts times the time, 12.5: how far each read has gone.
        Expect(FillFogBody(frame, planned, body, scale, later, noisy) && RowsThatDiffer(block, noisy) == std::set<size_t>{ 19, 20, 21 } && RowIs(noisy, 19, 12.5f, 25.0f, 37.5f, 1.75f)
            && RowIs(noisy, 20, 50.0f, 62.5f, 75.0f, 1.75f) && RowIs(noisy, 21, 1.5f, 0.5f, 0.2f, 4.0f), "the noise of a body");
        // The noise repeats every 175 for this body: after a thousand million seconds and a quarter each drift is given
        // from its last whole repeat, to the bit, where a float of that time would have lost the quarter.
        Expect(FillFogBody(frame, planned, body, scale, { 1.0e9 + 0.25, 0 }, noisy) && RowIs(noisy, 19, 125.25f, 75.5f, 25.75f, 1.75f) && RowIs(noisy, 20, 151.0f, 101.25f, 51.5f, 1.75f),
            "the time of the noise never wraps");
        Expect(FillFogBody(frame, planned, body, scale, { static_cast<double>(NO_NUMBER), 0 }, noisy) && RowIs(noisy, 19, 0.0f, 0.0f, 0.0f, 1.75f), "a time that is none is 0");
        {
            FogBody flat = body;
            flat.noiseScale = -2.0f;
            Expect(FillFogBody(frame, planned, flat, scale, later, noisy) && FloatAt(noisy, 19, 3) > 0.0f && FloatAt(noisy, 20, 3) > 0.0f, "the scale of the noise stays above 0");
        }
        planned.entry = 0;

        // Numbers that are numbers and still too much: held where no cell can leave what it can hold.
        {
            FogBody wild = body;
            wild.sunLobe = 1.5f;
            wild.sunStrength = 1.0e9f;
            wild.topPower = 0.0f;
            wild.edgePower = 0.0f;
            wild.density = 1.0e8f;
            wild.shadeDensity = 7.0f;
            wild.colour = { 1.0e6f, -4.0f, 0.5f };
            wild.shadeColour = { -1.0f, 1.0e30f, 2.0f };
            wild.sunColour = { 3.0e38f, 0.25f, -0.0f };
            Bytes held(FOG_BODY_BYTES);
            Expect(FillFogBody(frame, planned, wild, scale, later, held) && RowIs(held, 25, 0.99f, 16.0f, 0.0f, 0.0f) && RowIs(held, 22, 2.5f, 6.5f, 1.0f / 64.0f, 0.0f)
                && FloatAt(held, 21, 3) == 1.0f / 64.0f && RowIs(held, 17, 10.0f, 0.0f, 0.0f, 1.0f), "the lobe, the powers and the density of a body are held");
            Expect(RowIs(held, 15, 1024.0f, 0.0f, 0.5f, 0.0f) && RowIs(held, 16, 0.0f, 1024.0f, 2.0f, 0.0f) && RowIs(held, 14, 1024.0f, 0.25f, 0.0f, 0.0f), "the colours of a body are held");
            // A colour as the files have them goes through as it is.
            wild = body;
            wild.sunColour = { 97.0f, 131.0f, 155.0f };
            wild.shadeColour = { 35.0f, 40.0f, 76.0f };
            Expect(FillFogBody(frame, planned, wild, scale, later, held) && RowIs(held, 14, 97.0f, 131.0f, 155.0f, 0.0f) && RowIs(held, 16, 35.0f, 40.0f, 76.0f, 0.0f), "a colour of a file is not held");
            wild = body;
            wild.sunLobe = -0.5f;
            wild.sunStrength = -2.0f;
            wild.topPower = -3.0f;
            wild.edgePower = -1.0f;
            wild.shadeDensity = -1.0f;
            Expect(FillFogBody(frame, planned, wild, scale, later, held) && RowIs(held, 25, 0.0f, 0.0f, 0.0f, 0.0f) && FloatAt(held, 22, 2) == 1.0f / 64.0f && FloatAt(held, 21, 3) == 1.0f / 64.0f
                && FloatAt(held, 17, 3) == 0.0f, "numbers of a body under 0 are held");
            wild = body;
            wild.topPower = 1000.0f;
            wild.edgePower = 1000.0f;
            Expect(FillFogBody(frame, planned, wild, scale, later, held) && FloatAt(held, 22, 2) == 64.0f && FloatAt(held, 21, 3) == 64.0f, "the powers of a body are held from above");
        }

        planned.entry = 1;

        // Turned a quarter round the height: its first side now lies across.
        body.turn = { 0.0f, 0.0f, std::sqrt(0.5f), std::sqrt(0.5f) };
        Bytes turned(FOG_BODY_BYTES);
        Expect(FillFogBody(frame, planned, body, scale, later, turned) && RowIsNear(turned, 4, -0.1f, 0.0f, 0.0f, 0.0f) && RowIsNear(turned, 5, 0.0f, 0.0f, -0.05f, 2.5f), "a body that is turned");
        // A turn that is not of length 1 is the same turn.
        body.turn = { 0.0f, 0.0f, 3.0f, 3.0f };
        Bytes long_(FOG_BODY_BYTES);
        Expect(FillFogBody(frame, planned, body, scale, later, long_) && RowIsNear(long_, 4, -0.1f, 0.0f, 0.0f, 0.0f) && RowIsNear(long_, 5, 0.0f, 0.0f, -0.05f, 2.5f), "a long turn is brought back");
        body.turn = { 0.0f, 0.0f, 0.0f, 1.0f };
        FogValues thin;
        thin.densityScale = 0.0f;
        Bytes none(FOG_BODY_BYTES, UNTOUCHED);
        Expect(!FillFogBody(frame, planned, body, thin, later, none) && none[0] == UNTOUCHED, "a body without fog fills no block");
    }

    // The block of the draw over the screen.
    {
        const Bytes block = Filled(FOG_SCREEN_BYTES, [&](std::span<std::byte> to) { return FillFogScreen(second, to); }, "the block of the fog over the screen");
        Expect(RowIs(block, 8, 1000.0f, 0.0f, 0.0f, 0.0f) && RowsAreZero(block, 0, 7), "the far end for the draw over the screen");
    }
}

// ---------------------------------------------------------------------------------------------------------------
// The records
// ---------------------------------------------------------------------------------------------------------------

/// The registers a record names: the blocks that are not the unread one, the pictures that are not the black one.
std::set<uint32_t> Named(const Bytes& record, uint32_t black) {
    std::set<uint32_t> named;

    for (uint32_t block = 0; block < RECORD_BLOCK_ADDRESSES; block++) {
        if (AddressAt(record, block * 8) != UNREAD) {
            named.insert(block);
        }
    }

    for (uint32_t image = 0; image < RECORD_IMAGES; image++) {
        if (ImageAt(record, image) != black) {
            named.insert(100 + image);
        }
    }

    return named;
}

/// A plan with every kind of step, second frame of a blend, and the body cut by the shadow with noise.
FogPlan FullPlan(const SceneFrame& frame, uint32_t before) {
    static const FogBody body = [] { FogBody ball = BodyAhead(50.0f); ball.flags = FOG_BODY_CUT_BY_SHADOW; return ball; }();
    static const GlobalFog global;
    FogInputs inputs;
    inputs.bodies = std::span(&body, 1);
    inputs.globalFogs = std::span(&global, 1);
    inputs.sunMaps = 4;
    inputs.lamps = true;
    inputs.noise = true;
    FogKept kept = PlanFog({}, frame, SOME_VIEW, {}, inputs, {}).kept;
    kept.last = before;
    return PlanFog({}, frame, SOME_VIEW, {}, inputs, kept);
}

void CheckRecords() {
    using enum FogStep;
    const SceneFrame frame = SomeFrame();
    const FogSlots slots = SomeSlots();
    const FogPlan plan = FullPlan(frame, 0);
    Expect(StepsOf(plan) == std::vector{ Clear, Global, Body, Lamps, Blend, Keep, Sum }, "a plan with every step");

    const auto record = [&](const FogPlan& of, FogStep step) {
        const FogGridStep* found = StepOf(of, step);
        return found ? Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillFogStepRecord(frame, slots, SOME_BLOCKS, *found, to); }, "the record of a step") : Bytes(RECORD_BYTES);
    };

    {
        const Bytes global = record(plan, Global);
        Expect(Named(global, frame.black) == std::set<uint32_t>{ 0, 103, 108 } && AddressAt(global, 0) == 0x2000 && ImageAt(global, 3) == 73 && ImageAt(global, 8) == 75
            && SamplerAt(global, 2) == 31 && SamplerAt(global, 1) == frame.frame.clampSampler, "the record of the fogs without a body");

        const Bytes body = record(plan, Body);
        Expect(Named(body, frame.black) == std::set<uint32_t>{ 0, 1, 2, 102, 103, 105 } && AddressAt(body, 0) == 0x2000 && AddressAt(body, 8) == 0x3000 && AddressAt(body, 16) == 0x4000,
            "the blocks of a body's record");
        Expect(ImageAt(body, 2) == 74 && ImageAt(body, 3) == 73 && ImageAt(body, 5) == frame.shadowMaps && SamplerAt(body, 2) == 31 && SamplerAt(body, 3) == 32
            && SamplerAt(body, 5) == frame.shadowSampler, "the pictures of a body's record");

        const Bytes lamps = record(plan, Lamps);
        Expect(Named(lamps, frame.black) == std::set<uint32_t>{ 0, 2, 103 } && AddressAt(lamps, 16) == 0x5000 && ImageAt(lamps, 3) == 73, "the record of the lamps");

        const Bytes blend = record(plan, Blend);
        Expect(Named(blend, frame.black) == std::set<uint32_t>{ 0, 101, 102 } && ImageAt(blend, 1) == 70 && ImageAt(blend, 2) == 71 && SamplerAt(blend, 1) == frame.frame.clampSampler,
            "the record of the blend reads the grid and the first kept picture");
        Expect(ImageAt(record(FullPlan(frame, 1), Blend), 2) == 72, "the record of the next blend reads the other kept picture");

        const Bytes sum = record(plan, Sum);
        Expect(Named(sum, frame.black) == std::set<uint32_t>{ 0 }, "the record of the sum");

        // No record names the picture its step writes: that one is bound apart.
        for (uint32_t i = 0; i < plan.stepCount; i++) {
            Bytes bytes(RECORD_BYTES, UNTOUCHED);
            const bool filled = FillFogStepRecord(frame, slots, SOME_BLOCKS, plan.steps[i], bytes);
            Expect(filled == !plan.steps[i].program.container.empty() && (filled || bytes[0] == UNTOUCHED), "a step without a program has no record");
            const uint32_t written = plan.steps[i].written == Picture::FogGrid ? slots.grid : plan.steps[i].written == Picture::FogGridKeptA ? slots.keptA : slots.keptB;

            for (uint32_t image = 0; filled && image < RECORD_IMAGES; image++) {
                Expect(ImageAt(bytes, image) != written, "a record does not name the picture its step writes");
            }
        }
    }

    // A plain box without noise names neither maps nor noise.
    {
        FogSettings alone;
        alone.blend = FogBlend::Off;
        const FogPlan plain = PlanOne(alone, frame, {});
        Expect(Named(record(plain, Body), frame.black) == std::set<uint32_t>{ 0, 1, 103 }, "the record of a plain box");
    }

    // The draw over the screen.
    {
        for (uint32_t filter = 0; filter < 4; filter++) {
            FogSettings settings;
            settings.screenFilter = static_cast<FogScreenFilter>(filter);
            const ProgramPair programs = FogScreenPrograms(settings);
            ExpectOf(programs.pixel.entry == filter && programs.pixel.stage == Stage::Pixel && programs.vertex.entry == 0 && programs.vertex.stage == Stage::Vertex
                && programs.pixel.container != programs.vertex.container, "the programs of the fog over the screen", filter);
        }

        const Bytes pixel = Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillFogScreenPixelRecord(frame, slots, 0x6000, UNREAD, to); }, "the pixel record of the fog over the screen");
        Expect(Named(pixel, frame.black) == std::set<uint32_t>{ 1, 100, 116 } && AddressAt(pixel, 8) == 0x6000 && ImageAt(pixel, 0) == frame.viewDepth && ImageAt(pixel, 16) == 70
            && SamplerAt(pixel, 0) == frame.nearestSampler && SamplerAt(pixel, 13) == frame.frame.clampSampler, "what the fog over the screen reads");
        const Bytes vertex = Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillFogScreenVertexRecord(UNREAD, to); }, "the vertex record of the fog over the screen");
        Expect(Named(vertex, 0).empty(), "the vertex stage of the fog over the screen reads nothing");
    }

    // The grid for the blended things.
    {
        SceneFrame given = frame;
        FogValues values;
        values.farEnd = 640.0f;
        const FogPlan drawn = PlanOne({}, frame, {}, {}, SOME_VIEW, values);
        GiveFogGrid(drawn, slots, values, given);
        Expect(given.frame.fogGrid == 70 && given.fogGridFar == 640.0f, "the blended things read the grid of the plan");
    }

    // A lamp that lights the fog: the lamp of the colours, and one mark.
    {
        Lamp lamp;
        lamp.place = { 15.0f, 22.0f, 31.0f };
        lamp.colour = { 1.0f, 0.5f, 0.25f };
        lamp.start = 2.0f;
        lamp.end = 9.0f;
        Bytes plain(LAMP_BYTES);
        Expect(FillLamp(frame, lamp, plain), "a lamp");
        const Bytes marked = Filled(LAMP_BYTES, [&](std::span<std::byte> to) { return FillFogLamp(frame, lamp, to); }, "a lamp that lights the fog");
        Expect(RowsThatDiffer(plain, marked) == std::set<size_t>{ 11 } && WordAt(marked, 11 * ROW + 8) == (WordAt(plain, 11 * ROW + 8) | 2) && WordAt(marked, 11 * ROW) == WordAt(plain, 11 * ROW),
            "the mark of a lamp that lights the fog");
    }
}

// ---------------------------------------------------------------------------------------------------------------
// The bodies of a file
// ---------------------------------------------------------------------------------------------------------------

void CheckFile() {
    // Parts whose every number says where it stood.
    const auto part = [](size_t size, float base) {
        Bytes bytes(size);

        for (size_t i = 0; i < size / 4; i++) {
            const float number = base + static_cast<float>(i);
            std::memcpy(bytes.data() + i * 4, &number, sizeof(number));
        }

        return bytes;
    };

    const auto word = [](Bytes& bytes, size_t at, uint32_t value) { std::memcpy(bytes.data() + at, &value, sizeof(value)); };
    Bytes first = part(FOG_FILE_BODY_BYTES, 1000.0f);
    Bytes more = part(FOG_FILE_MORE_BYTES, 2000.0f);
    Bytes second = part(FOG_FILE_SECOND_BYTES, 3000.0f);
    word(first, 88, 0x10);
    word(first, 96, 2);
    word(first, 100, 4242);
    word(more, 68, 4243);
    word(second, 76, 4244);
    const Vector3 origin = { 100.0f, 200.0f, 300.0f };
    const auto is = [](const Vector3& v, float x, float y, float z) { return v.x == x && v.y == y && v.z == z; };
    uint32_t number = 0;
    Expect(FogBodyNumber(first, number) && number == 4242 && FogMoreNumber(more, number) && number == 4243 && FogSecondNumber(second, number) && number == 4244, "the numbers that join the parts");
    Expect(!FogBodyNumber(std::span(first).first(103), number) && !FogMoreNumber(std::span(more).first(95), number) && !FogSecondNumber(std::span(second).first(175), number),
        "a part that is too short has no number");

    FogBody body;
    Expect(ReadFogBody(first, more, second, origin, body), "a body of three parts");
    Expect(is(body.colour, 1000.0f, 1001.0f, 1002.0f) && body.density == 1003.0f && is(body.place, 907.0f, 808.0f, 709.0f) && body.turn == std::array<float, 4>{ 1011.0f, 1012.0f, 1013.0f, 1014.0f }
        && body.flags == 0x10 && body.level == 2, "the first part of a body");
    Expect(is(body.size, 2001.0f, 2002.0f, 2003.0f) && body.noiseScale == 2004.0f && is(body.noiseDrift, 2005.0f, 2006.0f, 2007.0f) && is(body.noiseSecondDrift, 2008.0f, 2009.0f, 2010.0f),
        "the part of more of a body");
    Expect(is(body.sunColour, 3000.0f, 3001.0f, 3002.0f) && body.sunLobe == 3003.0f && body.sunStrength == 3004.0f && body.shadeDensity == 3006.0f && body.noiseContrast == 3007.0f
        && is(body.shadeColour, 3011.0f, 3012.0f, 3013.0f), "the light of the second part of a body");
    Expect(body.topFrom == 3014.0f && body.topTo == 3015.0f && body.topPower == 3016.0f && body.edgeShare == 3017.0f && body.edgePower == FOG_BALL_EDGE_POWER && body.nearDistance == 3020.0f
        && body.nearLength == 3021.0f && body.nearFloor == 3022.0f && body.farDistance == 3024.0f && body.farLength == 3025.0f && body.farFactor == 3026.0f, "the fades of the second part of a body");

    // The power of the edge comes from the shape, whatever the number behind the share: the block has it with the density scale
    // measured with it.
    {
        const SceneFrame frame = SomeFrame();
        FogPlannedBody planned;
        Bytes block(FOG_BODY_BYTES);

        for (const float value : { 0.3f, 5.0f, 12.0f }) {
            Bytes other = second;
            std::memcpy(other.data() + 18 * 4, &value, sizeof(value));
            Bytes box = first;
            word(box, 88, 0x3);
            Expect(ReadFogBody(first, more, other, origin, body) && body.edgePower == FOG_BALL_EDGE_POWER, "the edge of a ball");
            Expect(ReadFogBody(box, more, other, origin, body) && body.edgePower == FOG_BOX_EDGE_POWER, "the edge of a box");
            body.density = 0.5f;
            Expect(FillFogBody(frame, planned, body, {}, {}, block) && FloatAt(block, 21, 3) == 2.5f && FloatAt(block, 17, 0) == 0.5f * 0.07f, "the edge and the density of a box in its block");
        }
    }

    // The first part alone: its radii for a size, the defaults for the rest.
    const FogBody defaults;
    Expect(ReadFogBody(first, {}, {}, origin, body) && is(body.size, 1015.0f, 1015.0f, 1016.0f) && is(body.shadeColour, 1000.0f, 1001.0f, 1002.0f) && body.shadeDensity == defaults.shadeDensity
        && body.sunStrength == defaults.sunStrength && body.edgeShare == defaults.edgeShare && body.topFrom == defaults.topFrom && body.farFactor == defaults.farFactor
        && body.noiseScale == defaults.noiseScale, "a body of one part");

    // A part that is too short: no body.
    Expect(!ReadFogBody(std::span(first).first(103), more, second, origin, body) && body.density == 0.0f && body.flags == 0, "a first part that is too short");
    Expect(!ReadFogBody(first, std::span(more).first(95), second, origin, body) && body.density == 0.0f, "a part of more that is too short");
    Expect(!ReadFogBody(first, more, std::span(second).first(175), origin, body) && body.density == 0.0f, "a second part that is too short");
}

// ---------------------------------------------------------------------------------------------------------------
// With a player's files
// ---------------------------------------------------------------------------------------------------------------

struct Wanted {
    ProgramName program;
    /// What it may read, as Reads::places has it; and what it must read.
    std::set<uint32_t> may;
    std::set<uint32_t> must;
    /// The step of the lamps: it reads the two lists.
    bool lamps = false;
    const char* what = "";
};

bool SameName(std::string_view a, const std::string& b) {
    return std::ranges::equal(a, b, [](char x, char y) { return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y)); });
}

} // namespace

uint32_t RunFogChecks() {
    g_failures = 0;
    CheckPictures();
    CheckPlan();
    CheckBlocks();
    CheckRecords();
    CheckFile();
    return g_failures;
}

uint32_t RunFogFolderChecks(const std::filesystem::path& folder, const Validator& validator) {
    namespace fs = std::filesystem;
    using enum FogStep;

    g_failures = 0;

    const SceneFrame frame = SomeFrame();
    const FogSlots slots = SomeSlots();
    std::vector<Wanted> wanted;
    const auto with = [](std::set<uint32_t> a, const std::set<uint32_t>& b) { a.insert(b.begin(), b.end()); return a; };
    // The pictures the programs name and nothing switched on reads are given the black one; the samplers are always given.
    const std::set<uint32_t> spare = { 106, 107, 109, 110, 111, 200, 201, 202, 203, 204, 205 };

    const auto record = [&](const FogGridStep& step) {
        Bytes bytes(RECORD_BYTES);
        FillFogStepRecord(frame, slots, SOME_BLOCKS, step, bytes);
        return Named(bytes, frame.black);
    };

    // Every entry a plan can name for a body: by its shape, the maps of the sun and the noise.
    for (uint32_t entry = 0; entry < 8; entry++) {
        FogBody body = BodyAhead(50.0f);
        body.flags = entry & 4 ? FOG_BODY_CUT_BY_SHADOW : 0;
        FogInputs inputs;
        inputs.bodies = std::span(&body, 1);
        inputs.sunMaps = entry & 2 ? 4 : 0;
        inputs.noise = (entry & 1) != 0;
        const FogPlan plan = PlanFog({}, frame, SOME_VIEW, {}, inputs, {});
        const FogGridStep* step = StepOf(plan, Body);

        // A box is never cut: its entries with the shadow are not planned.
        if (!step || step->program.entry != entry) {
            Expect((entry & 6) == 2, "every entry of a body but those of a box in the shadow is planned");
            continue;
        }

        std::set<uint32_t> must = { 0, 1 };

        if (entry & 2) {
            must.insert({ 2, 105 });
        }

        if (entry & 1) {
            must.insert(102);
        }

        wanted.push_back({ step->program, with(record(*step), spare), must, false, "a program of a body" });
    }

    {
        const FogPlan plan = FullPlan(frame, 0);
        wanted.push_back({ StepOf(plan, Global)->program, with(record(*StepOf(plan, Global)), spare), { 0 }, false, "the program of the fogs without a body" });
        wanted.push_back({ StepOf(plan, Lamps)->program, with(record(*StepOf(plan, Lamps)), spare), { 0, 2 }, true, "the program of the lamps" });

        for (const FogBlend blend : { FogBlend::Plain, FogBlend::Near, FogBlend::NearInDepth }) {
            FogSettings settings;
            settings.blend = blend;
            const FogPlan blended = PlanOne(settings, frame, PlanOne(settings, frame, {}).kept);
            wanted.push_back({ StepOf(blended, Blend)->program, with(record(*StepOf(blended, Blend)), spare), { 0, 101, 102 }, false, "a program of the blend" });
        }

        for (uint32_t level = 1; level <= 4; level++) {
            FogSettings settings;
            settings.graphicsComputeEffects = level;
            const FogPlan summed = PlanOne(settings, frame, {});
            wanted.push_back({ StepOf(summed, Sum)->program, with(record(*StepOf(summed, Sum)), spare), {}, false, "a program of the sum" });
        }

        for (uint32_t filter = 0; filter < 4; filter++) {
            FogSettings settings;
            settings.screenFilter = static_cast<FogScreenFilter>(filter);
            Bytes pixel(RECORD_BYTES);
            FillFogScreenPixelRecord(frame, slots, 0x6000, UNREAD, pixel);
            wanted.push_back({ FogScreenPrograms(settings).pixel, with(Named(pixel, frame.black), { 200, 213 }), { 1, 100, 116, 213 }, false, "a pixel program of the fog over the screen" });
        }

        wanted.push_back({ FogScreenPrograms({}).vertex, {}, {}, false, "the vertex program of the fog over the screen" });
    }

    std::set<std::pair<std::string_view, uint32_t>> found;
    std::set<uint32_t> capabilities;
    uint32_t checked = 0;
    std::error_code error;

    for (const fs::directory_entry& entry : fs::recursive_directory_iterator(folder, error)) {
        const std::string name = entry.path().stem().string();

        if (!entry.is_regular_file() || entry.path().extension() != ".bls" || std::ranges::none_of(wanted, [&](const Wanted& one) { return SameName(one.program.container, name); })) {
            continue;
        }

        const Bytes bytes = ReadFile(entry.path());
        Container container;

        if (!container.Open(bytes, nullptr)) {
            continue;
        }

        for (const Wanted& one : wanted) {
            const std::pair<std::string_view, uint32_t> key = { one.program.container, static_cast<uint32_t>(one.program.stage) * 100000 + one.program.entry };

            if (!SameName(one.program.container, name) || one.program.stage != container.ProgramStage() || found.count(key)) {
                continue;
            }

            found.insert(key);

            std::vector<std::byte> program;
            Translation translation;
            std::string message;
            const bool read = container.Present(one.program.entry) && container.Program(one.program.entry, program, nullptr);
            Expect(read, one.what);

            if (!read) {
                printf("       the folder has no entry %u of %s\n", one.program.entry, name.c_str());
                continue;
            }

            // A compute program has no draw to number its record by.
            TranslateOptions options;

            if (one.program.stage == Stage::Compute) {
                options.form = RecordForm::Numbered;
                Translation refused;
                Expect(!Translate(program, {}, refused, nullptr), "a compute program is refused with a record numbered by the draw");
            }

            const bool translated = Translate(program, options, translation, &message) && translation.stage == one.program.stage;
            const bool right = translated && translation.readsRecords != (one.may.empty() && one.must.empty() && one.program.stage == Stage::Vertex);
            Expect(right, "a program of the fog translates, for its stage, and reads its record");

            if (!right) {
                printf("       %s %u: %s\n", name.c_str(), one.program.entry, message.c_str());
                continue;
            }

            Expect(!validator.Available() || validator.Validate(translation.spirv, message), "a program of the fog is valid once translated");
            const Reads reads = ReadsOf(translation.spirv, one.program.stage);
            const bool within = std::includes(one.may.begin(), one.may.end(), reads.places.begin(), reads.places.end())
                && std::includes(reads.places.begin(), reads.places.end(), one.must.begin(), one.must.end());
            Expect(within, one.what);

            if (!within) {
                printf("       %s %u reads:", name.c_str(), one.program.entry);

                for (const uint32_t place : reads.places) {
                    printf(" %u", place);
                }

                printf("\n");
            }

            Expect(one.lamps == (reads.bindings.count(LAMPS_BINDING) && reads.bindings.count(LAMP_INDICES_BINDING)), "the lists of the lamps are read by their step alone");
            capabilities.insert(reads.capabilities.begin(), reads.capabilities.end());
            checked++;
        }
    }

    for (const Wanted& one : wanted) {
        if (!found.count({ one.program.container, static_cast<uint32_t>(one.program.stage) * 100000 + one.program.entry })) {
            g_failures++;
            printf("wrong: fog: the folder has no %s file %.*s\n", StageName(one.program.stage), static_cast<int>(one.program.container.size()), one.program.container.data());
        }
    }

    Expect(checked == wanted.size() && wanted.size() == 6 + 1 + 1 + 3 + 4 + 4 + 1, "every program of the fog is checked");
    printf("fog programs of the folder: %u checked; capabilities:", checked);

    for (const uint32_t capability : capabilities) {
        printf(" %u", capability);
    }

    printf("\n");
    return g_failures;
}

} // namespace ModernProgramsTest
