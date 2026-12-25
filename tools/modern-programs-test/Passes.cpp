// The checks of the passes over the screen that need no file and no graphics device: the pictures by setting, the order of
// the draws of the occlusion, the places of what the blocks hold, written here a second time as rows, and the records.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <map>
#include <set>
#include <vector>
#include "engine/graphics/device/modern-programs/Building.h"
#include "engine/graphics/device/modern-programs/Container.h"
#include "engine/graphics/device/modern-programs/Ground.h"
#include "engine/graphics/device/modern-programs/Model.h"
#include "engine/graphics/device/modern-programs/Passes.h"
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
        printf("wrong: passes: %s\n", what);
    }
}

void ExpectOf(bool right, const char* what, uint32_t of) {
    if (!right) {
        g_failures++;
        printf("wrong: passes: %s (%u)\n", what, of);
    }
}

constexpr std::byte UNTOUCHED{ 0xA5 };
constexpr uint64_t UNREAD = 0x1000;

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

PassSettings AllOff() {
    PassSettings settings;
    settings.ssao = 0;
    settings.shadowMaps = 0;
    settings.localLights = false;
    settings.depthReadLater = false;
    return settings;
}

/// Slots that all differ, and from those of SomeFrame.
PassSlots SomeSlots() {
    PassSlots slots;
    slots.normals = 40;
    slots.occlusion = 41;
    slots.halfDepth = { 42, 43, 44, 45 };

    for (uint32_t i = 0; i < OCCLUSION_LAYERS; i++) {
        for (uint32_t level = 0; level + 1 < OCCLUSION_DEPTH_LEVELS; level++) {
            slots.halfDepthLevel[i][level] = 50 + i * 3 + level;
        }
    }

    slots.workA = 62;
    slots.workB = 63;
    slots.layers = 64;
    slots.importanceA = 65;
    slots.importanceB = 66;
    slots.mirrorSampler = 30;
    return slots;
}

std::set<Picture> Made(const PassSettings& settings, uint32_t width, uint32_t height) {
    std::array<PictureDescription, PICTURES> pictures;
    const uint32_t count = DescribePictures(settings, width, height, pictures);
    std::set<Picture> made;

    for (uint32_t i = 0; i < count; i++) {
        made.insert(pictures[i].picture);
    }

    return made;
}

