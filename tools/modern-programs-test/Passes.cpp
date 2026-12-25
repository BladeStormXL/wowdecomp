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
#include "engine/graphics/device/modern-programs/SunMaps.h"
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

    // Those of ASSAO: what a caller leaves out keeps the look its programs were made for.
    const Bytes plain = Filled(OCCLUSION_BYTES, [&](std::span<std::byte> to) { return FillOcclusion(frame, view, settings, {}, 0, to); }, "the block with the defaults");
    Expect(RowIs(plain, 5, 1.2f, 4.3f, 1.5f, 0.98f) && RowIsNear(plain, 6, -1.0f / 250, 1.2f, 0.06f, 1.0f / (1.2f * 1.2f / 0.5f)), "the defaults of the occlusion");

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
    settings.shadowSoft = false;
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

// ---------------------------------------------------------------------------------------------------------------
// The maps of the sun
// ---------------------------------------------------------------------------------------------------------------

/// A view that turns about every axis, from an eye in ground space.
Matrix TurnedView(double eyeX, double eyeY, double eyeZ, double heading, double pitch) {
    const double forward[3] = { std::cos(pitch) * std::cos(heading), std::cos(pitch) * std::sin(heading), std::sin(pitch) };
    const double right[3] = { std::sin(heading), -std::cos(heading), 0.0 };
    const double up[3] = { right[1] * forward[2] - right[2] * forward[1], right[2] * forward[0] - right[0] * forward[2], right[0] * forward[1] - right[1] * forward[0] };
    const double eye[3] = { eyeX, eyeY, eyeZ };
    const double* axes[3] = { right, up, forward };
    Matrix view;

    for (uint32_t axis = 0; axis < 3; axis++) {
        double move = 0.0;

        for (uint32_t i = 0; i < 3; i++) {
            view.m[i * 4 + axis] = static_cast<float>(axes[axis][i]);
            move -= axes[axis][i] * eye[i];
        }

        view.m[12 + axis] = static_cast<float>(move);
    }

    return view;
}

/// A place through a matrix, with all the digits of a double.
std::array<double, 3> Through(const Matrix& matrix, const std::array<double, 3>& place) {
    std::array<double, 3> out = {};

    for (uint32_t i = 0; i < 3; i++) {
        out[i] = place[0] * matrix.m[i] + place[1] * matrix.m[4 + i] + place[2] * matrix.m[8 + i] + matrix.m[12 + i];
    }

    return out;
}

/// A place of view space in ground space, for a view that turns and moves.
std::array<double, 3> ViewToGround(const Matrix& view, const std::array<double, 3>& place) {
    std::array<double, 3> out = {};

    for (uint32_t i = 0; i < 3; i++) {
        for (uint32_t axis = 0; axis < 3; axis++) {
            out[i] += static_cast<double>(view.m[i * 4 + axis]) * (place[axis] - view.m[12 + axis]);
        }
    }

    return out;
}

bool AllFinite(const SunMaps& maps) {
    for (uint32_t i = 0; i < maps.count; i++) {
        const SunMap& map = maps.maps[i];

        for (uint32_t n = 0; n < 16; n++) {
            if (!std::isfinite(map.groundToMap.m[n]) || !std::isfinite(map.viewToMap.m[n])) {
                return false;
            }
        }

        if (!(map.halfSide > 0.0f) || !(map.texel > 0.0f) || !(map.depthRange > 0.0f) || !std::isfinite(map.halfSide) || !std::isfinite(map.depthRange)) {
            return false;
        }
    }

    return true;
}

/// The corners of the part of a view between two distances, each through the map: the farthest from the middle of the
/// square, and the least and the most depth.
struct Held {
    double side = 0.0;
    double least = 1.0e30;
    double most = -1.0e30;
};

Held HeldCorners(const Matrix& view, const PassView& tangents, const SunMap& map) {
    Held held;

    for (const double depth : { static_cast<double>(map.nearest), static_cast<double>(map.farthest) }) {
        for (const double across : { -1.0, 1.0 }) {
            for (const double up : { -1.0, 1.0 }) {
                const std::array<double, 3> at = Through(map.groundToMap, ViewToGround(view, { across * tangents.tangentAcross * depth, up * tangents.tangentUp * depth, depth }));
                held.side = std::max({ held.side, std::abs(at[0]), std::abs(at[1]) });
                held.least = std::min(held.least, at[2]);
                held.most = std::max(held.most, at[2]);
            }
        }
    }

    return held;
}

void CheckSunMaps() {
    const PassView tangents = { 0.9f, 0.5f };
    SceneFrame frame = SomeFrame();
    frame.frame.groundToView = TurnedView(310.5, -120.25, 44.0, 0.7, -0.3);
    frame.frame.light.sunDirection = { -0.62f, -0.62f, -0.481f };
    PassSettings settings;
    // The squares as the splits alone make them: CheckSoftEdge tries the width of the edges.
    SunMapValues values;
    values.softEdge = 0.0f;
    SunMaps maps;
    SunMapPicture picture;

    // The picture.
    Expect(DescribeSunMaps(settings, picture) && picture.size == 2048 && picture.layers == 4 && picture.format == SunMapFormat::Depth32 && picture.bytes == 64u << 20 && picture.neutral == 1.0f,
        "the picture of the maps at the highest settings");
    settings.shadowDepth16 = true;
    settings.shadowTextureSize = 100;
    settings.shadowMaps = 9;
    Expect(DescribeSunMaps(settings, picture) && picture.size == SMALLEST_SHADOW_MAP && picture.layers == 4 && picture.format == SunMapFormat::Depth16 && picture.bytes == 256u * 256 * 4 * 2,
        "the size and the number of the maps are held in their bounds");
    settings.shadowTextureSize = 9999;
    settings.shadowMaps = 0;
    Expect(!DescribeSunMaps(settings, picture) && picture.bytes == 0 && !PlanSunMaps(frame, tangents, settings, values, {}, maps) && maps.count == 0 && maps.shadows.count == 0, "no map, no picture, no plan");
    settings.shadowMaps = 3;
    Expect(DescribeSunMaps(settings, picture) && picture.size == LARGEST_SHADOW_MAP && picture.layers == 3, "the largest map");
    settings = {};
    settings.shadowTextureSize = 4096;
    Expect(DescribeSunMaps(settings, picture) && picture.size == 4096 && picture.layers == 4 && picture.bytes == 256u << 20, "the picture of four maps of 4096");
    settings = {};

    // The plan at the highest settings.
    Expect(PlanSunMaps(frame, tangents, settings, values, {}, maps) && maps.count == 4 && maps.size == 2048 && maps.shadows.count == 4 && maps.shadows.size == 2048.0f && AllFinite(maps), "four maps");
    Expect(maps.maps[0].farthest == 18.0f && maps.maps[1].farthest == 55.0f && maps.maps[2].farthest == 160.0f && maps.maps[3].farthest == 450.0f, "the splits of four maps");
    Expect(maps.maps[0].nearest == 0.0f && Near(maps.maps[1].nearest, 18.0f * 0.95f) && Near(maps.maps[3].nearest, 160.0f * 0.95f), "a map starts where the one before is mixed with it");
    Expect(Near(maps.along.x * maps.across.x + maps.along.y * maps.across.y + maps.along.z * maps.across.z, 0.0f) && Near(maps.along.x * maps.down.x + maps.along.y * maps.down.y + maps.along.z * maps.down.z, 0.0f)
        && Near(maps.along.x, -0.62f / std::sqrt(0.62f * 0.62f * 2 + 0.481f * 0.481f)), "the axes of the maps");

    for (uint32_t i = 0; i < maps.count; i++) {
        const SunMap& map = maps.maps[i];
        const Held held = HeldCorners(frame.frame.groundToView, tangents, map);
        const bool last = i + 1 == maps.count;
        // What the readers add: the move along the normal, then the points, the filter and the grid, in texels.
        const double normal = 0.1 + 0.01 * map.farthest;
        const double texels = (std::max(4.0 / (i + 1), 1.41421356) + 1.5) * 2.0 / 2048.0;
        ExpectOf(held.side <= (last ? 0.8 : 1.0) - texels - normal / map.halfSide + 1.0e-5, "the square holds its part of the view with the margins of the readers", i);
        ExpectOf(held.least >= (last ? 0.1 : 0.0) + normal / map.depthRange - 1.0e-5 && held.most <= (last ? 0.9 : 1.0) - normal / map.depthRange + 1.0e-5, "the depths hold its part of the view", i);
        ExpectOf(held.least * map.depthRange >= values.casterReach - 1.0e-2, "what casts has its reach before the part of the view", i);
        // The square is the ball around the part of the view, and these margins: no more, so that a texel is as small as it may be.
        const double corner = 0.9 * 0.9 + 0.5 * 0.5;
        const double middle = std::min<double>(map.farthest, (map.nearest + map.farthest) * 0.5 * (1.0 + corner));
        const double ball = std::sqrt((map.farthest - middle) * (map.farthest - middle) + map.farthest * map.farthest * corner);
        ExpectOf(std::abs(map.halfSide * ((last ? 0.8 : 1.0) - texels) - (ball + normal)) < 1.0e-4 * ball, "the square is the ball around its part of the view, and the margins", i);
        ExpectOf(std::abs(map.depthRange * (last ? 0.9 : 1.0) - (2.0 * (ball + normal) + values.casterReach)) < 1.0e-4 * map.depthRange, "the depths are the ball, the reach and the fade", i);
        ExpectOf(Near(map.texel * 2048.0f, 2.0f * map.halfSide) && map.covers && !map.given, "the texel of a map", i);
        ExpectOf(SunMapCovers(frame, tangents, settings, map.groundToMap, i, maps.count, map.nearest, map.farthest), "a map of the plan covers", i);
        // Not larger than it has to be by more than a fifth, the fade of the last one apart.
        ExpectOf(held.side >= (last ? 0.8 : 1.0) * 0.55, "the square is not made for another view", i);

        // The same map for those who draw into it and those who read it.
        for (const std::array<double, 3>& inView : { std::array<double, 3>{ 0.0, 0.0, 1.0 }, std::array<double, 3>{ 3.0, -2.0, map.farthest }, std::array<double, 3>{ -7.5, 4.0, map.nearest + 1.0 } }) {
            const std::array<double, 3> drawn = Through(map.groundToMap, ViewToGround(frame.frame.groundToView, inView));
            const std::array<double, 3> read = Through(map.viewToMap, inView);
            ExpectOf(std::abs(drawn[0] - read[0]) < 2.0e-5 && std::abs(drawn[1] - read[1]) < 2.0e-5 && std::abs(drawn[2] - read[2]) < 2.0e-5, "the readers and the draws have one map", i);
        }

        ExpectOf(maps.shadows.maps[i].fromView && maps.shadows.maps[i].viewToMap.m == map.viewToMap.m && maps.shadows.maps[i].toMap.m == map.groundToMap.m && maps.shadows.maps[i].farthest == map.farthest,
            "the plan gives the readers its own numbers", i);
    }

    // One source: the mask and the batches that read the maps get the rows of the plan, as they are.
    {
        settings.shadowSoft = false;
        Bytes mask(SHADOW_MASK_BYTES);
        Bytes direct(SUN_SHADOWS_BYTES);
        Expect(FillShadowMask(frame, settings, maps.shadows, mask) && FillSunShadows(frame, maps.shadows, direct) && std::equal(direct.begin(), direct.end(), mask.begin()), "the mask and the direct readers get the same maps");

        for (uint32_t i = 0; i < maps.count; i++) {
            const Matrix& m = maps.maps[i].viewToMap;

            for (uint32_t row = 0; row < 3; row++) {
                ExpectOf(RowIs(mask, 6 * i + row, m.m[row], m.m[4 + row], m.m[8 + row], m.m[12 + row]), "a row of the plan in the block of the mask", i * 4 + row);
            }

            ExpectOf(RowIs(mask, 6 * i + 3, 0.0f, 0.0f, 0.0f, 1.0f) && FloatAt(mask, 6 * i + 5, 0) == maps.maps[i].farthest && FloatAt(mask, 6 * i + 5, 1) == 2048.0f, "the split and the size of a map in the block", i);
        }

        // Without the numbers from the view, the block goes through ground space and lands within a hundredth of a texel here.
        SunShadows through = maps.shadows;

        for (SunShadows::Map& map : through.maps) {
            map.fromView = false;
        }

        Bytes other(SUN_SHADOWS_BYTES);
        Expect(FillSunShadows(frame, through, other), "the maps through ground space");

        for (uint32_t row = 0; row < 3; row++) {
            Expect(std::abs(FloatAt(other, row, 3) - FloatAt(direct, row, 3)) < 1.0e-5f && std::abs(FloatAt(other, row, 0) - FloatAt(direct, row, 0)) < 1.0e-6f, "both ways give the same map near the origin");
        }

        settings.shadowSoft = true;
    }

    // The 32 points of the mask, and the five.
    {
        Bytes soft(SHADOW_MASK_BYTES);
        Expect(FillShadowMask(frame, settings, maps.shadows, soft) && WordAt(soft, 145 * ROW) == 32, "the mask reads 32 points at the highest settings");
        std::set<std::pair<float, float>> points;
        double sumX = 0.0;
        double sumY = 0.0;
        double farthest = 0.0;

        for (uint32_t i = 0; i < 32; i++) {
            const float x = FloatAt(soft, 30 + i / 2, (i % 2) * 2);
            const float y = FloatAt(soft, 30 + i / 2, (i % 2) * 2 + 1);
            points.insert({ x, y });
            sumX += x;
            sumY += y;
            farthest = std::max(farthest, std::sqrt(static_cast<double>(x) * x + static_cast<double>(y) * y) * 2048.0);
        }

        Expect(points.size() == 32 && farthest <= 1.0 && farthest > 0.9 && std::abs(sumX) * 2048.0 < 2.0 && std::abs(sumY) * 2048.0 < 2.0, "32 points in a disc of one texel, around its middle");
        settings.shadowSoft = false;
        Bytes five(SHADOW_MASK_BYTES);
        Expect(FillShadowMask(frame, settings, maps.shadows, five) && WordAt(five, 145 * ROW) == 5 && RowIs(five, 30, -1.0f / 2048, -1.0f / 2048, 1.0f / 2048, -1.0f / 2048) && RowsAreZero(five, 32, 45),
            "the mask reads five points without the soft shadows");
        settings.shadowSoft = true;
    }

    // Nothing crawls: while the eye moves and turns, a map keeps its size and moves by whole texels of the world.
    {
        uint32_t whole = 0;
        uint32_t loose = 0;
        SunMapValues unsnapped = values;
        unsnapped.snap = false;

        for (uint32_t step = 1; step <= 12; step++) {
            SceneFrame moved = frame;
            moved.frame.groundToView = TurnedView(310.5 + 0.173 * step, -120.25 - 0.081 * step, 44.0 + 0.05 * step, 0.7 + 0.011 * step, -0.3 + 0.004 * step);
            SunMaps after;
            SunMaps free;
            Expect(PlanSunMaps(moved, tangents, settings, values, {}, after) && PlanSunMaps(moved, tangents, settings, unsnapped, {}, free), "the plan of a view that moved");

            for (uint32_t i = 0; i < maps.count; i++) {
                ExpectOf(after.maps[i].halfSide == maps.maps[i].halfSide && after.maps[i].groundToMap.m[0] == maps.maps[i].groundToMap.m[0] && after.maps[i].groundToMap.m[5] == maps.maps[i].groundToMap.m[5],
                    "a map keeps its size and its turn while the eye moves and turns", i);

                for (uint32_t side = 0; side < 2; side++) {
                    const double texels = (static_cast<double>(after.maps[i].groundToMap.m[12 + side]) - maps.maps[i].groundToMap.m[12 + side]) * 1024.0;
                    const double freeTexels = (static_cast<double>(free.maps[i].groundToMap.m[12 + side]) - maps.maps[i].groundToMap.m[12 + side]) * 1024.0;
                    whole += std::abs(texels - std::round(texels)) < 0.02;
                    loose += std::abs(freeTexels - std::round(freeTexels)) > 0.05;
                    ExpectOf(std::abs(texels - std::round(texels)) < 0.02, "a map moves by whole texels", i);
                }
            }
        }

        Expect(whole == 12 * 4 * 2 && loose > 12 * 4, "without the grid the maps move by parts of a texel: the check sees it");
    }

    // The grid lies on the world: another origin for the same eye gives the same maps.
    {
        SceneFrame other = frame;
        other.frame.origin = { 100.0f - 64.5f, 200.0f + 32.25f, 16.0f };
        other.frame.groundToView = TurnedView(310.5 + 64.5, -120.25 - 32.25, 44.0 - 16.0, 0.7, -0.3);
        SunMaps same;
        Expect(PlanSunMaps(other, tangents, settings, values, {}, same), "the plan from another origin");

        for (uint32_t i = 0; i < maps.count; i++) {
            const std::array<double, 3> here = Through(maps.maps[i].groundToMap, { 300.0, -100.0, 40.0 });
            const std::array<double, 3> there = Through(same.maps[i].groundToMap, { 300.0 + 64.5, -100.0 - 32.25, 40.0 - 16.0 });
            // A hundredth of a texel, in the units of the map.
            ExpectOf(std::abs(here[0] - there[0]) < 2.0e-5 && std::abs(here[1] - there[1]) < 2.0e-5 && std::abs(here[2] - there[2]) < 2.0e-5, "a change of origin moves no map", i);
        }
    }

    // Far from the origin: the same eye and the same world, once with the origin at the eye, once 23 000 units away. What the
    // readers get straight from the view stays the same; what goes through ground space does not.
    {
        SceneFrame nearby = frame;
        SceneFrame distant = frame;
        // A view along the world's x, as SomeFrame has it, so that the numbers of the far one are exact floats.
        nearby.frame.groundToView.m = { 0.0f, 0.0f, 1.0f, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f };
        nearby.frame.origin = { 16400.5f, -16380.25f, 100.375f };
        distant.frame.groundToView.m = { 0.0f, 0.0f, 1.0f, 0.0f, -1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, -16384.5f, -64.125f, -16384.25f, 1.0f };
        distant.frame.origin = { 16.25f, 4.25f, 36.25f };
        SunMaps exact;
        SunMaps far;
        Expect(PlanSunMaps(nearby, tangents, settings, values, {}, exact) && PlanSunMaps(distant, tangents, settings, values, {}, far), "the plans of an eye far from the origin");

        const auto worst = [&](const Bytes& block, const Bytes& truth) {
            double texels = 0.0;

            for (uint32_t row = 0; row < 2; row++) {
                texels = std::max(texels, std::abs(static_cast<double>(FloatAt(block, row, 3)) - FloatAt(truth, row, 3)) * 1024.0);
            }

            return texels;
        };

        Bytes truth(SUN_SHADOWS_BYTES);
        Bytes straight(SUN_SHADOWS_BYTES);
        Bytes through(SUN_SHADOWS_BYTES);
        SunShadows ground = far.shadows;

        for (SunShadows::Map& map : ground.maps) {
            map.fromView = false;
        }

        Expect(FillSunShadows(nearby, exact.shadows, truth) && FillSunShadows(distant, far.shadows, straight) && FillSunShadows(distant, ground, through), "the blocks of an eye far from the origin");

        // The product as floats make it, the order this replaced.
        const Matrix& toMap = far.maps[0].groundToMap;
        const Matrix& view = distant.frame.groundToView;
        double floats = 0.0;

        for (uint32_t row = 0; row < 2; row++) {
            const float x = view.m[0] * toMap.m[row] + view.m[4] * toMap.m[4 + row] + view.m[8] * toMap.m[8 + row];
            const float y = view.m[1] * toMap.m[row] + view.m[5] * toMap.m[4 + row] + view.m[9] * toMap.m[8 + row];
            const float z = view.m[2] * toMap.m[row] + view.m[6] * toMap.m[4 + row] + view.m[10] * toMap.m[8 + row];
            const float move = toMap.m[12 + row] - view.m[12] * x - view.m[13] * y - view.m[14] * z;
            floats = std::max(floats, std::abs(static_cast<double>(move) - FloatAt(truth, row, 3)) * 1024.0);
        }

        printf("the nearest map of an eye 23 000 units from the origin, off by texels: straight from the view %.5f, through ground space %.5f, the same in floats %.5f\n", worst(straight, truth),
            worst(through, truth), floats);
        Expect(worst(straight, truth) < 0.002, "far from the origin the readers lose nothing");
        Expect(worst(through, truth) <= floats + 1.0e-9 && worst(through, truth) < 0.25, "through ground space the readers lose what the floats of the map cost, no more");
    }

    // Fewer maps.
    settings.shadowMaps = 1;
    Expect(PlanSunMaps(frame, tangents, settings, values, {}, maps) && maps.count == 1 && maps.maps[0].farthest == 55.0f && HeldCorners(frame.frame.groundToView, tangents, maps.maps[0]).side <= 0.8, "one map reaches the second split and fades");
    settings.shadowMaps = 2;
    Expect(PlanSunMaps(frame, tangents, settings, values, {}, maps) && maps.count == 2 && maps.maps[0].farthest == 18.0f && maps.maps[1].farthest == 450.0f, "two maps");
    settings.shadowMaps = 3;
    Expect(PlanSunMaps(frame, tangents, settings, values, {}, maps) && maps.count == 3 && maps.maps[0].farthest == 18.0f && Near(maps.maps[1].farthest, 90.0f) && maps.maps[2].farthest == 450.0f, "three maps");
    settings = {};

    // The slope bias of the draws: the reach of the five points at least, and more where many points reach far in large
    // texels.
    {
        SunMaps drawn;
        PassSettings few = settings;
        few.shadowSoft = false;
        PassSettings coarse = settings;
        coarse.shadowTextureSize = 256;
        SunMaps fewDrawn;
        SunMaps coarseDrawn;
        Expect(PlanSunMaps(frame, tangents, settings, values, {}, drawn) && PlanSunMaps(frame, tangents, few, values, {}, fewDrawn) && PlanSunMaps(frame, tangents, coarse, values, {}, coarseDrawn),
            "the plans for the slope bias");

        for (uint32_t i = 0; i < 4; i++) {
            ExpectOf(Near(drawn.maps[i].slopeBias, 1.9142f) && Near(fewDrawn.maps[i].slopeBias, 1.9142f), "at the default size the slope bias is the reach of five points", i);
            ExpectOf(coarseDrawn.maps[i].slopeBias >= 1.9142f - 1.0e-4f && coarseDrawn.maps[i].slopeBias <= 4.5f, "the slope bias of a small map", i);
        }

        Expect(Near(coarseDrawn.maps[0].slopeBias, 4.5f - 0.1f / coarseDrawn.maps[0].texel) && coarseDrawn.maps[0].slopeBias > 3.0f && coarseDrawn.maps[1].slopeBias > 1.9142f
            && coarseDrawn.maps[1].slopeBias < coarseDrawn.maps[0].slopeBias, "many points in large texels want more slope bias");
    }

    // A sun that turns a little: far from the origin of the world, the grid slips little under a place.
    {
        SceneFrame distant = frame;
        distant.frame.origin = { 17000.0f, -9000.0f, 0.0f };
        SceneFrame turned = distant;
        const Vector3 sun = distant.frame.light.sunDirection;
        const double angle = 1.0e-6;
        turned.frame.light.sunDirection = { static_cast<float>(sun.x * std::cos(angle) - sun.y * std::sin(angle)), static_cast<float>(sun.x * std::sin(angle) + sun.y * std::cos(angle)), sun.z };
        SunMaps before;
        SunMaps after;
        Expect(PlanSunMaps(distant, tangents, settings, values, {}, before) && PlanSunMaps(turned, tangents, settings, values, {}, after), "the plans of a sun that turns");
        const std::array<double, 3> place = ViewToGround(distant.frame.groundToView, { 0.0, 0.0, 5.0 });

        for (uint32_t i = 0; i < before.count; i++) {
            for (uint32_t side = 0; side < 2; side++) {
                const double slipped = (Through(after.maps[i].groundToMap, place)[side] - Through(before.maps[i].groundToMap, place)[side]) * 1024.0;
                ExpectOf(std::abs(slipped - std::round(slipped)) < 0.03, "the grid slips little when the sun turns", i);
            }
        }
    }

    // Smaller maps and a larger one, one of them with five points, the two smallest without mixing: every square still holds
    // its part.
    for (const uint32_t size : { 256u, 512u, 1024u, 4096u }) {
        PassSettings low;
        low.shadowTextureSize = size;
        low.shadowSoft = size != 512;
        low.shadowBlendCascades = size >= 1024;
        SunMaps small;
        Expect(PlanSunMaps(frame, tangents, low, values, {}, small) && small.size == size && small.shadows.size == static_cast<float>(size), "the plan of maps of another size");

        for (uint32_t i = 0; i < small.count; i++) {
            ExpectOf(SunMapCovers(frame, tangents, low, small.maps[i].groundToMap, i, small.count, small.maps[i].nearest, small.maps[i].farthest), "a map of another size covers", size + i);
            ExpectOf(low.shadowBlendCascades || i == 0 || small.maps[i].nearest == small.maps[i - 1].farthest, "without the mixing a map starts at the split before", size + i);
        }
    }

    // Any sun, any view.
    for (const Vector3& sun : { Vector3{ 0.0f, 0.0f, -1.0f }, Vector3{ 0.0f, 0.0f, 1.0f }, Vector3{ 1.0f, 0.0f, 0.0f }, Vector3{ 0.0f, -1.0f, 0.0f }, Vector3{ 3.0e-4f, 0.0f, -1.0f }, Vector3{ 0.0f, 300.0f, -400.0f } }) {
        for (const PassView& wide : { PassView{ 0.9f, 0.5f }, PassView{ 1.0e-9f, 1.0e-9f }, PassView{ 1.0e9f, 1.0e9f }, PassView{ 30.0f, 1.0e-3f } }) {
            SceneFrame any = frame;
            any.frame.light.sunDirection = sun;
            SunMaps made;
            const bool planned = PlanSunMaps(any, wide, settings, values, {}, made) && made.count == 4 && AllFinite(made);
            Expect(planned, "a plan of numbers for any sun and any view");
            SunMaps soft;
            const bool softPlanned = PlanSunMaps(any, wide, settings, SunMapValues(), {}, soft) && soft.count == 4 && AllFinite(soft);
            Expect(softPlanned, "a plan with a width for any sun and any view");

            for (uint32_t i = 0; planned && i < made.count; i++) {
                ExpectOf(SunMapCovers(any, wide, settings, made.maps[i].groundToMap, i, made.count, made.maps[i].nearest, made.maps[i].farthest), "a map covers for any sun and any view", i);
            }

            for (uint32_t i = 0; softPlanned && i < soft.count; i++) {
                ExpectOf(SunMapCovers(any, wide, settings, soft.maps[i].groundToMap, i, soft.count, soft.maps[i].nearest, soft.maps[i].farthest), "a map with a width covers for any sun and any view", i);
            }
        }
    }

    // What is no number, and what cannot be: no map, and false.
    {
        const float nan = std::numeric_limits<float>::quiet_NaN();
        const float infinite = std::numeric_limits<float>::infinity();
        const auto refused = [&](const SceneFrame& bad, const PassView& badView, const SunMapValues& badValues) {
            SunMaps none;
            none.count = 3;
            none.shadows.count = 3;
            return !PlanSunMaps(bad, badView, settings, badValues, {}, none) && none.count == 0 && none.shadows.count == 0;
        };
        SceneFrame bad = frame;
        bad.frame.light.sunDirection = { 0.0f, 0.0f, 0.0f };
        Expect(refused(bad, tangents, values), "no sun, no map");
        bad.frame.light.sunDirection = { nan, 0.0f, -1.0f };
        Expect(refused(bad, tangents, values), "a sun that is no number");
        bad.frame.light.sunDirection = { infinite, 0.0f, -1.0f };
        Expect(refused(bad, tangents, values), "a sun without an end");
        bad = frame;
        bad.frame.groundToView.m[13] = nan;
        Expect(refused(bad, tangents, values), "a view that is no number");
        bad = frame;
        bad.frame.origin.x = infinite;
        Expect(refused(bad, tangents, values), "an origin without an end");
        Expect(refused(frame, { nan, 0.5f }, values) && refused(frame, { 0.9f, infinite }, values) && refused(frame, { 0.0f, 0.5f }, values) && refused(frame, { 0.9f, -0.5f }, values), "tangents that are none");
        SunMapValues badValues;
        badValues.splits = { 18.0f, 18.0f, 160.0f, 450.0f };
        Expect(refused(frame, tangents, badValues), "splits that do not grow");
        badValues.splits = { 0.0f, 18.0f, 160.0f, 450.0f };
        Expect(refused(frame, tangents, badValues), "a split at the eye");
        badValues.splits = { 18.0f, 55.0f, nan, 450.0f };
        Expect(refused(frame, tangents, badValues), "a split that is no number");
        badValues = {};
        badValues.casterReach = nan;
        Expect(refused(frame, tangents, badValues), "a reach that is no number");
        badValues.casterReach = -50.0f;
        SunMaps short_;
        Expect(PlanSunMaps(frame, tangents, settings, badValues, {}, short_) && AllFinite(short_) && HeldCorners(frame.frame.groundToView, tangents, short_.maps[0]).least >= 0.0, "a reach under 0 is none");
        Expect(!SunMapCovers(frame, { nan, 0.5f }, settings, short_.maps[0].groundToMap, 0, 4, 0.0f, 18.0f) && !SunMapCovers(frame, tangents, settings, short_.maps[0].groundToMap, 4, 4, 0.0f, 18.0f)
            && !SunMapCovers(frame, tangents, settings, short_.maps[0].groundToMap, 0, 4, nan, 18.0f) && !SunMapCovers(frame, tangents, settings, short_.maps[0].groundToMap, 0, 4, 20.0f, 18.0f),
            "what cannot be covered");
    }

    // A map of the caller: kept from a view a little away it still covers, and is read with its own numbers.
    {
        Expect(PlanSunMaps(frame, tangents, settings, values, {}, maps), "the plan again");
        SceneFrame moved = frame;
        moved.frame.groundToView = TurnedView(310.5 + 0.2, -120.25 + 0.1, 44.0, 0.7 + 0.003, -0.3);
        std::array<OwnSunMap, 3> own;
        own[2].given = true;
        own[2].groundToMap = maps.maps[2].groundToMap;
        own[2].farthest = 150.0f;
        own[2].size = 2048;
        SunMaps kept;
        Expect(PlanSunMaps(moved, tangents, settings, values, own, kept) && kept.count == 4 && kept.maps[2].given && kept.maps[2].covers && !kept.maps[1].given && !kept.maps[3].given, "a kept map that still covers");
        Expect(kept.maps[2].farthest == 150.0f && kept.maps[2].groundToMap.m == maps.maps[2].groundToMap.m && Near(kept.maps[3].nearest, 150.0f * 0.95f) && Near(kept.maps[2].halfSide, maps.maps[2].halfSide)
            && Near(kept.maps[2].depthRange, maps.maps[2].depthRange), "a kept map is taken as it is, with its split");

        for (const std::array<double, 3>& inView : { std::array<double, 3>{ 0.0, 0.0, 60.0 }, std::array<double, 3>{ 30.0, -12.0, 150.0 } }) {
            const std::array<double, 3> drawn = Through(kept.maps[2].groundToMap, ViewToGround(moved.frame.groundToView, inView));
            const std::array<double, 3> read = Through(kept.maps[2].viewToMap, inView);
            Expect(std::abs(drawn[0] - read[0]) < 2.0e-5 && std::abs(drawn[1] - read[1]) < 2.0e-5 && std::abs(drawn[2] - read[2]) < 2.0e-5, "a kept map is read where it was drawn");
        }

        // Drawn at another size than the settings give, it does not: the readers take one size for all.
        own[2].size = 1024;
        Expect(PlanSunMaps(moved, tangents, settings, values, own, kept) && kept.maps[2].given && !kept.maps[2].covers, "a kept map of another size does not cover");
        own[2].size = 2048;

        // From much farther, or turned away, it no longer does.
        moved.frame.groundToView = TurnedView(310.5 + 60.0, -120.25, 44.0, 0.7, -0.3);
        Expect(PlanSunMaps(moved, tangents, settings, values, own, kept) && kept.maps[2].given && !kept.maps[2].covers, "a kept map the eye has left");
        moved.frame.groundToView = TurnedView(310.5, -120.25, 44.0, 0.7 + 1.2, -0.3);
        Expect(PlanSunMaps(moved, tangents, settings, values, own, kept) && !kept.maps[2].covers, "a kept map the eye has turned away from");
        // A split under the one before is held above it.
        own[2].farthest = 10.0f;
        Expect(PlanSunMaps(frame, tangents, settings, values, own, kept) && kept.maps[2].farthest > kept.maps[1].farthest, "the split of a kept map is past the one before");
        own[2].farthest = std::numeric_limits<float>::quiet_NaN();
        Expect(!PlanSunMaps(frame, tangents, settings, values, own, kept) && kept.count == 0, "a kept map that is no number");

        // The margins count: a square that holds the corners and nothing more does not cover.
        Matrix tight = maps.maps[1].groundToMap;
        const Held held = HeldCorners(frame.frame.groundToView, tangents, maps.maps[1]);

        for (const uint32_t n : { 0u, 4u, 8u, 12u, 1u, 5u, 9u, 13u }) {
            tight.m[n] = static_cast<float>(tight.m[n] / held.side * 0.9995);
        }

        Expect(!SunMapCovers(frame, tangents, settings, tight, 1, 4, maps.maps[1].nearest, maps.maps[1].farthest), "a square without the margins does not cover");
        // The same square covers as any map but the last, and not as the last, which fades at its edges.
        Expect(SunMapCovers(frame, tangents, settings, maps.maps[1].groundToMap, 1, 4, maps.maps[1].nearest, maps.maps[1].farthest)
            && !SunMapCovers(frame, tangents, settings, maps.maps[1].groundToMap, 1, 2, maps.maps[1].nearest, maps.maps[1].farthest), "the last map needs the room of its fade");
        Expect(SunMapNearest(settings, 0, 99.0f) == 0.0f && Near(SunMapNearest(settings, 2, 100.0f), 95.0f), "where a map is first read");

        // Each margin by itself: the square moved until the farthest corner is just inside what is left of a side, then
        // half a margin of the points further, then half a margin of the normal.
        const SunMap& second = maps.maps[1];
        const double scale = std::sqrt(static_cast<double>(second.groundToMap.m[0]) * second.groundToMap.m[0] + static_cast<double>(second.groundToMap.m[4]) * second.groundToMap.m[4]
            + static_cast<double>(second.groundToMap.m[8]) * second.groundToMap.m[8]);
        const double deep = 1.0 / second.depthRange;
        const double normalMargin = 0.1 + 0.01 * second.farthest;
        const double pointsMargin = 2.0 * (2.5 + 1.0) / 2048.0;
        double most = -2.0;
        double deepest = -2.0;

        for (const double depth : { static_cast<double>(second.nearest), static_cast<double>(second.farthest) }) {
            for (const double across : { -1.0, 1.0 }) {
                for (const double up : { -1.0, 1.0 }) {
                    const std::array<double, 3> at = Through(second.groundToMap, ViewToGround(frame.frame.groundToView, { across * tangents.tangentAcross * depth, up * tangents.tangentUp * depth, depth }));
                    most = std::max(most, at[0]);
                    deepest = std::max(deepest, at[2]);
                }
            }
        }

        const auto shifted = [&](uint32_t row, double by) {
            Matrix other = second.groundToMap;
            other.m[12 + row] = static_cast<float>(other.m[12 + row] + by);
            return SunMapCovers(frame, tangents, settings, other, 1, 4, second.nearest, second.farthest);
        };
        const double sideLeft = 1.0 - pointsMargin - normalMargin * scale - most;
        const double depthLeft = 1.0 - normalMargin * deep - deepest;
        Expect(sideLeft > 0.0 && depthLeft > 0.0 && shifted(0, sideLeft - 1.0e-3) && shifted(2, depthLeft - 1.0e-3), "a square moved to the end of its margins still covers");
        Expect(!shifted(0, sideLeft + 0.5 * pointsMargin), "half the margin of the points is not enough");
        Expect(!shifted(0, sideLeft + 0.5 * normalMargin * scale), "half the margin of the normal is not enough");
        Expect(!shifted(2, depthLeft + 0.5 * normalMargin * deep), "half the margin of the normal is not enough at the far end of the depths");
        Expect(!shifted(2, depthLeft + normalMargin * deep + 1.0e-3), "a corner past the far end of the depths is not held");
    }
}