void CheckPictures() {
    std::array<PictureDescription, PICTURES> pictures;

    Expect(!NeedsPrepass(AllOff(), 1920, 1080) && !NeedsShadowMask(AllOff(), 1920, 1080), "nothing is needed with everything off");
    Expect(DescribePictures(AllOff(), 1920, 1080, pictures) == 0 && PictureBytes(AllOff(), 1920, 1080) == 0, "no picture with everything off");

    // The defaults: all but the motion.
    const PassSettings best;
    const uint32_t count = DescribePictures(best, 1920, 1080, pictures);
    Expect(count == PICTURES - 1, "the defaults make every picture but the motion");
    Expect(DescribePictures(best, 1920, 1080, std::span(pictures).first(PICTURES - 1)) == 0, "no picture without room for all");
    Expect(DescribePictures(best, 0, 1080, pictures) == 0 && DescribePictures(best, 1920, 0, pictures) == 0, "no picture for a screen without a size");

    std::map<Picture, PictureDescription> by;

    for (uint32_t i = 0; i < count; i++) {
        Expect(i == 0 || pictures[i - 1].picture < pictures[i].picture, "the pictures come in their order");
        by[pictures[i].picture] = pictures[i];
    }

    const uint64_t screen = 1920ull * 1080;
    const uint64_t half = 960ull * 540;
    const uint64_t halfLevels = half + 480 * 270 + 240 * 135 + 120 * 67;
    Expect(by[Picture::LinearDepth].bytes == screen * 4 && by[Picture::LinearDepth].format == PictureFormat::R32Float, "the linear depth");
    Expect(by[Picture::LinearDepth].neutral[0] == 6000.0f && by[Picture::LinearDepth].hasNeutral, "the linear depth of nothing");
    Expect(by[Picture::LinearDepth].writer == PASS_PREPASS && by[Picture::LinearDepth].readers == (PASS_OCCLUSION | PASS_SHADOW_MASK | PASS_LIGHT_IMAGE | PASS_LATER),
        "who reads the linear depth");
    Expect(by[Picture::Normals].bytes == screen * 4 && by[Picture::Normals].neutral == std::array<float, 4>{ 0.5f, 0.5f, 0.0f, 0.0f }, "the normals");
    Expect(by[Picture::HalfDepth2].bytes == halfLevels * 2 && by[Picture::HalfDepth2].levels == 4 && by[Picture::HalfDepth2].width == 960 && !by[Picture::HalfDepth2].hasNeutral,
        "a half depth and its levels");
    Expect(by[Picture::OcclusionWorkB].bytes == half * 2 && by[Picture::OcclusionLayers].bytes == half * 2 * 4 && by[Picture::OcclusionLayers].layers == 4, "the work pictures");
    Expect(by[Picture::OcclusionImportanceA].width == 480 && by[Picture::OcclusionImportanceA].height == 270 && by[Picture::OcclusionImportanceA].bytes == 480 * 270, "the importance");
    Expect(by[Picture::Occlusion].bytes == screen && by[Picture::Occlusion].neutral[0] == 1.0f && by[Picture::Occlusion].readers == PASS_SHADOW_MASK, "the occlusion");
    Expect(by[Picture::ShadowMask].bytes == screen * 4 && by[Picture::ShadowMask].neutral == std::array<float, 4>{ 1.0f, 1.0f, 1.0f, 1.0f } && by[Picture::ShadowMask].readers == PASS_COLOURS,
        "the mask");
    Expect(by[Picture::LightImage].bytes == screen * 8 && by[Picture::LightImage].neutral[0] == 0.0f && by[Picture::LightImage].writer == PASS_LIGHT_IMAGE, "the light image");

    // Who writes and who reads each picture, all of them.
    constexpr uint32_t ALONE = PASS_OCCLUSION;
    constexpr std::array<std::pair<uint32_t, uint32_t>, PICTURES> PASSES = { {
        { PASS_PREPASS, PASS_OCCLUSION | PASS_SHADOW_MASK | PASS_LIGHT_IMAGE | PASS_LATER },
        { PASS_PREPASS, PASS_OCCLUSION | PASS_SHADOW_MASK | PASS_LIGHT_IMAGE },
        { PASS_PREPASS, 0 },
        { PASS_OCCLUSION, ALONE }, { PASS_OCCLUSION, ALONE }, { PASS_OCCLUSION, ALONE }, { PASS_OCCLUSION, ALONE },
        { PASS_OCCLUSION, ALONE }, { PASS_OCCLUSION, ALONE }, { PASS_OCCLUSION, ALONE }, { PASS_OCCLUSION, ALONE }, { PASS_OCCLUSION, ALONE },
        { PASS_OCCLUSION, PASS_SHADOW_MASK },
        { PASS_SHADOW_MASK, PASS_COLOURS },
        { PASS_LIGHT_IMAGE, PASS_COLOURS },
    } };

    for (uint32_t i = 0; i < PICTURES; i++) {
        const PictureDescription one = DescribePicture(static_cast<Picture>(i), best);
        ExpectOf(one.picture == static_cast<Picture>(i) && one.writer == PASSES[i].first && one.readers == PASSES[i].second, "who writes and who reads a picture", i);
    }

    uint64_t sum = 0;

    for (uint32_t i = 0; i < count; i++) {
        sum += pictures[i].bytes;
    }

    Expect(PictureBytes(best, 1920, 1080) == sum && sum == screen * 21 + halfLevels * 8 + half * 12 + 2 * 480 * 270, "the bytes of all pictures");

    // Sizes that are odd round up, level after level down.
    DescribePictures(best, 1281, 721, pictures);

    for (const PictureDescription& picture : pictures) {
        if (picture.picture == Picture::HalfDepth0) {
            Expect(picture.width == 641 && picture.height == 361 && picture.bytes == 2ull * (641 * 361 + 320 * 180 + 160 * 90 + 80 * 45), "the half of an odd size");
        } else if (picture.picture == Picture::OcclusionImportanceB) {
            Expect(picture.width == 321 && picture.height == 181, "the quarter of an odd size");
        }
    }

    Expect(ScaledSize(1, PictureScale::Quarter) == 1 && ScaledSize(5, PictureScale::Half) == 3 && ScaledSize(5, PictureScale::Quarter) == 2, "sizes round up");

    // Each setting alone.
    PassSettings settings = AllOff();
    settings.localLights = true;
    Expect(Made(settings, 64, 64) == std::set<Picture>{ Picture::LinearDepth, Picture::Normals, Picture::LightImage }, "the pictures of the local lights alone");
    settings.lightFormat = LightImageFormat::Packed;
    Expect(PictureBytes(settings, 64, 64) == 64 * 64 * 12 && DescribePicture(Picture::LightImage, settings).format == PictureFormat::B10G11R11Float, "the packed light image");

    settings = AllOff();
    settings.shadowMaps = 1;
    Expect(Made(settings, 64, 64) == std::set<Picture>{ Picture::LinearDepth, Picture::Normals, Picture::ShadowMask }, "the pictures of the shadow alone");

    // A later reader of the depth asks for the prepass by itself, and the normals come with it.
    PassSettings later = AllOff();
    later.depthReadLater = true;
    Expect(NeedsPrepass(later, 64, 64) && !NeedsShadowMask(later, 64, 64), "a later reader of the depth needs the prepass and no mask");
    Expect(Made(later, 64, 64) == std::set<Picture>{ Picture::LinearDepth, Picture::Normals } && PictureBytes(later, 64, 64) == 64 * 64 * 8, "the pictures of a later reader of the depth alone");

    // Under the smallest size the occlusion is off, in everything that has a size.
    PassSettings alone = AllOff();
    alone.ssao = 4;
    std::array<OcclusionDraw, MAX_OCCLUSION_DRAWS> draws;
    SceneFrame small = SomeFrame();
    Bytes bytes(SHADOW_MASK_BYTES);
    SunShadows noMaps;

    for (const auto& [width, height] : { std::pair<uint32_t, uint32_t>{ 14, 14 }, { 14, 3 }, { 1, 14 }, { 1, 1 } }) {
        small.frame.width = width;
        small.frame.height = height;
        ExpectOf(Made(alone, width, height).empty() && !NeedsPrepass(alone, width, height) && !NeedsShadowMask(alone, width, height), "no occlusion on a screen too small", width);
        ExpectOf(PlanOcclusion(alone, width, height, draws) == 0 && !FillOcclusion(small, { 1.0f, 1.0f }, alone, {}, 0, bytes), "no plan and no block of the occlusion on a screen too small", width);
        ExpectOf(FillShadowMask(small, alone, noMaps, bytes) && WordAt(bytes, 144 * ROW) == 0, "the mask reads no occlusion on a screen too small", width);
        ExpectOf(Made(best, width, height) == std::set<Picture>{ Picture::LinearDepth, Picture::Normals, Picture::ShadowMask, Picture::LightImage }, "the other pictures on a screen too small", width);
    }

    for (const auto& [width, height] : { std::pair<uint32_t, uint32_t>{ 15, 1 }, { 1, 15 }, { 16, 16 } }) {
        small.frame.width = width;
        small.frame.height = height;
        ExpectOf(Made(alone, width, height).count(Picture::HalfDepth3) == 1 && NeedsPrepass(alone, width, height) && NeedsShadowMask(alone, width, height), "the occlusion from the smallest size on", width);
        ExpectOf(PlanOcclusion(alone, width, height, draws) != 0 && FillOcclusion(small, { 1.0f, 1.0f }, alone, {}, 0, bytes), "the plan and the block from the smallest size on", width);
        ExpectOf(FillShadowMask(small, alone, noMaps, bytes) && WordAt(bytes, 144 * ROW) == 1, "the mask reads the occlusion from the smallest size on", width);
    }

    Expect(SMALLEST_OCCLUSION_SIDE == 15, "the smallest size is the one the header names");
    DescribePictures(alone, 15, 1, pictures);
    Expect(pictures[2].picture == Picture::HalfDepth0 && pictures[2].width == 8 && pictures[2].width >> (pictures[2].levels - 1) == 1, "the last level of a half depth exists at the smallest size");
    settings.motion = true;
    Expect(Made(settings, 64, 64).count(Picture::Motion) == 1, "the motion with its switch");
    Expect(Made([] { PassSettings off = AllOff(); off.motion = true; return off; }(), 64, 64).empty(), "no motion without a prepass");

    settings = AllOff();
    settings.ssao = 1;
    settings.ssaoBlur = 0;
    Expect(Made(settings, 64, 64) == std::set<Picture>{ Picture::LinearDepth, Picture::Normals, Picture::HalfDepth0, Picture::HalfDepth1, Picture::HalfDepth2, Picture::HalfDepth3,
               Picture::OcclusionLayers, Picture::Occlusion, Picture::ShadowMask },
        "the pictures of the cheapest occlusion");
    settings.ssaoBlur = 1;
    Expect(Made(settings, 64, 64).count(Picture::OcclusionWorkA) == 1 && Made(settings, 64, 64).count(Picture::OcclusionWorkB) == 0, "one work picture for one smoothing");
    settings.ssaoBlur = 7;
    Expect(Made(settings, 64, 64).count(Picture::OcclusionWorkB) == 1 && Made(settings, 64, 64).count(Picture::OcclusionImportanceA) == 0, "two work pictures at most");
    settings.ssao = 9;
    settings.ssaoBlur = 0;
    Expect(Made(settings, 64, 64).count(Picture::OcclusionImportanceB) == 1 && Made(settings, 64, 64).count(Picture::OcclusionWorkA) == 1, "a level past the last is the last");

    // The switches of the kinds change no picture.
    settings = PassSettings();
    settings.prepassGround = settings.prepassBuildings = settings.prepassModels = false;
    Expect(PictureBytes(settings, 640, 480) == PictureBytes(PassSettings(), 640, 480), "a kind left out frees no picture");
}

/// What a draw reads of the pictures of the occlusion, as its record says: the slots of SomeSlots back to pictures.
std::set<std::pair<Picture, uint32_t>> ReadPictures(const OcclusionDraw& draw, bool adaptive) {
    std::set<std::pair<Picture, uint32_t>> reads;
    constexpr uint32_t ALL = UINT32_MAX;
    constexpr Picture HALF[] = { Picture::HalfDepth0, Picture::HalfDepth1, Picture::HalfDepth2, Picture::HalfDepth3 };

    switch (draw.step) {
        case OcclusionStep::Depths:
            break;
        case OcclusionStep::DepthLevel:
            for (const Picture half : HALF) {
                reads.insert({ half, draw.level - 1 });
            }

            break;
        case OcclusionStep::Base:
            reads.insert({ HALF[draw.quarter], ALL });
            break;
        case OcclusionStep::Layer:
            reads.insert({ HALF[draw.quarter], ALL });

            if (adaptive) {
                reads.insert({ Picture::OcclusionImportanceA, 0 });
                reads.insert({ Picture::OcclusionLayers, ALL });
            }

            break;
        case OcclusionStep::Importance:
        case OcclusionStep::Apply:
            reads.insert({ Picture::OcclusionLayers, ALL });
            break;
        case OcclusionStep::ImportanceSpread:
            reads.insert({ Picture::OcclusionImportanceA, 0 });
            break;
        case OcclusionStep::ImportanceSum:
            reads.insert({ Picture::OcclusionImportanceB, 0 });
            break;
        case OcclusionStep::Blur:
            reads.insert({ draw.from, 0 });
            break;
    }

    return reads;
}