/// The width of the edge of a straight shadow in map @p index, 10 to 90 percent, in texels: the points of the block of the
/// mask, spread as its program does and read through a filter that compares, over a map whose texels are whole in the shadow
/// or whole out of it. Mean over some ways the edge may lie.
double EdgeInTexels(const Bytes& mask, uint32_t index, uint32_t size) {
    constexpr uint32_t POINTS = 32;
    constexpr uint32_t WAYS = 5;
    constexpr double FARTHEST = 6.0;
    constexpr double STEP = 0.1;
    std::array<std::array<double, 2>, POINTS> points;

    for (uint32_t i = 0; i < POINTS; i++) {
        for (uint32_t side = 0; side < 2; side++) {
            points[i][side] = static_cast<double>(FloatAt(mask, 30 + i / 2, (i % 2) * 2 + side)) * 4.0 / (index + 1.0) * size;
        }
    }

    double sum = 0.0;

    for (uint32_t way = 0; way < WAYS; way++) {
        const double turn = (0.1 + 0.3 * way);
        const double x = std::cos(turn);
        const double y = std::sin(turn);
        const auto lit = [&](double column, double line) { return (column + 0.5) * x + (line + 0.5) * y >= 0.13 * way ? 1.0 : 0.0; };
        double before = 0.0;
        double low = -FARTHEST;
        double high = FARTHEST;

        for (double from = -FARTHEST; from < FARTHEST; from += STEP) {
            double light = 0.0;
            uint32_t reads = 0;

            for (double along = 0.0; along < 20.0; along += 0.77) {
                for (const std::array<double, 2>& point : points) {
                    const double column = from * x - along * y + point[0] - 0.5;
                    const double line = from * y + along * x + point[1] - 0.5;
                    const double left = std::floor(column);
                    const double top = std::floor(line);
                    const double right = column - left;
                    const double under = line - top;
                    light += (lit(left, top) * (1.0 - right) + lit(left + 1.0, top) * right) * (1.0 - under) + (lit(left, top + 1.0) * (1.0 - right) + lit(left + 1.0, top + 1.0) * right) * under;
                    reads++;
                }
            }

            light /= reads;
            low = before < 0.1 && light >= 0.1 ? from - STEP * (light - 0.1) / (light - before) : low;
            high = before < 0.9 && light >= 0.9 ? from - STEP * (light - 0.9) / (light - before) : high;
            before = light;
        }

        sum += high - low;
    }

    return sum / WAYS;
}