void CheckPlan() {
    std::array<OcclusionDraw, MAX_OCCLUSION_DRAWS> draws;
    PassSettings settings;

    Expect(PlanOcclusion(AllOff(), 1920, 1080, draws) == 0, "no draw with everything off");
    Expect(PlanOcclusion(settings, 1920, 1080, std::span(draws).first(MAX_OCCLUSION_DRAWS - 1)) == 0, "no plan without room for all");
    Expect(PlanOcclusion(settings, 0, 1080, draws) == 0, "no plan for a screen without a size");
    Expect(PlanOcclusion(settings, 1920, 1080, draws) == MAX_OCCLUSION_DRAWS, "the longest plan fills the room");

    constexpr const char* LAYER_FILES[] = { "assao_generateq0", "assao_generateq1", "assao_generateq2", "assao_generateq3" };

    for (uint32_t level = 1; level <= 4; level++) {
        for (uint32_t blurs = 0; blurs <= 2; blurs++) {
            settings.ssao = level;
            settings.ssaoBlur = blurs;
            const bool adaptive = level == 4;
            const uint32_t smoothed = adaptive ? std::max(blurs, 1u) : blurs;
            const uint32_t count = PlanOcclusion(settings, 1281, 721, draws);
            const uint32_t of = level * 10 + blurs;
            ExpectOf(count == 4 + (adaptive ? 7 : 0) + 4 * (1 + smoothed) + 1, "the number of draws", of);

            // What is whole: a level of a half depth, a work picture, a layer.
            std::set<std::tuple<Picture, uint32_t, uint32_t>> written;
            const std::set<Picture> made = Made(settings, 1281, 721);
            uint32_t layers = 0;

            for (uint32_t i = 0; i < count; i++) {
                const OcclusionDraw& draw = draws[i];
                ExpectOf(draw.programs.vertex == ProgramName{ "assao", 0, Stage::Vertex } && draw.programs.pixel.entry == 0 && draw.programs.pixel.stage == Stage::Pixel, "the programs of a draw", of);
                ExpectOf(draw.targetCount == (draw.step == OcclusionStep::Depths || draw.step == OcclusionStep::DepthLevel ? 4u : 1u), "the targets of a draw", of);

                for (const auto& [picture, part] : ReadPictures(draw, adaptive)) {
                    bool whole = true;

                    if (picture == Picture::OcclusionLayers) {
                        // The adaptive level reads the four it made first.
                        for (uint32_t layer = 0; layer < 4; layer++) {
                            whole = whole && written.count({ picture, 0, layer });
                        }
                    } else if (part == UINT32_MAX) {
                        for (uint32_t depthLevel = 0; depthLevel < OCCLUSION_DEPTH_LEVELS; depthLevel++) {
                            whole = whole && written.count({ picture, depthLevel, 0 });
                        }
                    } else {
                        whole = written.count({ picture, part, 0 });
                    }

                    ExpectOf(whole, "a draw reads what was written before it", of);

                    for (uint32_t target = 0; target < draw.targetCount; target++) {
                        const bool levels = picture >= Picture::HalfDepth0 && picture <= Picture::HalfDepth3;
                        const bool same = draw.targets[target].picture == picture && (!levels || part == UINT32_MAX || draw.targets[target].level == part);
                        ExpectOf(!same, "a draw does not read its target", of);
                    }
                }

                for (uint32_t target = 0; target < draw.targetCount; target++) {
                    const PictureTarget& to = draw.targets[target];
                    ExpectOf(made.count(to.picture) == 1, "a target is a picture of the settings", of);
                    const uint32_t scale = to.picture == Picture::Occlusion ? 0 : to.picture == Picture::OcclusionImportanceA || to.picture == Picture::OcclusionImportanceB ? 2 : 1;
                    const uint32_t width = std::max(ScaledSize(1281, static_cast<PictureScale>(scale)) >> to.level, 1u);
                    const uint32_t height = std::max(ScaledSize(721, static_cast<PictureScale>(scale)) >> to.level, 1u);
                    ExpectOf(draw.width == width && draw.height == height, "a draw has the size of its target", of);
                    written.insert({ to.picture, to.level, to.layer });
                }

                if (draw.step == OcclusionStep::Layer) {
                    ExpectOf(draw.programs.pixel.container == LAYER_FILES[level - 1] && draw.quarter == layers && draw.readsCount == adaptive, "the program of a quarter", of);
                    layers++;
                }

                ExpectOf(draw.writesCount == (draw.step == OcclusionStep::ImportanceSum), "who writes the count", of);
            }

            ExpectOf(layers == 4 && draws[0].step == OcclusionStep::Depths && draws[count - 1].step == OcclusionStep::Apply && draws[count - 1].targets[0].picture == Picture::Occlusion,
                "the plan starts with the depths and ends with the whole picture", of);

            for (uint32_t layer = 0; layer < 4; layer++) {
                ExpectOf(written.count({ Picture::OcclusionLayers, 0, layer }) == 1, "every layer is written", of);
            }
        }
    }
}

void CheckOcclusionBlock() {
    SceneFrame frame = SomeFrame();
    const PassView view = { 0.75f, 0.5f };
    PassSettings settings;
    settings.ssao = 3;
    OcclusionValues values;
    values.radius = 2.0f;
    values.multiplier = 1.5f;
    values.strength = 2.0f;
    values.power = 1.25f;
    values.clamp = 0.875f;
    values.fadeFrom = 40.0f;
    values.fadeTo = 240.0f;
    values.horizon = 0.125f;
    values.sharpness = 0.75f;
    values.detail = 0.25f;

    const Bytes block = Filled(OCCLUSION_BYTES, [&](std::span<std::byte> to) { return FillOcclusion(frame, view, settings, values, 3, to); }, "the block of a quarter");
    Expect(RowIs(block, 0, 1.0f / 800, 1.0f / 400, 1.0f / 400, 1.0f / 200), "the sizes of a pixel");
    Expect(RowIs(block, 1, 0.0f, 0.0f, 0.75f, 0.5f), "the tangents");
    Expect(RowIs(block, 2, 1.5f, -1.0f, -0.75f, 0.5f), "from the screen to the view");
    Expect(WordsAre(block, 3, 1, 1, WordAt(block, 3 * ROW + 8), WordAt(block, 3 * ROW + 12)) && FloatAt(block, 3, 2) == 1.0f / 800 && FloatAt(block, 3, 3) == 1.0f / 400, "the pixel of the quarter");
    Expect(RowIs(block, 4, 2.0f / 800, 2.0f / 400, 0.5f / 800, 0.5f / 400), "two pixels");
    Expect(RowIs(block, 5, 2.0f, 3.0f, 1.25f, 0.875f), "the radius, the strength, the power and the clamp");
    Expect(RowIsNear(block, 6, -1.0f / 200, 1.2f, 0.125f, 1.0f / (2.0f * 1.2f / 0.5f)), "the fade");
    Expect(RowIs(block, 7, 0.9992f, -0.5f, 0.0f, 0.0f), "no adaptive numbers under the last level");
    Expect(FloatAt(block, 8, 0) == 0.25f && WordAt(block, 8 * ROW + 4) == 3 && FloatAt(block, 8, 2) == 1.0f / 200 && FloatAt(block, 8, 3) == 1.0f / 100, "the edges and the quarter");
    // Quarter 3, second turn: 288 degrees, scaled by 1.091. The signs are what the programs multiply by.
    Expect(RowIsNear(block, 10, 0.337137f, 1.037603f, 1.037603f, -0.337137f), "a turn with its signs");

    // An odd size: the quarter picture is the half of the half, rounded up twice.
    SceneFrame odd = frame;
    odd.frame.width = 1281;
    odd.frame.height = 721;
    Bytes oddBlock(OCCLUSION_BYTES);
    Expect(FillOcclusion(odd, view, settings, values, 0, oddBlock) && FloatAt(oddBlock, 8, 2) == 1.0f / 321 && FloatAt(oddBlock, 8, 3) == 1.0f / 181 && FloatAt(oddBlock, 0, 2) == 1.0f / 641, "the quarter picture of an odd size");
    Expect(RowIs(block, 14, 2.0f, -1.0f, 0.25f, 0.0f), "the normals are read as they were written");

    // The turns are rotations times a scale near 1, and no two quarters have the same.
    std::set<float> seen;

    for (uint32_t quarter = 0; quarter < 4; quarter++) {
        Bytes one(OCCLUSION_BYTES);
        Expect(FillOcclusion(frame, view, settings, values, quarter, one), "the block of each quarter");
        Expect(WordAt(one, 3 * ROW) == quarter % 2 && WordAt(one, 3 * ROW + 4) == quarter / 2 && WordAt(one, 8 * ROW + 4) == quarter, "the number of each quarter");

        for (uint32_t turn = 0; turn < 5; turn++) {
            const float a = FloatAt(one, 9 + turn, 0);
            const float b = FloatAt(one, 9 + turn, 1);
            const float scale = std::sqrt(a * a + b * b);
            Expect(scale > 0.85f && scale < 1.15f && Near(FloatAt(one, 9 + turn, 2), b) && Near(FloatAt(one, 9 + turn, 3), -a), "a turn is a rotation and a scale");
            seen.insert(a);
        }
    }

    Expect(seen.size() == 20, "twenty different turns");

    settings.ssao = 4;
    Bytes adaptive(OCCLUSION_BYTES);
    Expect(FillOcclusion(frame, view, settings, values, 0, adaptive), "the block of the adaptive level");
    Expect(Near(FloatAt(adaptive, 7, 2), 9.0f / (200.0f * 100.0f * 255.0f)) && FloatAt(adaptive, 7, 3) == 0.45f, "the mean and the share of the adaptive level");
    Expect(RowsThatDiffer(adaptive, [&] { Bytes other(OCCLUSION_BYTES); settings.ssao = 3; FillOcclusion(frame, view, settings, values, 0, other); return other; }()) == std::set<size_t>{ 7 },
        "the level changes one row");

    // Numbers that divide.
    values.radius = 0.0f;
    values.fadeTo = values.fadeFrom;
    values.multiplier = 100.0f;
    Bytes trapped(OCCLUSION_BYTES);
    Expect(FillOcclusion(frame, view, settings, values, 0, trapped), "the block with numbers that divide");
    bool finite = true;

    for (size_t row = 0; row < OCCLUSION_BYTES / ROW; row++) {
        for (size_t number = 0; number < 4; number++) {
            finite = finite && (row == 3 || row == 8 || std::isfinite(FloatAt(trapped, row, number)));
        }
    }

    Expect(finite && FloatAt(trapped, 5, 1) == 10.0f, "no number of the block is infinite, and the strength is held");

    Bytes untouched(OCCLUSION_BYTES, UNTOUCHED);
    Expect(!FillOcclusion(frame, view, settings, values, 4, untouched) && untouched[0] == UNTOUCHED, "no fifth quarter");
    frame.frame.width = 0;
    Expect(!FillOcclusion(frame, view, settings, values, 0, untouched) && untouched[0] == UNTOUCHED, "no block for a screen without a size");
}