/// Whether two plans give the draws and the readers the same numbers.
bool SamePlan(const SunMaps& a, const SunMaps& b) {
    bool same = a.count == b.count && a.size == b.size;

    for (uint32_t i = 0; same && i < a.count; i++) {
        same = a.maps[i].groundToMap.m == b.maps[i].groundToMap.m && a.maps[i].viewToMap.m == b.maps[i].viewToMap.m && a.maps[i].halfSide == b.maps[i].halfSide && a.maps[i].slopeBias == b.maps[i].slopeBias;
    }

    return same;
}

void CheckSoftEdge() {
    const PassView tangents = { 0.9f, 0.5f };
    SceneFrame frame = SomeFrame();
    frame.frame.groundToView = TurnedView(310.5, -120.25, 44.0, 0.7, -0.3);
    frame.frame.light.sunDirection = { -0.62f, -0.62f, -0.481f };
    SunMapValues asTheProgram;
    asTheProgram.softEdge = 0.0f;
    printf("width of the edges, in the units of the view, as the program does and with the default of %.2f\n", SunMapValues().softEdge);

    // The points are counted in texels: one size tells the width in texels at all of them.
    std::array<double, MAX_SHADOW_MAPS> edgeTexels;
    {
        SunMaps maps;
        Bytes mask(SHADOW_MASK_BYTES);
        Expect(PlanSunMaps(frame, tangents, PassSettings(), asTheProgram, {}, maps) && FillShadowMask(frame, PassSettings(), maps.shadows, mask), "the points of the mask");

        for (uint32_t i = 0; i < MAX_SHADOW_MAPS; i++) {
            edgeTexels[i] = EdgeInTexels(mask, i, 2048);
        }
    }

    for (uint32_t count = 1; count <= MAX_SHADOW_MAPS; count++) {
        for (const uint32_t size : { 512u, 1024u, 2048u, 4096u }) {
            PassSettings settings;
            settings.shadowMaps = count;
            settings.shadowTextureSize = size;
            SunMaps plain;
            SunMaps wide;
            Bytes mask(SHADOW_MASK_BYTES);
            Bytes plainMask(SHADOW_MASK_BYTES);
            Expect(PlanSunMaps(frame, tangents, settings, asTheProgram, {}, plain) && PlanSunMaps(frame, tangents, settings, SunMapValues(), {}, wide) && wide.count == count
                && FillShadowMask(frame, settings, wide.shadows, mask) && FillShadowMask(frame, settings, plain.shadows, plainMask), "the plans with and without a width");
            Expect(std::equal(mask.begin() + 30 * ROW, mask.end(), plainMask.begin() + 30 * ROW), "the points of the program stay as they are");
            printf("  %u of %4u:", count, size);

            for (uint32_t i = 0; i < count; i++) {
                const SunMap& map = wide.maps[i];
                const uint32_t at = count * 100000 + size * 10 + i;
                const double edge = edgeTexels[i] * map.texel;
                const bool grown = map.halfSide > plain.maps[i].halfSide;
                printf("  to %.0f: %.3f %.3f", map.farthest, plain.maps[i].edge, edge);
                ExpectOf(std::abs(edge - map.edge) < 0.04 * map.edge, "the edge is as wide as the map says", at);
                ExpectOf(edge > 0.22 * 0.96 && (!grown || edge < 0.22 * 1.04), "a larger square gives the width that is asked for", at);
                ExpectOf(grown == (plain.maps[i].edge < 0.2199f) && map.halfSide >= plain.maps[i].halfSide && map.farthest == plain.maps[i].farthest && map.depthRange == plain.maps[i].depthRange,
                    "only a map whose edge is too narrow is made larger", at);
                // What the points and the filter read beside the part of the view is still in the square, and the bias follows the texel.
                const Held held = HeldCorners(frame.frame.groundToView, tangents, map);
                const double reach = std::max(4.0 / (i + 1), 1.41421356) + 0.5;
                ExpectOf(map.covers && SunMapCovers(frame, tangents, settings, map.groundToMap, i, count, map.nearest, map.farthest)
                    && held.side + 2.0 * (reach + 1.0) / size + (0.1 + 0.01 * map.farthest) / map.halfSide <= (i + 1 == count ? 0.8 : 1.0) + 1.0e-5, "a larger square keeps the margins of the readers", at);
                ExpectOf(std::abs(map.slopeBias - std::max(1.41421356 + 0.5, reach - 0.1 / (2.0 * map.halfSide / size))) < 1.0e-3, "the slope bias is that of the larger texel", at);
            }

            printf("\n");

            // Another width, and what is no width.
            SunMapValues other;
            other.softEdge = 0.5f;
            SunMaps wider;
            Expect(PlanSunMaps(frame, tangents, settings, other, {}, wider) && std::all_of(wider.maps.begin(), wider.maps.begin() + count, [](const SunMap& map) { return map.edge > 0.499f; }), "a wider edge");
            other.softEdge = -1.0f;
            Expect(PlanSunMaps(frame, tangents, settings, other, {}, wider) && SamePlan(wider, plain), "a width under 0 is none");

            // Five points: nothing changes.
            settings.shadowSoft = false;
            SunMaps hard;
            Expect(PlanSunMaps(frame, tangents, settings, asTheProgram, {}, hard) && PlanSunMaps(frame, tangents, settings, SunMapValues(), {}, wider) && SamePlan(wider, hard), "the width is for the soft shadows alone");
        }
    }

    // While the eye moves and turns, the larger squares keep their size to the last bit and move by whole texels.
    for (const uint32_t size : { 2048u, 4096u }) {
        PassSettings settings;
        settings.shadowTextureSize = size;
        SunMaps first;
        Expect(PlanSunMaps(frame, tangents, settings, SunMapValues(), {}, first), "the plan of a view that will move");

        for (uint32_t step = 1; step <= 8; step++) {
            SceneFrame moved = frame;
            moved.frame.groundToView = TurnedView(310.5 + 1.37 * step, -120.25 - 0.81 * step, 44.0 + 0.3 * step, 0.7 + 0.6 * step, -0.3 + 0.05 * step);
            SunMaps after;
            Expect(PlanSunMaps(moved, tangents, settings, SunMapValues(), {}, after), "the plan of a view that moved, with a width");

            for (uint32_t i = 0; i < first.count; i++) {
                ExpectOf(after.maps[i].halfSide == first.maps[i].halfSide && after.maps[i].texel == first.maps[i].texel && after.maps[i].depthRange == first.maps[i].depthRange
                    && after.maps[i].slopeBias == first.maps[i].slopeBias, "a larger square keeps its size while the eye moves and turns", size * 10 + i);

                for (uint32_t side = 0; side < 2; side++) {
                    const double texels = (static_cast<double>(after.maps[i].groundToMap.m[12 + side]) - first.maps[i].groundToMap.m[12 + side]) * size * 0.5;
                    ExpectOf(std::abs(texels - std::round(texels)) < 0.03, "a larger square moves by whole texels", size * 10 + i);
                }
            }
        }
    }

    // The width is held, and has to be a number.
    SunMapValues values;
    SunMaps most;
    SunMaps held;
    values.softEdge = LARGEST_SOFT_EDGE;
    Expect(PlanSunMaps(frame, tangents, PassSettings(), values, {}, most), "the largest width");
    values.softEdge = 1.0e9f;
    Expect(PlanSunMaps(frame, tangents, PassSettings(), values, {}, held) && SamePlan(held, most), "a width past the largest is held");

    for (const float none : { std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity() }) {
        values.softEdge = none;
        Expect(!PlanSunMaps(frame, tangents, PassSettings(), values, {}, held) && held.count == 0, "a width that is no number");
    }

    // A map of the caller keeps its square, and says the edge its own texel gives.
    SunMaps plain;
    Expect(PlanSunMaps(frame, tangents, PassSettings(), asTheProgram, {}, plain), "the plan of a map to keep");
    const OwnSunMap own = { true, plain.maps[0].groundToMap, plain.maps[0].farthest, plain.size };
    Expect(PlanSunMaps(frame, tangents, PassSettings(), SunMapValues(), { &own, 1 }, held) && held.maps[0].given && held.maps[0].covers && Near(held.maps[0].halfSide, plain.maps[0].halfSide)
        && Near(held.maps[0].edge, plain.maps[0].edge) && held.maps[1].halfSide > plain.maps[1].halfSide, "a kept map is not made larger");
}