void CheckOcclusionRecords() {
    const SceneFrame frame = SomeFrame();
    const PassSlots slots = SomeSlots();
    std::array<OcclusionDraw, MAX_OCCLUSION_DRAWS> draws;
    const uint32_t count = PlanOcclusion(PassSettings(), 640, 360, draws);
    std::map<OcclusionStep, uint32_t> seen;

    for (uint32_t i = 0; i < count; i++) {
        const OcclusionDraw& draw = draws[i];
        const uint64_t block = 0x2000 + draw.quarter * 0x100;
        const Bytes record = Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillOcclusionRecord(frame, slots, draw, block, UNREAD, to); }, "the record of a draw");
        Expect(AddressAt(record, 0) == block && AddressAt(record, 8) == UNREAD, "the block of a draw");
        Expect(SamplerAt(record, 0) == 19 && SamplerAt(record, 1) == 9 && SamplerAt(record, 2) == 30, "the three samplers of the occlusion");
        seen[draw.step]++;

        switch (draw.step) {
            case OcclusionStep::Depths:
                Expect(ImageAt(record, 0) == 18, "the depths read the linear depth");
                break;
            case OcclusionStep::DepthLevel:
                Expect(ImageAt(record, 0) == 50 + draw.level - 1 && ImageAt(record, 3) == 59 + draw.level - 1, "a level reads the level before, alone");
                break;
            case OcclusionStep::Base:
            case OcclusionStep::Layer:
                Expect(ImageAt(record, 0) == 42 + draw.quarter && ImageAt(record, 1) == 40 && ImageAt(record, 3) == 65 && ImageAt(record, 4) == 64, "a quarter reads its half depth and the normals");
                break;
            case OcclusionStep::Importance:
            case OcclusionStep::Apply:
                Expect(ImageAt(record, 4) == 64, "the layers are read as one picture");
                break;
            case OcclusionStep::ImportanceSpread:
                Expect(ImageAt(record, 3) == 65, "the importance is smoothed from A");
                break;
            case OcclusionStep::ImportanceSum:
                Expect(ImageAt(record, 3) == 66, "then from B");
                break;
            case OcclusionStep::Blur:
                Expect(ImageAt(record, 2) == (draw.from == Picture::OcclusionWorkA ? 62u : 63u), "a smoothing reads the other work picture");
                break;
        }
    }

    Expect(seen.size() == 9 && seen[OcclusionStep::Blur] == 8 && seen[OcclusionStep::DepthLevel] == 3, "every step has a record");

    OcclusionDraw wrong;
    wrong.step = OcclusionStep::DepthLevel;
    wrong.level = 0;
    Bytes untouched(RECORD_BYTES, UNTOUCHED);
    Expect(!FillOcclusionRecord(frame, slots, wrong, 0, UNREAD, untouched) && untouched[0] == UNTOUCHED, "level 0 is made from no level");
}

void CheckMask() {
    const SceneFrame frame = SomeFrame();
    const PassSlots slots = SomeSlots();

    Expect(ShadowMaskPrograms().vertex == ProgramName{ "shadowmask", 0, Stage::Vertex } && ShadowMaskPrograms().pixel == ProgramName{ "shadowmask", 0, Stage::Pixel }, "the programs of the mask");

    const PassView tangents = ViewOf(frame.frame.viewToClip);
    Expect(Near(tangents.tangentAcross, 1.0f / 1.5f) && Near(tangents.tangentUp, 1.0f / 2.5f), "the tangents of a matrix");
    Matrix flipped = frame.frame.viewToClip;
    flipped.m[5] = -2.5f;
    flipped.m[0] = 0.0f;
    Expect(Near(ViewOf(flipped).tangentUp, 1.0f / 2.5f) && ViewOf(flipped).tangentAcross == 1.0f, "a matrix that flips, or has no width, divides by nothing");

    PassSettings settings;
    SunShadows shadows;
    shadows.count = 3;
    shadows.size = 1024.0f;

    for (uint32_t i = 0; i < 3; i++) {
        // To the map: x of the ground across, y down, z the depth, each with its own scale.
        shadows.maps[i].toMap.m = { 0.5f + i, 0.0f, 0.0f, 0.0f, 0.0f, 0.25f, 0.0f, 0.0f, 0.0f, 0.0f, 0.125f, 0.0f, 1.0f, 2.0f, 3.0f, 1.0f };
        shadows.maps[i].farthest = 20.0f * (i + 1);
    }

    const Bytes block = Filled(SHADOW_MASK_BYTES, [&](std::span<std::byte> to) { return FillShadowMask(frame, settings, shadows, to); }, "the block of the mask");
    Bytes direct(SUN_SHADOWS_BYTES);
    Expect(FillSunShadows(frame, shadows, direct) && std::equal(direct.begin(), direct.end(), block.begin()), "the maps are laid as for those that read them directly");
    // The view of SomeFrame: x is forward, so the x of the ground is the z of the view.
    Expect(Near(FloatAt(block, 6, 2), 1.5f) && FloatAt(block, 5, 0) == 20.0f && FloatAt(block, 11, 0) == 40.0f && FloatAt(block, 5, 1) == 1024.0f, "a map of the mask");
    Expect(WordAt(block, 46 * ROW) == 3 && FloatAt(block, 142, 0) == 1.0f && WordAt(block, 142 * ROW + 4) == 1 && WordAt(block, 142 * ROW + 8) == 0, "the maps are read at full strength");
    // The sun of SomeFrame travels along (0, 0.6, -0.8): right is -y, up is z.
    Expect(RowIsNear(block, 143, -0.6f, -0.8f, 0.0f, 0.0f), "the way of the sun in view space");
    Expect(WordsAre(block, 144, 1, 0, 1, 0) && WordsAre(block, 145, 5, 0, 0, 0), "the switches and the points");

    settings.shadowMaps = 1;
    settings.shadowBlendCascades = false;
    settings.ssao = 0;
    Bytes fewer(SHADOW_MASK_BYTES);
    Expect(FillShadowMask(frame, settings, shadows, fewer), "the block with one map");
    Expect(WordAt(fewer, 46 * ROW) == 1 && WordAt(fewer, 142 * ROW + 4) == 1 && RowsAreZero(fewer, 6, 29), "the settings bound the maps");
    Expect(WordsAre(fewer, 144, 0, 0, 0, 0), "no occlusion and no mixing when switched off");
    settings.shadowBlendCascades = true;
    Expect(FillShadowMask(frame, settings, shadows, fewer) && WordsAre(fewer, 144, 0, 0, 1, 0), "the mixing alone");
    settings.shadowBlendCascades = false;
    settings.ssao = 1;
    Expect(FillShadowMask(frame, settings, shadows, fewer) && WordsAre(fewer, 144, 1, 0, 0, 0), "the occlusion alone");

    // Without maps: the switch is off, whoever says so.
    settings.shadowMaps = 0;
    Bytes none(SHADOW_MASK_BYTES);
    Expect(FillShadowMask(frame, settings, shadows, none) && WordAt(none, 142 * ROW + 4) == 0 && RowsAreZero(none, 0, 29), "no map with the settings at 0");
    settings.shadowMaps = 4;
    shadows.count = 0;
    shadows.size = 0.0f;
    Expect(FillShadowMask(frame, settings, shadows, none) && WordAt(none, 142 * ROW + 4) == 0 && std::isfinite(FloatAt(none, 30, 0)), "no map when none is given, and no division by its size");
    shadows.count = 9;
    shadows.size = 512.0f;
    Expect(FillShadowMask(frame, settings, shadows, none) && WordAt(none, 46 * ROW) == 4, "four maps at most");

    const Bytes clouds = Filled(SHADOW_MASK_CLOUDS_BYTES, [](std::span<std::byte> to) { return FillShadowMaskClouds(to); }, "the block of the clouds");
    Expect(RowsAreZero(clouds, 0, 4), "no cloud");

    const Bytes view = Filled(SHADOW_MASK_VIEW_BYTES, [](std::span<std::byte> to) { return FillShadowMaskView({ 0.75f, 0.5f }, to); }, "the view of the mask");
    Expect(RowIs(view, 0, 0.75f, 0.0f, 0.0f, 0.0f) && RowIs(view, 1, 0.0f, 0.5f, 0.0f, 0.0f) && RowIs(view, 2, 0.0f, 0.0f, 0.0f, 1.0f) && RowIs(view, 3, 0.0f, 0.0f, 0.0f, 1.0f), "the corners of the view");

    const ShadowMaskBlocks blocks = { 0x3000, 0x4000, 0x5000, UNREAD };
    const Bytes pixel = Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillShadowMaskPixelRecord(frame, slots, blocks, to); }, "the pixel record of the mask");
    Expect(AddressAt(pixel, 8) == 0x3000 && AddressAt(pixel, 16) == 0x4000 && AddressAt(pixel, 0) == UNREAD, "the blocks of the mask");
    Expect(ImageAt(pixel, 0) == 40 && ImageAt(pixel, 1) == 18 && ImageAt(pixel, 2) == 41 && ImageAt(pixel, 3) == 20 && ImageAt(pixel, 4) == 15 && ImageAt(pixel, 5) == 10 && ImageAt(pixel, 9) == 10,
        "the pictures of the mask");
    Expect(SamplerAt(pixel, 0) == 19 && SamplerAt(pixel, 1) == 16 && SamplerAt(pixel, 2) == 8, "the samplers of the mask");
    const Bytes vertex = Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillShadowMaskVertexRecord(blocks, to); }, "the vertex record of the mask");
    Expect(AddressAt(vertex, 8) == 0x5000 && AddressAt(vertex, 0) == UNREAD, "the view of the mask in its record");
}