void CheckSunCasters() {
    SceneFrame frame = SomeFrame();
    frame.frame.groundToView = TurnedView(10.0, 20.0, 30.0, 0.4, -0.2);
    const PassSettings settings;
    SunMaps maps;
    Expect(PlanSunMaps(frame, { 0.9f, 0.5f }, settings, {}, {}, maps), "a plan for what casts");
    const SunMap& map = maps.maps[1];

    // The programs by kind.
    struct Pair {
        SunCasterPlaces places;
        uint32_t opaque;
        uint32_t inputs;
    };

    for (const Pair& pair : { Pair{ SunCasterPlaces::One, 0, 1 }, Pair{ SunCasterPlaces::Numbered, 1, 2 }, Pair{ SunCasterPlaces::Copies, 8, 1 }, Pair{ SunCasterPlaces::CopiesOneBone, 24, 3 },
             Pair{ SunCasterPlaces::CopiesFourBones, 40, 3 } }) {
        for (const bool cut : { false, true }) {
            for (const bool fading : { false, true }) {
                SunCasterKind kind;
                kind.places = pair.places;
                kind.cover = cut ? SunCasterCover::CutOut : SunCasterCover::Opaque;
                kind.fading = fading;
                ProgramPair programs;
                Expect(ChooseSunCasterPrograms(kind, programs) == SunCasterChoice::Chosen && programs.vertex == ProgramName{ "shadowmap", pair.opaque + (cut ? 4u : 0u), Stage::Vertex }
                    && programs.pixel == ProgramName{ "shadowmapsl", (cut ? 1u : 0u) + (fading ? 2u : 0u), Stage::Pixel }, "the programs of a kind that casts");
                std::array<SunCasterInput, MAX_SUN_CASTER_INPUTS> inputs;
                const uint32_t count = ListSunCasterInputs(kind, inputs);
                Expect(count == pair.inputs + (cut ? 1u : 0u) && inputs[0] == SunCasterInput::Place && (!cut || inputs[count - 1] == SunCasterInput::Coordinates), "the vertices of a kind that casts");
                Expect(pair.inputs != 2 || inputs[1] == SunCasterInput::PlacementNumber, "the number of a placement comes after the place");
                Expect(pair.inputs != 3 || (inputs[1] == SunCasterInput::Weights && inputs[SUN_CASTER_BONES_LOCATION] == SunCasterInput::Bones), "the bones are where the translation looks for them");
                Expect(ListSunCasterInputs(kind, std::span<SunCasterInput>(inputs.data(), MAX_SUN_CASTER_INPUTS - 1)) == 0, "no list without room");
            }
        }
    }

    {
        SunCasterKind kind;
        ProgramPair programs = { { "x", 1, Stage::Vertex }, { "y", 2, Stage::Pixel } };
        std::array<SunCasterInput, MAX_SUN_CASTER_INPUTS> inputs;
        kind.cover = SunCasterCover::Blended;
        Expect(ChooseSunCasterPrograms(kind, programs) == SunCasterChoice::Blended && programs == ProgramPair() && ListSunCasterInputs(kind, inputs) == 0, "a blended batch casts nothing");
        kind.cover = SunCasterCover::CutOut;
        kind.writesDepth = false;
        Expect(ChooseSunCasterPrograms(kind, programs) == SunCasterChoice::NoDepth && programs == ProgramPair(), "a batch that writes no depth casts nothing");
        kind.writesDepth = true;
        kind.inView = true;
        Expect(ChooseSunCasterPrograms(kind, programs) == SunCasterChoice::InView && programs == ProgramPair(), "vertices in view space have no program for the maps");
    }

    // The block: a vertex through its rows lands where the map says.
    Matrix toGround;
    toGround.m = { 0.0f, 2.0f, 0.0f, 0.0f, -2.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f, 0.0f, 15.0f, -4.0f, 6.5f, 1.0f };
    const auto rowDot = [](const Bytes& block, size_t row, const std::array<double, 3>& place) { return FloatAt(block, row, 0) * place[0] + FloatAt(block, row, 1) * place[1] + FloatAt(block, row, 2) * place[2] + FloatAt(block, row, 3); };
    const auto through = [&](const Bytes& block, size_t placement, const std::array<double, 3>& vertex) {
        const std::array<double, 3> ground = { rowDot(block, placement, vertex), rowDot(block, placement + 1, vertex), rowDot(block, placement + 2, vertex) };
        const std::array<double, 3> sun = { rowDot(block, 3, ground), rowDot(block, 4, ground), rowDot(block, 5, ground) };
        return std::array<double, 3>{ rowDot(block, 6, sun), rowDot(block, 7, sun), rowDot(block, 8, sun) };
    };
    const auto lands = [&](const Bytes& block, size_t placement, const Matrix& placed) {
        const std::array<double, 3> vertex = { 1.5, -0.5, 2.0 };
        const std::array<double, 3> at = through(block, placement, vertex);
        const std::array<double, 3> wanted = Through(map.groundToMap, Through(placed, vertex));
        return std::abs(at[0] - wanted[0]) < 1.0e-4 && std::abs(at[1] - wanted[1]) < 1.0e-4 && std::abs(at[2] - wanted[2]) < 1.0e-4;
    };

    const Bytes one = Filled(SUN_CASTER_START_BYTES, [&](std::span<std::byte> to) { return FillSunCaster(map, toGround, to); }, "the block of what casts");
    Expect(lands(one, 0, toGround) && RowIs(one, 9, 0.0f, 0.0f, 0.0f, 1.0f) && RowsAreZero(one, 10, 10) && WordAt(one, 11 * ROW) == 1, "a vertex lands in the map where the plan says");
    Expect(Near(FloatAt(one, 3, 0) * FloatAt(one, 3, 0) + FloatAt(one, 3, 1) * FloatAt(one, 3, 1) + FloatAt(one, 3, 2) * FloatAt(one, 3, 2), 1.0f) && Near(FloatAt(one, 6, 0), 1.0f / map.halfSide)
        && FloatAt(one, 6, 1) == 0.0f && FloatAt(one, 6, 3) == 0.0f && Near(FloatAt(one, 8, 2), 1.0f / map.depthRange), "the turn and the scale of the map are apart");
    SunMap broken = map;
    broken.groundToMap.m[0] = broken.groundToMap.m[4] = broken.groundToMap.m[8] = 0.0f;
    Bytes refusedBlock(SUN_CASTER_START_BYTES, UNTOUCHED);
    Expect(!FillSunCaster(broken, toGround, refusedBlock) && refusedBlock[0] == UNTOUCHED, "a map without a side fills no block");
    broken = map;
    broken.groundToMap.m[12] = std::numeric_limits<float>::quiet_NaN();
    Expect(!FillSunCaster(broken, toGround, refusedBlock) && refusedBlock[0] == UNTOUCHED, "a map that is no number fills no block");

    // Copies, without and with bones.
    Matrix second = toGround;
    second.m[12] = -40.0f;
    const std::array<Matrix, 2> copies = { toGround, second };
    std::array<ModelBone, 6> bones;

    for (uint32_t i = 0; i < bones.size(); i++) {
        bones[i].rows[3] = 1.0f + i;
    }

    Expect(SunCasterCopiesBytes(SunCasterPlaces::Copies, false, 2, 3) == 192 + 2 * 48 && SunCasterCopiesBytes(SunCasterPlaces::CopiesOneBone, false, 2, 3) == 192 + 2 * 4 * 48
        && SunCasterCopiesBytes(SunCasterPlaces::CopiesFourBones, false, 2, 0) == 192 + 2 * 2 * 48 && SunCasterCopiesBytes(SunCasterPlaces::CopiesFourBones, true, 2, 3) == 192 + 2 * 48, "the size of the block of copies");
    const Bytes plain = Filled(SunCasterCopiesBytes(SunCasterPlaces::Copies, false, 2, 0), [&](std::span<std::byte> to) { return FillSunCasterCopies(map, SunCasterPlaces::Copies, false, copies, 0, {}, to); },
        "the block of copies without bones");
    Expect(WordAt(plain, 11 * ROW) == 1 && lands(plain, 12, toGround) && lands(plain, 15, second), "a copy lands where its placement says");
    const Bytes boned = Filled(SunCasterCopiesBytes(SunCasterPlaces::CopiesFourBones, false, 2, 3),
        [&](std::span<std::byte> to) { return FillSunCasterCopies(map, SunCasterPlaces::CopiesFourBones, false, copies, 3, bones, to); }, "the block of copies with bones");
    Expect(WordAt(boned, 11 * ROW) == 4 && lands(boned, 12, toGround) && lands(boned, 12 + 12, second) && FloatAt(boned, 15, 3) == 1.0f && FloatAt(boned, 21, 3) == 3.0f && FloatAt(boned, 27, 3) == 4.0f
        && FloatAt(boned, 33, 3) == 6.0f, "the bones of a copy follow its placement");
    const Bytes still = Filled(SunCasterCopiesBytes(SunCasterPlaces::CopiesOneBone, false, 2, 0),
        [&](std::span<std::byte> to) { return FillSunCasterCopies(map, SunCasterPlaces::CopiesOneBone, false, copies, 0, {}, to); }, "the block of copies with no bone to give");
    Expect(WordAt(still, 11 * ROW) == 2 && RowIs(still, 15, 1.0f, 0.0f, 0.0f, 0.0f) && RowIs(still, 16, 0.0f, 1.0f, 0.0f, 0.0f) && RowIs(still, 17, 0.0f, 0.0f, 1.0f, 0.0f) && lands(still, 18, second),
        "a model without bones gets one that moves nothing");
    const Bytes apart = Filled(SunCasterCopiesBytes(SunCasterPlaces::CopiesFourBones, true, 2, 3),
        [&](std::span<std::byte> to) { return FillSunCasterCopies(map, SunCasterPlaces::CopiesFourBones, true, copies, 3, {}, to); }, "the block of copies with the bones apart");
    Expect(WordAt(apart, 11 * ROW) == 1 && lands(apart, 15, second), "with the bones apart a copy has one matrix");

    Bytes room(SUN_CASTER_START_BYTES + SUN_CASTER_MAX_MATRICES * SUN_CASTER_MATRIX_BYTES + 96, UNTOUCHED);
    Expect(!FillSunCasterCopies(map, SunCasterPlaces::CopiesFourBones, true, copies, 3, bones, room) && !FillSunCasterCopies(map, SunCasterPlaces::CopiesFourBones, false, copies, 2, bones, room)
        && !FillSunCasterCopies(map, SunCasterPlaces::Copies, false, copies, 3, bones, room) && !FillSunCasterCopies(map, SunCasterPlaces::One, false, copies, 0, {}, room)
        && !FillSunCasterCopies(map, SunCasterPlaces::Copies, false, {}, 0, {}, room) && room[0] == UNTOUCHED, "bones that are not as many as said, and no copy");
    const std::vector<Matrix> many(SUN_CASTER_MAX_MATRICES + 1);
    Expect(!FillSunCasterCopies(map, SunCasterPlaces::Copies, false, many, 0, {}, room) && room[0] == UNTOUCHED
        && FillSunCasterCopies(map, SunCasterPlaces::Copies, false, std::span<const Matrix>(many.data(), SUN_CASTER_MAX_MATRICES), 0, {}, room), "the most matrices a block holds");

    // The programs that take their placements from a buffer apply the start of the block after them: placements that lead
    // to ground space go with a matrix that changes nothing.
    const Bytes afterPlacement = Filled(SUN_CASTER_START_BYTES, [&](std::span<std::byte> to) { return FillSunCaster(map, Matrix{}, to); }, "the block of numbered placements");
    Expect(RowIs(afterPlacement, 0, 1.0f, 0.0f, 0.0f, 0.0f) && RowIs(afterPlacement, 1, 0.0f, 1.0f, 0.0f, 0.0f) && RowIs(afterPlacement, 2, 0.0f, 0.0f, 1.0f, 0.0f) && lands(afterPlacement, 0, Matrix{}),
        "placements that lead to ground space are followed by a matrix that changes nothing");
    const Bytes numbered = Filled(SUN_CASTER_PLACEMENT_BYTES, [&](std::span<std::byte> to) { return FillSunCasterPlacement(toGround, to); }, "a placement of the buffer");
    Expect(RowIs(numbered, 0, 0.0f, -2.0f, 0.0f, 15.0f) && RowIs(numbered, 1, 2.0f, 0.0f, 0.0f, -4.0f) && RowIs(numbered, 2, 0.0f, 0.0f, 2.0f, 6.5f) && RowIs(numbered, 3, 0.0f, 0.0f, 0.0f, 1.0f), "the rows of a placement");

    const Bytes fade = Filled(SUN_CASTER_FADE_BYTES, [](std::span<std::byte> to) { return FillSunCasterFade(0.25f, to); }, "the block of a batch that fades");
    Bytes fadeMore(SUN_CASTER_FADE_BYTES);
    Expect(RowIs(fade, 0, 0.25f, 0.0f, 0.0f, 0.0f) && FillSunCasterFade(7.0f, fadeMore) && FloatAt(fadeMore, 0, 0) == 1.0f && FillSunCasterFade(-1.0f, fadeMore) && FloatAt(fadeMore, 0, 0) == 0.0f
        && FillSunCasterFade(std::numeric_limits<float>::quiet_NaN(), fadeMore) && FloatAt(fadeMore, 0, 0) == 1.0f, "the share that is drawn is held between 0 and 1");

    // The records.
    SunCasterBlocks blocks;
    blocks.places = 0x3000;
    blocks.unread = UNREAD;
    const Bytes vertex = Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillSunCasterVertexRecord(blocks, to); }, "the vertex record of what casts");
    Expect(AddressAt(vertex, 0) == 0x3000 && AddressAt(vertex, 8) == UNREAD && AddressAt(vertex, RECORD_BONES_BYTE) == 0 && AddressAt(vertex, RECORD_FIRST_BONES_BYTE) == 0, "the places in the record");
    blocks.bones = 0x8000;
    blocks.firstBones = 0x9004;
    Bytes withBones(RECORD_BYTES);
    Expect(FillSunCasterVertexRecord(blocks, withBones) && AddressAt(withBones, RECORD_BONES_BYTE) == 0x8000 && AddressAt(withBones, RECORD_FIRST_BONES_BYTE) == 0x9004, "the bones apart in the record");
    blocks.firstBones = 0;
    Expect(!FillSunCasterVertexRecord(blocks, withBones), "the bones without their first ones");
    blocks.firstBones = 0x9004;
    blocks.bones = 0x8008;
    Expect(!FillSunCasterVertexRecord(blocks, withBones), "bones at an address that is no multiple of 16");
    blocks.bones = 0;
    blocks.firstBones = 0;
    const Bytes pixel = Filled(RECORD_BYTES, [&](std::span<std::byte> to) { return FillSunCasterPixelRecord(blocks, 77, 5, 10, to); }, "the pixel record of what casts");
    Expect(ImageAt(pixel, 0) == 77 && ImageAt(pixel, 1) == 10 && SamplerAt(pixel, 0) == 5 && AddressAt(pixel, 8) == UNREAD, "the picture that cuts, in the record");
    blocks.fade = 0x6000;
    Bytes fading(RECORD_BYTES);
    Expect(FillSunCasterPixelRecord(blocks, 77, 5, 10, fading) && AddressAt(fading, 8) == 0x6000 && AddressAt(fading, 0) == UNREAD, "the block of the fade in the record");

    TranslateOptions options;
    options.bonesApart = true;
    TranslateOptions caster = options;
    caster.sunCaster = true;
    Expect(options.Key() != caster.Key() && !(options == caster), "a program translated for the maps is kept apart");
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
    CheckSunMaps();
    CheckSoftEdge();
    CheckSunCasters();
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

    // What casts into the maps of the sun: every kind has its pair, whose vertex program reads the block of the places and
    // the vertices of the list, no more and no less, and whose pixel program reads the picture that cuts and the block of
    // the fade where the kind has them.
    std::set<uint32_t> casterVertices;
    std::set<uint32_t> casterBones;

    for (const SunCasterPlaces places : { SunCasterPlaces::One, SunCasterPlaces::Numbered, SunCasterPlaces::Copies, SunCasterPlaces::CopiesOneBone, SunCasterPlaces::CopiesFourBones }) {
        for (const SunCasterCover cover : { SunCasterCover::Opaque, SunCasterCover::CutOut }) {
            for (const bool fading : { false, true }) {
                SunCasterKind kind;
                kind.places = places;
                kind.cover = cover;
                kind.fading = fading;
                ProgramPair programs;
                ChooseSunCasterPrograms(kind, programs);
                std::array<SunCasterInput, MAX_SUN_CASTER_INPUTS> inputs;
                const uint32_t count = ListSunCasterInputs(kind, inputs);
                std::set<uint32_t> vertex = { 0 };

                for (uint32_t location = 0; location < count; location++) {
                    vertex.insert(300 + location);
                }

                std::set<uint32_t> pixel;

                if (cover == SunCasterCover::CutOut) {
                    pixel = { 100, 200 };
                }

                if (fading) {
                    pixel.insert(1);
                }

                wanted.push_back({ programs.vertex, vertex, vertex, places == SunCasterPlaces::Numbered, "a vertex program of what casts" });
                wanted.push_back({ programs.pixel, pixel, pixel, false, "a pixel program of what casts" });
                casterVertices.insert(programs.vertex.entry);

                if (places == SunCasterPlaces::CopiesOneBone || places == SunCasterPlaces::CopiesFourBones) {
                    casterBones.insert(programs.vertex.entry);
                }
            }
        }
    }

    uint32_t castersApart = 0;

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

        // The vertex programs of what casts, translated with the bones apart: those with bones read them through the record
        // and no longer in their block, the others stay as they were.
        if (SameName("shadowmap", name) && container.ProgramStage() == Stage::Vertex) {
            for (const uint32_t entry : casterVertices) {
                std::vector<std::byte> program;
                Translation plain;
                Translation apart;
                TranslateOptions options;
                options.bonesApart = true;
                options.sunCaster = true;
                std::string message;
                const bool translated = container.Present(entry) && container.Program(entry, program, nullptr) && Translate(program, {}, plain, nullptr) && Translate(program, options, apart, &message);
                ExpectOf(translated, "a vertex program of what casts translates with the bones apart", entry);

                if (!translated) {
                    printf("       %s\n", message.c_str());
                    continue;
                }

                const bool bones = casterBones.count(entry) != 0;
                ExpectOf(apart.readsBonesApart == bones && !apart.readsPreviousBonesApart && (bones || apart.spirv == plain.spirv), "only what casts with bones reads them apart", entry);
                ExpectOf(!validator.Available() || validator.Validate(apart.spirv, message), "a program of what casts is valid with the bones apart", entry);
                // The same vertices, and still the block: the placements stay in it.
                const std::set<uint32_t> before = ReadsOf(plain.spirv, Stage::Vertex).places;
                const std::set<uint32_t> after = ReadsOf(apart.spirv, Stage::Vertex).places;
                ExpectOf(after.count(0) == 1 && std::set<uint32_t>(before.lower_bound(300), before.end()) == std::set<uint32_t>(after.lower_bound(300), after.end()),
                    "the bones apart change no vertex of what casts and keep its block", entry);
                // The layout of a model's block is another: these programs are refused with it, not read wrongly.
                TranslateOptions model;
                model.bonesApart = true;
                Translation wrong;
                ExpectOf(!bones || !Translate(program, model, wrong, nullptr), "what casts with bones is refused as a model of the colours", entry);
                castersApart += bones;
            }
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

    Expect(castersApart == 4, "the four vertex programs of what casts with bones are found");
    printf("pass programs of the folder: %u checked; capabilities:", checked);

    for (const uint32_t capability : capabilities) {
        printf(" %u", capability);
    }

    printf("\n");
    return g_failures;
}

} // namespace ModernProgramsTest