void CheckLamps() {
    const SceneFrame frame = SomeFrame();
    const PassSlots slots = SomeSlots();

    Expect(LightImagePrograms().vertex == ProgramName{ "lightbuffer", 0, Stage::Vertex } && LightImagePrograms().pixel == ProgramName{ "lightbufferomni", 0, Stage::Pixel }, "the programs of a lamp");

    const PassView view = { 1.0f, 0.5f };
    PlacedLamp placed;
    Lamp lamp;
    // The eye of SomeFrame is at (10, 20, 30) and looks along x: 20 in front of it.
    lamp.place = { 30.0f, 20.0f, 30.0f };
    lamp.colour = { 2.0f, 1.0f, 0.5f };
    lamp.start = 1.0f;
    lamp.end = 5.0f;

    Expect(PlaceLamp(frame, view, lamp, placed) == LampOnScreen::Drawn, "a lamp in front is drawn");
    Expect(Near(placed.place.x, 0.0f) && Near(placed.place.y, 0.0f) && Near(placed.place.z, 20.0f), "its place in view space");
    Expect(Near(placed.rectangle[0], -1.0f / 3) && Near(placed.rectangle[2], 1.0f / 3) && Near(placed.rectangle[1], -2.0f / 3) && Near(placed.rectangle[3], 2.0f / 3), "the rectangle around its ball");

    // To the left by 10: right is -y.
    lamp.place = { 30.0f, 30.0f, 30.0f };
    Expect(PlaceLamp(frame, view, lamp, placed) == LampOnScreen::Drawn && Near(placed.place.x, -10.0f), "a lamp to the left");
    Expect(Near(placed.rectangle[0], -1.0f) && Near(placed.rectangle[2], -5.0f / 25) && placed.rectangle[0] < placed.rectangle[2], "its rectangle is on the left and held in the picture");

    // To the right by 6 and up by 4, with a reach of 1: the near side of its ball gives the far edges of the rectangle, the
    // far side the edges toward the centre.
    Lamp corner = lamp;
    corner.place = { 30.0f, 14.0f, 34.0f };
    corner.start = 0.5f;
    corner.end = 1.0f;
    Expect(PlaceLamp(frame, view, corner, placed) == LampOnScreen::Drawn && Near(placed.place.x, 6.0f) && Near(placed.place.y, 4.0f), "a lamp to the right and above");
    Expect(Near(placed.rectangle[0], 5.0f / 21) && Near(placed.rectangle[2], 7.0f / 19) && Near(placed.rectangle[1], 2.0f * 3 / 21) && Near(placed.rectangle[3], 2.0f * 5 / 19), "its rectangle, from both sides of its ball");

    // Numbers that are none.
    const float none = std::numeric_limits<float>::quiet_NaN();
    const float endless = std::numeric_limits<float>::infinity();
    Bytes refused(LIGHT_IMAGE_LAMP_BYTES);

    for (uint32_t which = 0; which < 6; which++) {
        Lamp bad = lamp;
        bad.place.x = which == 0 ? none : bad.place.x;
        bad.place.z = which == 1 ? endless : bad.place.z;
        bad.start = which == 2 ? none : bad.start;
        bad.end = which == 3 ? none : which == 4 ? endless : which == 5 ? 0.0f : bad.end;
        PlacedLamp badPlaced;
        ExpectOf(PlaceLamp(frame, view, bad, badPlaced) == LampOnScreen::OutOfView, "a lamp of numbers that are none is out of view", which);
        ExpectOf(!FillLightImageLamp(bad, badPlaced, refused), "a lamp of numbers that are none has no block", which);
    }

    Lamp late = lamp;
    late.start = 7.0f;
    PlaceLamp(frame, view, late, placed);
    Bytes held(LIGHT_IMAGE_LAMP_BYTES);
    Expect(FillLightImageLamp(late, placed, held) && FloatAt(held, 7, 0) == 5.0f && FloatAt(held, 8, 1) == 5.0f && FloatAt(held, 8, 0) > 5.0f && std::isfinite(FloatAt(held, 7, 2)), "a start past the end is held to it");
    late.start = -3.0f;
    Expect(FillLightImageLamp(late, placed, held) && FloatAt(held, 7, 0) == 0.0f && FloatAt(held, 7, 2) == 0.2f, "a start under 0 is held to it");

    lamp.place = { 0.0f, 20.0f, 30.0f };
    Expect(PlaceLamp(frame, view, lamp, placed) == LampOnScreen::OutOfView, "a lamp behind the eye");
    // In a narrow view the sides do not leave it out: its ball ends before the nearest distance that is drawn.
    lamp.place = { 5.1f, 20.0f, 30.0f };
    Expect(PlaceLamp(frame, { 0.2f, 0.2f }, lamp, placed) == LampOnScreen::OutOfView, "a lamp whose light ends behind the eye");
    lamp.place = { 30.0f, 60.0f, 30.0f };
    Expect(PlaceLamp(frame, view, lamp, placed) == LampOnScreen::OutOfView, "a lamp beside the picture");
    lamp.place = { 30.0f, 20.0f, 50.0f };
    Expect(PlaceLamp(frame, view, lamp, placed) == LampOnScreen::OutOfView, "a lamp over the picture");
    lamp.place = { 12.0f, 20.0f, 30.0f };
    Expect(PlaceLamp(frame, view, lamp, placed) == LampOnScreen::Drawn && placed.rectangle == std::array<float, 4>{ -1.0f, -1.0f, 1.0f, 1.0f }, "a lamp around the eye takes the whole picture");
    lamp.place = { 8.0f, 20.0f, 30.0f };
    Expect(PlaceLamp(frame, view, lamp, placed) == LampOnScreen::Drawn && placed.rectangle == std::array<float, 4>{ -1.0f, -1.0f, 1.0f, 1.0f }, "a lamp just behind the eye still lights in front");
    lamp.cone = true;
    Expect(PlaceLamp(frame, view, lamp, placed) == LampOnScreen::Cone, "a cone is not drawn");
    lamp.cone = false;

    lamp.place = { 30.0f, 20.0f, 30.0f };
    PlaceLamp(frame, view, lamp, placed);
    const Bytes block = Filled(LIGHT_IMAGE_LAMP_BYTES, [&](std::span<std::byte> to) { return FillLightImageLamp(lamp, placed, to); }, "the block of a lamp");
    Expect(RowsAreZero(block, 0, 2) && RowIs(block, 3, 1.0f, 0.0f, 0.0f, 0.0f), "the depth is in the units of the view");
    Expect(RowIs(block, 4, 2.0f, 1.0f, 0.5f, 0.0f) && RowIs(block, 5, 2.0f, 1.0f, 0.5f, 0.0f), "the two colours of a lamp");
    Expect(RowIsNear(block, 6, 0.0f, 0.0f, 20.0f, 0.0f) && RowIs(block, 7, 1.0f, 0.0f, 0.25f, 0.0f) && RowIs(block, 8, 5.0f, 1.0f, 0.0f, 0.0f), "the place and the fall of a lamp");

    lamp.end = lamp.start;
    Bytes flat(LIGHT_IMAGE_LAMP_BYTES);
    Expect(FillLightImageLamp(lamp, placed, flat) && std::isfinite(FloatAt(flat, 7, 2)) && FloatAt(flat, 8, 0) != FloatAt(flat, 8, 1), "a lamp without a fall divides by nothing");
    lamp.end = 5.0f;

    const Bytes rectangle = Filled(LIGHT_IMAGE_RECTANGLE_BYTES, [&](std::span<std::byte> to) { return FillLightImageRectangle(view, placed, to); }, "the rectangle of a lamp");
    float area = 0.0f;
    float values[6][6];
    std::memcpy(values, rectangle.data(), sizeof(values));

    for (uint32_t triangle = 0; triangle < 2; triangle++) {
        const float* a = values[triangle * 3];
        const float* b = values[triangle * 3 + 1];
        const float* c = values[triangle * 3 + 2];
        area += 0.5f * std::fabs((b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1]));
    }

    Expect(Near(area, (2.0f / 3) * (4.0f / 3)), "two triangles cover the rectangle once");

    for (const auto& vertex : values) {
        Expect(vertex[2] == 0.0f && Near(vertex[3], vertex[0] * 1.0f) && Near(vertex[4], vertex[1] * 0.5f) && vertex[5] == 1.0f, "the ray of a corner goes through it");
    }

    const Bytes screen = Filled(LIGHT_IMAGE_SCREEN_BYTES, [](std::span<std::byte> to) { return FillLightImageScreen(to); }, "the screen of the lamps");
    Expect(RowIs(screen, 0, 0.5f, -0.5f, 0.5f, 0.5f), "from the screen to the pictures");

    const Bytes pixel = Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillLightImagePixelRecord(frame, slots, 0x6000, UNREAD, to); }, "the pixel record of a lamp");
    Expect(AddressAt(pixel, 8) == 0x6000 && AddressAt(pixel, 0) == UNREAD && ImageAt(pixel, 1) == 40 && ImageAt(pixel, 2) == 18 && SamplerAt(pixel, 0) == 19, "what a lamp reads");
    const Bytes vertex = Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillLightImageVertexRecord(0x7000, UNREAD, to); }, "the vertex record of a lamp");
    Expect(AddressAt(vertex, 8) == 0x7000 && AddressAt(vertex, 0) == UNREAD, "the screen of the lamps in its record");
}

ModelKind ModelKindOf(uint16_t shader, ModelBlend blend, ModelVertices vertices) {
    ModelMaterial material;
    material.shader = shader;
    material.textureCount = 1;
    material.blend = blend;
    ModelKind kind = MakeModelKind(material, vertices, {}, {});
    kind.prepass = true;
    return kind;
}

void CheckPrepassChoice() {
    ProgramPair programs;
    ProgramPair motion;

    GroundKind ground;
    ground.prepass = true;
    ground.layers = 7;
    Expect(ChooseGroundPrograms(ground, programs) == GroundChoice::Chosen && programs.vertex == ProgramName{ "prepassterrain", 0, Stage::Vertex } && programs.pixel == ProgramName{ "prepassterrain", 0, Stage::Pixel },
        "the prepass of the ground");
    Expect(NameMotionPrograms(programs, motion) && motion.vertex.entry == 1 && motion.pixel.entry == 1 && motion.pixel.container == "prepassterrain", "the motion of the ground is named");
    ground.reflects = true;
    Expect(ChooseGroundPrograms(ground, programs) == GroundChoice::Reflection && programs == ProgramPair(), "a chunk whose colours are refused has no prepass");

    constexpr std::pair<ModelVertices, uint32_t> VERTICES[] = { { ModelVertices::Still, 4 }, { ModelVertices::OneBone, 12 }, { ModelVertices::FourBones, 20 }, { ModelVertices::InView, 76 } };

    for (const auto& [vertices, entry] : VERTICES) {
        ModelKind kind = ModelKindOf(0x0000, ModelBlend::Opaque, vertices);
        ExpectOf(ChooseModelPrograms(kind, programs) == ModelChoice::Chosen && programs.vertex == ProgramName{ "prepassmodel2", entry, Stage::Vertex } && programs.pixel == ProgramName{ "prepassmodel2", 0, Stage::Pixel },
            "the prepass of an opaque model", entry);
        ExpectOf(NameMotionPrograms(programs, motion) && motion.vertex.entry == entry + 1 && motion.pixel.entry == 1, "the motion of a model is named", entry);

        // What is cut out takes the programs of its colours, the vertex one as it is.
        kind = ModelKindOf(0x0010, ModelBlend::CutOut, vertices);
        ProgramPair colours;
        ModelKind coloured = kind;
        coloured.prepass = false;
        Expect(ChooseModelPrograms(coloured, colours) == ModelChoice::Chosen, "the colours of a cut out model");
        ExpectOf(ChooseModelPrograms(kind, programs) == ModelChoice::Chosen && programs.vertex == colours.vertex && programs.pixel == ProgramName{ colours.pixel.container, 784, Stage::Pixel },
            "the prepass of a cut out model", entry);
        ExpectOf(!NameMotionPrograms(programs, motion) && motion == ProgramPair(), "no motion is known for what is cut out", entry);
    }

    // The vertices of the prepass, for every shader, count of textures and kind of vertices: the pair of its own reads the
    // same whatever the shader; what is cut out reads those of its colours.
    uint32_t listed = 0;

    for (uint32_t shader = 0; shader < 0x8000 + 40; shader = shader == 0x77 ? 0x8000 : shader + 1) {
        for (uint8_t textures = 1; textures <= 4; textures++) {
            for (const auto& [vertices, entry] : VERTICES) {
                ModelMaterial material;
                material.shader = static_cast<uint16_t>(shader);
                material.textureCount = textures;
                ModelKind kind = MakeModelKind(material, vertices, {}, {});
                std::array<ModelVertexData, MODEL_MAX_VERTEX_INPUTS> ofColours;
                std::array<ModelVertexData, MODEL_MAX_VERTEX_INPUTS> inputs;

                if (ChooseModelPrograms(kind, programs) != ModelChoice::Chosen) {
                    continue;
                }

                const bool bones = vertices == ModelVertices::OneBone || vertices == ModelVertices::FourBones;
                const std::vector<ModelVertexData> own = bones
                    ? std::vector<ModelVertexData>{ ModelVertexData::Place, ModelVertexData::Weights, ModelVertexData::Bones, ModelVertexData::Normal, ModelVertexData::Coordinates1 }
                    : std::vector<ModelVertexData>{ ModelVertexData::Place, ModelVertexData::Normal, ModelVertexData::Coordinates1 };
                kind.prepass = true;
                uint32_t count = ListModelVertexInputs(kind, inputs);
                ExpectOf(ChooseModelPrograms(kind, programs) == ModelChoice::Chosen && programs.vertex.container == "prepassmodel2" && std::ranges::equal(std::span(inputs).first(count), own),
                    "the vertices of the prepass's own programs", shader);

                kind.blend = ModelBlend::CutOut;
                count = ListModelVertexInputs(kind, inputs);
                kind.prepass = false;
                const uint32_t coloured = ListModelVertexInputs(kind, ofColours);
                ExpectOf(coloured != 0 && std::ranges::equal(std::span(inputs).first(count), std::span(ofColours).first(coloured)), "what is cut out reads the vertices of its colours", shader);

                kind.prepass = true;
                kind.blend = ModelBlend::Blended;
                ExpectOf(ListModelVertexInputs(kind, inputs) == 0, "no vertices for a prepass that is refused", shader);
                listed++;
            }
        }
    }

    Expect(listed > 1000, "the vertices of the prepass are checked for every shader");

    // The quality that takes a layer away takes it away in the prepass too.
    ModelMaterial two;
    two.shader = 0x0011;
    two.textureCount = 2;
    two.blend = ModelBlend::CutOut;
    ModelQuality lessened;
    lessened.layers = false;
    ModelKind kind = MakeModelKind(two, ModelVertices::OneBone, lessened, {});
    ProgramPair colours;
    Expect(ChooseModelPrograms(kind, colours) == ModelChoice::Chosen, "the colours of a lessened model");
    kind.prepass = true;
    Expect(ChooseModelPrograms(kind, programs) == ModelChoice::Chosen && programs.pixel.container == colours.pixel.container && programs.vertex == colours.vertex, "the prepass follows the quality of the colours");

    for (const ModelBlend blend : { ModelBlend::Blended, ModelBlend::AddedWhole, ModelBlend::Added, ModelBlend::Multiplied, ModelBlend::MultipliedTwice, ModelBlend::AddedOver }) {
        Expect(ChooseModelPrograms(ModelKindOf(0x0010, blend, ModelVertices::OneBone), programs) == ModelChoice::UnwrittenPrepass && programs == ProgramPair(), "no prepass of a blended model");
    }

    kind = ModelKindOf(0x0000, ModelBlend::Opaque, ModelVertices::OneBone);
    kind.writesDepth = false;
    Expect(ChooseModelPrograms(kind, programs) == ModelChoice::UnwrittenPrepass && programs == ProgramPair(), "no prepass of a model that writes no depth");
    kind.writesDepth = true;
    kind.motion = true;
    Expect(ChooseModelPrograms(kind, programs) == ModelChoice::Motion && programs == ProgramPair(), "the motion is not chosen");
    kind = ModelKindOf(0x0000, ModelBlend::Opaque, ModelVertices::OneBone);
    kind.textureCount = 0;
    Expect(ChooseModelPrograms(kind, programs) == ModelChoice::Textures, "a model that is refused has no prepass");

    BuildingKind building;
    building.prepass = true;
    Expect(ChooseBuildingPrograms(building, programs) == BuildingChoice::Chosen && NameMotionPrograms(programs, motion) && motion.vertex == ProgramName{ "prepassmapobj", 5, Stage::Vertex } && motion.pixel.entry == 1,
        "the motion of a building is named");
    building.blend = BuildingBlend::CutOut;
    Expect(ChooseBuildingPrograms(building, programs) == BuildingChoice::Chosen && !NameMotionPrograms(programs, motion), "no motion is known for a cut out building");
}

// ---------------------------------------------------------------------------------------------------------------
// With a player's files
// ---------------------------------------------------------------------------------------------------------------

constexpr uint32_t NO_ENTRY = UINT32_MAX;

struct Wanted {
    ProgramName program;
    /// What it may read, as Reads::places has it; and what it must read.
    std::set<uint32_t> may;
    std::set<uint32_t> must;
    /// The bindings of buffers it may name beyond those of the layout.
    bool count = false;
    const char* what = "";
    /// An entry of the same file whose reads bound those of this one, instead of may.
    uint32_t within = NO_ENTRY;
};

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

bool IsWithin(const std::set<uint32_t>& part, const std::set<uint32_t>& whole) {
    return std::includes(whole.begin(), whole.end(), part.begin(), part.end());
}

bool SameName(std::string_view a, const std::string& b) {
    return std::ranges::equal(a, b, [](char x, char y) { return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y)); });
}

} // namespace

uint32_t RunPassChecks() {
    g_failures = 0;
    CheckPictures();
    CheckPlan();
    CheckOcclusionBlock();
    CheckOcclusionRecords();
    CheckMask();
    CheckLamps();
    CheckPrepassChoice();
    return g_failures;
}

uint32_t RunPassFolderChecks(const std::filesystem::path& folder, const Validator& validator) {
    namespace fs = std::filesystem;

    g_failures = 0;

    const SceneFrame frame = SomeFrame();
    const PassSlots slots = SomeSlots();
    std::vector<Wanted> wanted;
    const std::set<uint32_t> samplers = { 200, 201, 202 };
    const auto with = [](std::set<uint32_t> a, const std::set<uint32_t>& b) { a.insert(b.begin(), b.end()); return a; };

    // The occlusion at every level: each program may read what the record of its draw names, and must read its pictures.
    for (uint32_t level = 1; level <= 4; level++) {
        PassSettings settings;
        settings.ssao = level;
        std::array<OcclusionDraw, MAX_OCCLUSION_DRAWS> draws;
        const uint32_t count = PlanOcclusion(settings, 640, 360, draws);

        for (uint32_t i = 0; i < count; i++) {
            Bytes record(RECORD_BYTES);
            FillOcclusionRecord(frame, slots, draws[i], 0x2000, UNREAD, record);
            std::set<uint32_t> named = Named(record, frame.black);
            std::set<uint32_t> must = named;
            must.erase(0);

            if (level != 4 && draws[i].step == OcclusionStep::Layer) {
                must.erase(103);
                must.erase(104);
            } else if (draws[i].step == OcclusionStep::Base) {
                must.erase(103);
                must.erase(104);
            }

            wanted.push_back({ draws[i].programs.pixel, with(named, samplers), must, draws[i].readsCount || draws[i].writesCount, "a program of the occlusion" });
            wanted.push_back({ draws[i].programs.vertex, {}, {}, false, "the vertex program of the occlusion" });
        }
    }

    {
        Bytes pixel(RECORD_BYTES);
        Bytes vertex(RECORD_BYTES);
        const ShadowMaskBlocks blocks = { 0x3000, 0x4000, 0x5000, UNREAD };
        FillShadowMaskPixelRecord(frame, slots, blocks, pixel);
        FillShadowMaskVertexRecord(blocks, vertex);
        std::set<uint32_t> may = with(Named(pixel, frame.black), samplers);

        // The pictures of what is switched off: named by the program, given the black one.
        for (uint32_t image = 105; image <= 109; image++) {
            may.insert(image);
        }

        wanted.push_back({ ShadowMaskPrograms().pixel, may, { 1, 2, 100, 101, 102, 104, 200, 201 }, false, "the pixel program of the mask" });
        wanted.push_back({ ShadowMaskPrograms().vertex, Named(vertex, 0), { 1 }, false, "the vertex program of the mask" });

        FillLightImagePixelRecord(frame, slots, 0x6000, UNREAD, pixel);
        FillLightImageVertexRecord(0x7000, UNREAD, vertex);
        wanted.push_back({ LightImagePrograms().pixel, with(Named(pixel, frame.black), { 200 }), { 1, 101, 102, 200 }, false, "the pixel program of a lamp" });
        wanted.push_back({ LightImagePrograms().vertex, with(Named(vertex, 0), { 300, 301 }), { 1, 300, 301 }, false, "the vertex program of a lamp" });
    }

    // The prepass of the ground: the two blocks of its vertex stage and three locations; its pixels read nothing.
    {
        GroundKind kind;
        kind.prepass = true;
        ProgramPair programs;
        ChooseGroundPrograms(kind, programs);
        wanted.push_back({ programs.vertex, { 3, 4, 300, 301, 302 }, { 3, 4, 300, 301, 302 }, false, "the vertex program of the ground's prepass" });
        wanted.push_back({ programs.pixel, {}, {}, false, "the pixel program of the ground's prepass" });
    }

    // The prepass of the models. Those of their own: the places and the projection, the vertices of the colours, no texture.
    for (const ModelVertices vertices : { ModelVertices::Still, ModelVertices::OneBone, ModelVertices::FourBones, ModelVertices::InView }) {
        ProgramPair programs;
        ChooseModelPrograms(ModelKindOf(0x0000, ModelBlend::Opaque, vertices), programs);
        // Its locations are those of the list, all of them and no more.
        std::array<ModelVertexData, MODEL_MAX_VERTEX_INPUTS> inputs;
        const uint32_t count = ListModelVertexInputs(ModelKindOf(0x0000, ModelBlend::Opaque, vertices), inputs);
        std::set<uint32_t> locations;

        for (uint32_t location = 0; location < count; location++) {
            locations.insert(300 + location);
        }

        Expect(count == (vertices == ModelVertices::OneBone || vertices == ModelVertices::FourBones ? 5u : 3u), "how many vertices the models' prepass reads");
        wanted.push_back({ programs.vertex, with({ 0, 4 }, locations), with({ 0, 4 }, locations), false, "a vertex program of the models' prepass" });
        wanted.push_back({ programs.pixel, {}, {}, false, "the pixel program of the models' prepass" });
    }

    // What is cut out: every pixel file of the colours has the entry, which reads the surface block and nothing that the
    // program of the colours of the same batch does not read: the record of the colours serves it. The files whose
    // combiner leaves the surface whole read no picture there.
    std::set<std::string_view> files;

    for (uint32_t shader = 0; shader < 0x8000 + 40; shader = shader == 0x77 ? 0x8000 : shader + 1) {
        for (uint8_t textures = 1; textures <= 4; textures++) {
            ModelMaterial material;
            material.shader = static_cast<uint16_t>(shader);
            material.textureCount = textures;
            material.blend = ModelBlend::CutOut;
            ModelKind kind = MakeModelKind(material, ModelVertices::OneBone, {}, {});
            ProgramPair colours;
            ChooseModelPrograms(kind, colours);
            kind.prepass = true;
            ProgramPair programs;

            if (ChooseModelPrograms(kind, programs) != ModelChoice::Chosen || !files.insert(programs.pixel.container).second) {
                continue;
            }

            Expect(colours.pixel.container == programs.pixel.container && colours.vertex == programs.vertex, "what is cut out takes the files of its colours");
            wanted.push_back({ programs.pixel, {}, { 0 }, false, "the program that cuts a model in the prepass", colours.pixel.entry });
        }
    }

    Expect(files.size() >= 10, "the pixel files of the cut out models are found");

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

        std::set<uint32_t> done;

        for (const Wanted& one : wanted) {
            if (!SameName(one.program.container, name) || one.program.stage != container.ProgramStage() || !done.insert(one.program.entry).second) {
                continue;
            }

            found.insert({ one.program.container, static_cast<uint32_t>(one.program.stage) * 100000 + one.program.entry });

            std::vector<std::byte> program;
            Translation translation;
            std::string message;
            const bool read = container.Present(one.program.entry) && container.Program(one.program.entry, program, nullptr);
            Expect(read, one.what);

            if (!read) {
                printf("       the folder has no entry %u of %s\n", one.program.entry, name.c_str());
                continue;
            }

            // A program that may read nothing has no record to read.
            const bool translated = Translate(program, {}, translation, nullptr) && translation.stage == one.program.stage;
            const bool nothingToRead = one.may.empty() && one.within == NO_ENTRY;
            const bool right = translated && translation.readsRecords != nothingToRead;
            Expect(right, "a chosen program translates, for its stage, and reads its record");

            if (!right) {
                continue;
            }

            Expect(!validator.Available() || validator.Validate(translation.spirv, message), "a chosen program is valid once translated");
            const Reads reads = ReadsOf(translation.spirv, one.program.stage);
            std::set<uint32_t> may = one.may;

            if (one.within != NO_ENTRY) {
                std::vector<std::byte> other;
                Translation bound;

                if (container.Present(one.within) && container.Program(one.within, other, nullptr) && Translate(other, {}, bound, nullptr)) {
                    may = ReadsOf(bound.spirv, one.program.stage).places;
                }
            }

            const bool within = IsWithin(reads.places, may) && IsWithin(one.must, reads.places);
            Expect(within, one.what);

            if (!within) {
                printf("       %s %u reads:", name.c_str(), one.program.entry);

                for (const uint32_t place : reads.places) {
                    printf(" %u", place);
                }

                printf("\n");
            }

            // The count of the adaptive level is the only buffer of these programs.
            const bool count = reads.bindings.count(OCCLUSION_COUNT_READ_BINDING) || reads.bindings.count(OCCLUSION_COUNT_WRITTEN_BINDING);
            Expect(one.count == count, "the count is where the plan says");
            capabilities.insert(reads.capabilities.begin(), reads.capabilities.end());
            checked++;
        }
    }

    for (const Wanted& one : wanted) {
        if (!found.count({ one.program.container, static_cast<uint32_t>(one.program.stage) * 100000 + one.program.entry })) {
            g_failures++;
            printf("wrong: passes: the folder has no %s file %.*s\n", StageName(one.program.stage), static_cast<int>(one.program.container.size()), one.program.container.data());
        }
    }

    printf("pass programs of the folder: %u checked; capabilities:", checked);

    for (const uint32_t capability : capabilities) {
        printf(" %u", capability);
    }

    printf("\n");
    return g_failures;
}

} // namespace ModernProgramsTest
