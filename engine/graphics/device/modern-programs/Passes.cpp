#include "engine/graphics/device/modern-programs/Passes.h"

#include <algorithm>
#include <cmath>
#include "engine/graphics/device/modern-programs/SceneBlocks.h"

namespace ModernPrograms {

namespace {

// ---------------------------------------------------------------------------------------------------------------
// The files of the programs, the same names for both stages where a pass has both.
// ---------------------------------------------------------------------------------------------------------------

constexpr std::string_view OCCLUSION_VERTEX = "assao";
constexpr std::string_view OCCLUSION_DEPTHS = "assao_preparedepths";
constexpr std::string_view OCCLUSION_DEPTH_LEVEL = "assao_preparedepthmip";
constexpr std::string_view OCCLUSION_BASE = "assao_generateq3base";
constexpr std::string_view OCCLUSION_IMPORTANCE = "assao_generateimportancemap";
constexpr std::string_view OCCLUSION_IMPORTANCE_SPREAD = "assao_postprocessimportancemapa";
constexpr std::string_view OCCLUSION_IMPORTANCE_SUM = "assao_postprocessimportancemapb";
constexpr std::string_view OCCLUSION_BLUR = "assao_smartblur";
constexpr std::string_view OCCLUSION_APPLY = "assao_apply";
/// By PassSettings::ssao less one.
constexpr std::string_view OCCLUSION_LAYER[] = { "assao_generateq0", "assao_generateq1", "assao_generateq2", "assao_generateq3" };
constexpr std::string_view MASK_CONTAINER = "shadowmask";
constexpr std::string_view LAMP_VERTEX = "lightbuffer";
constexpr std::string_view LAMP_PIXEL = "lightbufferomni";
/// The files of the prepass that have an entry with motion one further, in both stages.
constexpr std::string_view WITH_MOTION[] = { "prepassterrain", "prepassterrainlow", "prepassmapobj", "prepassmodel2" };

constexpr uint32_t SSAO_LEVELS = 4;
constexpr uint32_t SSAO_ADAPTIVE = 4;
constexpr uint32_t MAX_BLURS = 2;

/// The half depths have a last level only from this size on.
static_assert(((SMALLEST_OCCLUSION_SIDE + 1) / 2) >> (OCCLUSION_DEPTH_LEVELS - 1) == 1 && (SMALLEST_OCCLUSION_SIDE / 2) >> (OCCLUSION_DEPTH_LEVELS - 1) == 0);

uint32_t Level(const PassSettings& settings, uint32_t width, uint32_t height) {
    return std::max(width, height) < SMALLEST_OCCLUSION_SIDE ? 0 : std::min(settings.ssao, SSAO_LEVELS);
}

/// The adaptive level reads the layers while it makes them again: it cannot write them itself, so it is smoothed once at least.
uint32_t Blurs(const PassSettings& settings, uint32_t width, uint32_t height) {
    const uint32_t blurs = std::min(settings.ssaoBlur, MAX_BLURS);
    return Level(settings, width, height) == SSAO_ADAPTIVE ? std::max(blurs, 1u) : blurs;
}

uint32_t Maps(const PassSettings& settings) {
    return std::min(settings.shadowMaps, MAX_SHADOW_MAPS);
}

ProgramPair Screen(std::string_view vertex, std::string_view pixel) {
    return { { vertex, 0, Stage::Vertex }, { pixel, 0, Stage::Pixel } };
}

/// A whole number where the programs read one from a row of floats.
float AsFloat(uint32_t word) {
    float value;
    std::memcpy(&value, &word, sizeof(value));
    return value;
}

// ---------------------------------------------------------------------------------------------------------------
// The blocks, row by row
// ---------------------------------------------------------------------------------------------------------------

// The programs of the occlusion are made after ASSAO, Intel's adaptive screen space ambient occlusion
// (https://github.com/GameTechDev/ASSAO), and what follows its source here is under its licence, below: the rows of
// OcclusionBlock, which are those of its constants; the formulas and the numbers FillOcclusion puts in them, but for its two
// factors of the depth, left at 0; the order of the draws of PlanOcclusion, with one smoothing at least at the adaptive
// level; the registers of FillOcclusionRecord; and in Passes.h the defaults of OcclusionValues.
//
// The levels of the picture are not all as there. ASSAO makes the smaller half depths for its two highest qualities alone,
// and at its low one, PassSettings::ssao at 1 here, it widens the near limit of the radius by 1.5, smooths once at most
// with a plain blur and puts the quarters together without looking at the edges. Here every level has the half depths,
// the limit, the blur that keeps the edges and the last draw of the others, and is smoothed as often as asked.
//
// Copyright (c) 2016, Intel Corporation
// Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
// documentation files (the "Software"), to deal in the Software without restriction, including without limitation
// the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to
// permit persons to whom the Software is furnished to do so, subject to the following conditions:
// The above copyright notice and this permission notice shall be included in all copies or substantial portions of
// the Software.
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO
// THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
// TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.

constexpr uint32_t OCCLUSION_TURNS = 5;

/// Pixel stage, register 0, of every program of the occlusion.
struct OcclusionBlock {
    /// 1 / the size of the screen, then of its half.
    Row pixel;
    /// z and w: the tangents of the view.
    Row tangents;
    /// From a place on the screen, 0 to 1, to the view: what multiplies it, what is added.
    Row toView;
    /// As whole numbers, x and y: which pixel of four the quarter takes; then the same in the picture, 0 to 1.
    Row quarter;
    /// 2 / the size of the screen, then a quarter of that.
    Row twoPixels;
    /// The radius, the strength, the power and the most it may darken.
    Row effect;
    /// x and y: the fade with the distance; z: the angle of the horizon; w: 1 / the nearest distance a radius is whole.
    Row fade;
    /// x: what moves a depth off its own surface; y: -1 / the radius; z and w for the adaptive level: what turns the count
    /// into a mean, and the share of the points allowed.
    Row precision;
    /// x: 1 - how sharp the edges stay; y, as a whole number: the quarter; z and w: 1 / the size of the quarter picture.
    Row edges;
    /// How the points are turned and scaled, by pixel.
    Row turns[OCCLUSION_TURNS];
    /// x and y: from the normals picture to a normal; z: the strength of the fine detail.
    Row normals;
};

static_assert(sizeof(OcclusionBlock) == OCCLUSION_BYTES);
static_assert(offsetof(OcclusionBlock, effect) == 5 * ROW_BYTES);
static_assert(offsetof(OcclusionBlock, turns) == 9 * ROW_BYTES);

/// Pixel stage, register 1, of the mask: the block of the maps of the sun, and three rows more.
struct MaskBlock {
    ShadowsBlock shadows;
    /// The way the sunlight travels, in view space.
    Row sunDirection;
    /// As whole numbers. x not 0: the occlusion is read; y: other shadows, which nothing here gives; z not 0: two maps are
    /// mixed where they meet.
    Words switches;
    /// x: how many points of a map are read.
    Words points;
};

static_assert(sizeof(MaskBlock) == SHADOW_MASK_BYTES);
static_assert(offsetof(MaskBlock, sunDirection) == 143 * ROW_BYTES);

constexpr uint32_t MASK_POINTS = 5;
constexpr uint32_t MASK_SOFT_POINTS = 32;
static_assert(MASK_SOFT_POINTS == 2 * SHADOW_POINT_ROWS);
/// The turn between two points of the disc, in radians: the golden angle.
constexpr float GOLDEN_TURN = 2.39996323f;

/// Pixel stage, register 2, of the mask.
struct CloudsBlock {
    /// From view space to the world's x and y.
    Row toWorld[2];
    /// The layers of clouds: all 0, none.
    Row layers[3];
};

static_assert(sizeof(CloudsBlock) == SHADOW_MASK_CLOUDS_BYTES);

/// Vertex stage, register 1, of the mask.
struct MaskViewBlock {
    Row toRay[4];
};

static_assert(sizeof(MaskViewBlock) == SHADOW_MASK_VIEW_BYTES);

/// Vertex stage, register 1, of a lamp.
struct LampScreenBlock {
    /// A place on the screen times x and y, plus z and w: where it reads the pictures.
    Row toPicture;
};

static_assert(sizeof(LampScreenBlock) == LIGHT_IMAGE_SCREEN_BYTES);

/// Pixel stage, register 1, of a lamp.
struct LampBlock {
    Row unread[3];
    /// x: what brings the depth of the picture to the units of view space.
    Row depthScale;
    /// The colour far from the lamp, then near it.
    Row farColour;
    Row nearColour;
    /// In view space.
    Row place;
    /// x: where the light starts to fall; z: 1 / the distance over which it does; w not 0: outside only.
    Row fall;
    /// x: where the far colour is whole; y: where the near one ends.
    Row colourDistances;
};

static_assert(sizeof(LampBlock) == LIGHT_IMAGE_LAMP_BYTES);
static_assert(offsetof(LampBlock, place) == 6 * ROW_BYTES);

struct LampVertex {
    float place[3];
    float ray[3];
};

static_assert(sizeof(LampVertex) == LIGHT_IMAGE_VERTEX_BYTES);

/// The registers.
constexpr uint32_t OCCLUSION_BLOCK_REGISTER = 0;
constexpr uint32_t OCCLUSION_DEPTH_IMAGE = 0;
constexpr uint32_t OCCLUSION_NORMALS_IMAGE = 1;
constexpr uint32_t OCCLUSION_WORK_IMAGE = 2;
constexpr uint32_t OCCLUSION_IMPORTANCE_IMAGE = 3;
constexpr uint32_t OCCLUSION_LAYERS_IMAGE = 4;
constexpr uint32_t OCCLUSION_NEAREST_SAMPLER = 0;
constexpr uint32_t OCCLUSION_LINEAR_SAMPLER = 1;
constexpr uint32_t OCCLUSION_MIRROR_SAMPLER = 2;

constexpr uint32_t MASK_BLOCK_REGISTER = 1;
constexpr uint32_t MASK_CLOUDS_REGISTER = 2;
constexpr uint32_t MASK_VIEW_REGISTER = 1;
constexpr uint32_t MASK_NORMALS_IMAGE = 0;
constexpr uint32_t MASK_DEPTH_IMAGE = 1;
constexpr uint32_t MASK_OCCLUSION_IMAGE = 2;
/// Other shadows, of which 1 is none.
constexpr uint32_t MASK_OTHER_SHADOW_IMAGE = 3;
constexpr uint32_t MASK_MAPS_IMAGE = 4;
/// Maps that stay and the layers of clouds: named by the program, read by nothing that is switched on.
constexpr uint32_t MASK_FIRST_UNREAD_IMAGE = 5;
constexpr uint32_t MASK_LAST_UNREAD_IMAGE = 9;
constexpr uint32_t MASK_NEAREST_SAMPLER = 0;
constexpr uint32_t MASK_COMPARING_SAMPLER = 1;
constexpr uint32_t MASK_REPEATING_SAMPLER = 2;

constexpr uint32_t LAMP_BLOCK_REGISTER = 1;
constexpr uint32_t LAMP_NORMALS_IMAGE = 1;
constexpr uint32_t LAMP_DEPTH_IMAGE = 2;
constexpr uint32_t LAMP_NEAREST_SAMPLER = 0;

/// Nearer than this, a ball around a lamp has no rectangle of its own: it takes the whole picture.
constexpr float LAMP_NEAREST = 0.3f;
/// A light must fall over some distance.
constexpr float SHORTEST_FALL = 1.0e-3f;

constexpr float PI = 3.14159265f;

/// A direction of ground space in view space.
Row TurnedToView(const Matrix& view, const Vector3& v) {
    const auto turned = [&](uint32_t i) { return v.x * At(view, 0, i) + v.y * At(view, 1, i) + v.z * At(view, 2, i); };
    return { turned(0), turned(1), turned(2), 0.0f };
}

struct PictureFacts {
    Picture picture;
    std::string_view name;
    PictureFormat format;
    PictureScale scale;
    uint32_t levels;
    uint32_t layers;
    uint32_t writer;
    uint32_t readers;
    bool hasNeutral;
    std::array<float, 4> neutral;
};

constexpr uint32_t OCCLUSION_ALONE = PASS_OCCLUSION;

/// In the order of Picture.
constexpr PictureFacts PICTURE_FACTS[PICTURES] = {
    { Picture::LinearDepth, "linear depth", PictureFormat::R32Float, PictureScale::Screen, 1, 1, PASS_PREPASS,
        PASS_OCCLUSION | PASS_SHADOW_MASK | PASS_LIGHT_IMAGE | PASS_LATER, true, { NEUTRAL_DEPTH, 0.0f, 0.0f, 0.0f } },
    { Picture::Normals, "normals", PictureFormat::RGBA8, PictureScale::Screen, 1, 1, PASS_PREPASS, PASS_OCCLUSION | PASS_SHADOW_MASK | PASS_LIGHT_IMAGE, true,
        { 0.5f, 0.5f, 0.0f, 0.0f } },
    { Picture::Motion, "motion", PictureFormat::RG16Float, PictureScale::Screen, 1, 1, PASS_PREPASS, 0, true, { 0.0f, 0.0f, 0.0f, 0.0f } },
    { Picture::HalfDepth0, "half depth 0", PictureFormat::R16Float, PictureScale::Half, OCCLUSION_DEPTH_LEVELS, 1, PASS_OCCLUSION, OCCLUSION_ALONE, false, {} },
    { Picture::HalfDepth1, "half depth 1", PictureFormat::R16Float, PictureScale::Half, OCCLUSION_DEPTH_LEVELS, 1, PASS_OCCLUSION, OCCLUSION_ALONE, false, {} },
    { Picture::HalfDepth2, "half depth 2", PictureFormat::R16Float, PictureScale::Half, OCCLUSION_DEPTH_LEVELS, 1, PASS_OCCLUSION, OCCLUSION_ALONE, false, {} },
    { Picture::HalfDepth3, "half depth 3", PictureFormat::R16Float, PictureScale::Half, OCCLUSION_DEPTH_LEVELS, 1, PASS_OCCLUSION, OCCLUSION_ALONE, false, {} },
    { Picture::OcclusionWorkA, "occlusion work A", PictureFormat::RG8, PictureScale::Half, 1, 1, PASS_OCCLUSION, OCCLUSION_ALONE, false, {} },
    { Picture::OcclusionWorkB, "occlusion work B", PictureFormat::RG8, PictureScale::Half, 1, 1, PASS_OCCLUSION, OCCLUSION_ALONE, false, {} },
    { Picture::OcclusionLayers, "occlusion layers", PictureFormat::RG8, PictureScale::Half, 1, OCCLUSION_LAYERS, PASS_OCCLUSION, OCCLUSION_ALONE, false, {} },
    { Picture::OcclusionImportanceA, "occlusion importance A", PictureFormat::R8, PictureScale::Quarter, 1, 1, PASS_OCCLUSION, OCCLUSION_ALONE, false, {} },
    { Picture::OcclusionImportanceB, "occlusion importance B", PictureFormat::R8, PictureScale::Quarter, 1, 1, PASS_OCCLUSION, OCCLUSION_ALONE, false, {} },
    { Picture::Occlusion, "occlusion", PictureFormat::R8, PictureScale::Screen, 1, 1, PASS_OCCLUSION, PASS_SHADOW_MASK, true, { 1.0f, 1.0f, 1.0f, 1.0f } },
    { Picture::ShadowMask, "shadow mask", PictureFormat::RGBA8, PictureScale::Screen, 1, 1, PASS_SHADOW_MASK, PASS_COLOURS, true, { 1.0f, 1.0f, 1.0f, 1.0f } },
    { Picture::LightImage, "light image", PictureFormat::RGBA16Float, PictureScale::Screen, 1, 1, PASS_LIGHT_IMAGE, PASS_COLOURS, true, { 0.0f, 0.0f, 0.0f, 0.0f } },
};

/// Whether the settings ask for a picture, on a screen of this size.
bool IsMade(Picture picture, const PassSettings& settings, uint32_t width, uint32_t height) {
    const uint32_t level = Level(settings, width, height);
    const uint32_t blurs = Blurs(settings, width, height);

    switch (picture) {
        case Picture::LinearDepth:
        case Picture::Normals:
            return NeedsPrepass(settings, width, height);
        case Picture::Motion:
            return NeedsPrepass(settings, width, height) && settings.motion;
        case Picture::HalfDepth0:
        case Picture::HalfDepth1:
        case Picture::HalfDepth2:
        case Picture::HalfDepth3:
        case Picture::OcclusionLayers:
        case Picture::Occlusion:
            return level > 0;
        case Picture::OcclusionWorkA:
            return level > 0 && blurs > 0;
        case Picture::OcclusionWorkB:
            return level > 0 && blurs > 1;
        case Picture::OcclusionImportanceA:
        case Picture::OcclusionImportanceB:
            return level == SSAO_ADAPTIVE;
        case Picture::ShadowMask:
            return NeedsShadowMask(settings, width, height);
        case Picture::LightImage:
            return settings.localLights;
        case Picture::FogGrid:
        case Picture::FogGridKeptA:
        case Picture::FogGridKeptB:
            break;
    }

    // Those of the fog are described apart.
    return false;
}

uint64_t BytesOf(const PictureDescription& description) {
    uint64_t pixels = 0;

    for (uint32_t level = 0; level < description.levels; level++) {
        pixels += static_cast<uint64_t>(std::max(description.width >> level, 1u)) * std::max(description.height >> level, 1u);
    }

    return pixels * description.layers * description.depth * PictureFormatBytes(description.format);
}

Picture HalfDepth(uint32_t quarter) {
    constexpr Picture HALF_DEPTHS[OCCLUSION_LAYERS] = { Picture::HalfDepth0, Picture::HalfDepth1, Picture::HalfDepth2, Picture::HalfDepth3 };
    return HALF_DEPTHS[std::min(quarter, OCCLUSION_LAYERS - 1)];
}

} // namespace

// ---------------------------------------------------------------------------------------------------------------
// The settings and the pictures
// ---------------------------------------------------------------------------------------------------------------

bool NeedsPrepass(const PassSettings& settings, uint32_t width, uint32_t height) {
    return NeedsShadowMask(settings, width, height) || settings.localLights || settings.depthReadLater;
}

bool NeedsShadowMask(const PassSettings& settings, uint32_t width, uint32_t height) {
    return Level(settings, width, height) > 0 || Maps(settings) > 0;
}

uint32_t PictureFormatBytes(PictureFormat format) {
    switch (format) {
        case PictureFormat::R8:
            return 1;
        case PictureFormat::R16Float:
        case PictureFormat::RG8:
            return 2;
        case PictureFormat::R32Float:
        case PictureFormat::RG16Float:
        case PictureFormat::RGBA8:
        case PictureFormat::B10G11R11Float:
            return 4;
        case PictureFormat::RGBA16Float:
            break;
    }

    return 8;
}

uint32_t ScaledSize(uint32_t screen, PictureScale scale) {
    const uint32_t half = (screen + 1) / 2;

    switch (scale) {
        case PictureScale::Screen:
            return screen;
        case PictureScale::Half:
            return half;
        case PictureScale::Quarter:
            return (half + 1) / 2;
        case PictureScale::Own:
            break;
    }

    // Not a size of the screen.
    return 0;
}

PictureDescription DescribePicture(Picture picture, const PassSettings& settings) {
    PictureDescription description;

    // Those of the fog are described apart: nothing here knows their size.
    if (static_cast<uint32_t>(picture) >= PICTURES) {
        description.picture = picture;
        return description;
    }

    const PictureFacts& facts = PICTURE_FACTS[static_cast<uint32_t>(picture)];

    description.picture = facts.picture;
    description.name = facts.name;
    description.format = facts.format;
    description.scale = facts.scale;
    description.levels = facts.levels;
    description.layers = facts.layers;
    description.writer = facts.writer;
    description.readers = facts.readers;
    description.neutral = facts.neutral;
    description.hasNeutral = facts.hasNeutral;

    if (facts.picture == Picture::LightImage && settings.lightFormat == LightImageFormat::Packed) {
        description.format = PictureFormat::B10G11R11Float;
    }

    return description;
}

uint32_t DescribePictures(const PassSettings& settings, uint32_t width, uint32_t height, std::span<PictureDescription> to) {
    if (to.size() < PICTURES || width == 0 || height == 0) {
        return 0;
    }

    uint32_t count = 0;

    for (const PictureFacts& facts : PICTURE_FACTS) {
        if (!IsMade(facts.picture, settings, width, height)) {
            continue;
        }

        PictureDescription description = DescribePicture(facts.picture, settings);
        description.width = ScaledSize(width, description.scale);
        description.height = ScaledSize(height, description.scale);
        description.bytes = BytesOf(description);
        to[count++] = description;
    }

    return count;
}

uint64_t PictureBytes(const PassSettings& settings, uint32_t width, uint32_t height) {
    std::array<PictureDescription, PICTURES> pictures;
    const uint32_t count = DescribePictures(settings, width, height, pictures);
    uint64_t bytes = 0;

    for (uint32_t i = 0; i < count; i++) {
        bytes += pictures[i].bytes;
    }

    return bytes;
}

// ---------------------------------------------------------------------------------------------------------------
// Depth and normals
// ---------------------------------------------------------------------------------------------------------------

bool NameMotionPrograms(const ProgramPair& prepass, ProgramPair& motion) {
    motion = {};

    const bool known = std::find(std::begin(WITH_MOTION), std::end(WITH_MOTION), prepass.pixel.container) != std::end(WITH_MOTION);

    if (!known || prepass.vertex.container != prepass.pixel.container) {
        return false;
    }

    motion = prepass;
    motion.vertex.entry++;
    motion.pixel.entry++;
    return true;
}

PassView ViewOf(const Matrix& viewToClip) {
    const float across = At(viewToClip, 0, 0);
    const float up = std::fabs(At(viewToClip, 1, 1));
    return { across != 0.0f ? 1.0f / std::fabs(across) : 1.0f, up != 0.0f ? 1.0f / up : 1.0f };
}

// ---------------------------------------------------------------------------------------------------------------
// Occlusion
// ---------------------------------------------------------------------------------------------------------------

uint32_t PlanOcclusion(const PassSettings& settings, uint32_t width, uint32_t height, std::span<OcclusionDraw> to) {
    const uint32_t level = Level(settings, width, height);

    if (level == 0 || to.size() < MAX_OCCLUSION_DRAWS || width == 0 || height == 0) {
        return 0;
    }

    const uint32_t blurs = Blurs(settings, width, height);
    const bool adaptive = level == SSAO_ADAPTIVE;
    const uint32_t halfWidth = ScaledSize(width, PictureScale::Half);
    const uint32_t halfHeight = ScaledSize(height, PictureScale::Half);
    const uint32_t quarterWidth = ScaledSize(width, PictureScale::Quarter);
    const uint32_t quarterHeight = ScaledSize(height, PictureScale::Quarter);
    uint32_t count = 0;

    const auto add = [&](OcclusionStep step, std::string_view pixel, uint32_t drawWidth, uint32_t drawHeight) -> OcclusionDraw& {
        OcclusionDraw& draw = to[count++];
        draw = {};
        draw.step = step;
        draw.programs = Screen(OCCLUSION_VERTEX, pixel);
        draw.width = drawWidth;
        draw.height = drawHeight;
        return draw;
    };

    const auto one = [](OcclusionDraw& draw, Picture picture, uint32_t layer) {
        draw.targets[0] = { picture, 0, layer };
        draw.targetCount = 1;
    };

    for (uint32_t depthLevel = 0; depthLevel < OCCLUSION_DEPTH_LEVELS; depthLevel++) {
        OcclusionDraw& draw = add(depthLevel ? OcclusionStep::DepthLevel : OcclusionStep::Depths, depthLevel ? OCCLUSION_DEPTH_LEVEL : OCCLUSION_DEPTHS,
            std::max(halfWidth >> depthLevel, 1u), std::max(halfHeight >> depthLevel, 1u));
        draw.level = depthLevel;
        draw.targetCount = OCCLUSION_LAYERS;

        for (uint32_t quarter = 0; quarter < OCCLUSION_LAYERS; quarter++) {
            draw.targets[quarter] = { HalfDepth(quarter), depthLevel, 0 };
        }
    }

    if (adaptive) {
        for (uint32_t quarter = 0; quarter < OCCLUSION_LAYERS; quarter++) {
            OcclusionDraw& draw = add(OcclusionStep::Base, OCCLUSION_BASE, halfWidth, halfHeight);
            draw.quarter = quarter;
            one(draw, Picture::OcclusionLayers, quarter);
        }

        one(add(OcclusionStep::Importance, OCCLUSION_IMPORTANCE, quarterWidth, quarterHeight), Picture::OcclusionImportanceA, 0);
        one(add(OcclusionStep::ImportanceSpread, OCCLUSION_IMPORTANCE_SPREAD, quarterWidth, quarterHeight), Picture::OcclusionImportanceB, 0);

        OcclusionDraw& sum = add(OcclusionStep::ImportanceSum, OCCLUSION_IMPORTANCE_SUM, quarterWidth, quarterHeight);
        one(sum, Picture::OcclusionImportanceA, 0);
        sum.writesCount = true;
    }

    for (uint32_t quarter = 0; quarter < OCCLUSION_LAYERS; quarter++) {
        OcclusionDraw& layer = add(OcclusionStep::Layer, OCCLUSION_LAYER[level - 1], halfWidth, halfHeight);
        layer.quarter = quarter;
        layer.readsCount = adaptive;

        if (blurs > 0) {
            one(layer, Picture::OcclusionWorkA, 0);
        } else {
            one(layer, Picture::OcclusionLayers, quarter);
        }

        for (uint32_t blur = 0; blur < blurs; blur++) {
            const bool fromA = blur % 2 == 0;
            OcclusionDraw& draw = add(OcclusionStep::Blur, OCCLUSION_BLUR, halfWidth, halfHeight);
            draw.quarter = quarter;
            draw.from = fromA ? Picture::OcclusionWorkA : Picture::OcclusionWorkB;

            if (blur + 1 == blurs) {
                one(draw, Picture::OcclusionLayers, quarter);
            } else {
                one(draw, fromA ? Picture::OcclusionWorkB : Picture::OcclusionWorkA, 0);
            }
        }
    }

    one(add(OcclusionStep::Apply, OCCLUSION_APPLY, width, height), Picture::Occlusion, 0);
    return count;
}

bool FillOcclusion(const SceneFrame& frame, const PassView& view, const PassSettings& settings, const OcclusionValues& values, uint32_t quarter,
    std::span<std::byte> to) {
    const uint32_t width = frame.frame.width;
    const uint32_t height = frame.frame.height;

    if (width == 0 || height == 0 || std::max(width, height) < SMALLEST_OCCLUSION_SIDE || quarter >= OCCLUSION_LAYERS) {
        return false;
    }

    const float w = static_cast<float>(width);
    const float h = static_cast<float>(height);
    const float halfW = static_cast<float>(ScaledSize(width, PictureScale::Half));
    const float halfH = static_cast<float>(ScaledSize(height, PictureScale::Half));
    const float quarterW = static_cast<float>(ScaledSize(width, PictureScale::Quarter));
    const float quarterH = static_cast<float>(ScaledSize(height, PictureScale::Quarter));
    const float tanX = view.tangentAcross;
    const float tanY = view.tangentUp;
    // A radius of 0 divides, and a fade without a length too.
    const float radius = std::max(values.radius, SHORTEST_FALL);
    const float fade = std::max(values.fadeTo - values.fadeFrom, SHORTEST_FALL);
    const uint32_t column = quarter % 2;
    const uint32_t line = quarter / 2;
    OcclusionBlock block;

    // The formulas are those of ASSAO: the notice is above OcclusionBlock.
    block.pixel = { 1.0f / w, 1.0f / h, 1.0f / halfW, 1.0f / halfH };
    block.tangents = { 0.0f, 0.0f, tanX, tanY };
    block.toView = { tanX * 2.0f, tanY * -2.0f, -tanX, tanY };
    block.quarter = { AsFloat(column), AsFloat(line), static_cast<float>(column) / w, static_cast<float>(line) / h };
    block.twoPixels = { 2.0f / w, 2.0f / h, 0.5f / w, 0.5f / h };
    block.effect = { radius, std::clamp(values.multiplier * values.strength, 0.0f, 10.0f), values.power, values.clamp };
    block.fade = { -1.0f / fade, values.fadeFrom / fade + 1.0f, values.horizon, 1.0f / (radius * 1.2f / tanY) };
    block.precision = { 0.9992f, -1.0f / radius, 0.0f, 0.0f };
    block.edges = { std::clamp(1.0f - values.sharpness, 0.0f, 1.0f), AsFloat(quarter), 1.0f / quarterW, 1.0f / quarterH };

    if (Level(settings, width, height) == SSAO_ADAPTIVE) {
        // The sum counts one pixel in nine of the quarter picture, each up to 255.
        block.precision.z = 9.0f / (quarterW * quarterH * 255.0f);
        block.precision.w = values.adaptiveLimit;
    }

    // The order in which a pixel takes the five turns, so that neighbours differ most.
    constexpr int ORDER[OCCLUSION_TURNS] = { 0, 1, 4, 3, 2 };

    for (uint32_t turn = 0; turn < OCCLUSION_TURNS; turn++) {
        const float a = static_cast<float>(quarter);
        const float b = static_cast<float>(ORDER[turn]);
        const float angle = (a + b / 5.0f) * PI * 0.5f;
        const float ca = std::cos(angle);
        const float sa = std::sin(angle);
        const float scale = 1.0f + (a - 1.5f + (b - 2.0f) / 5.0f) * 0.07f;
        block.turns[turn] = { scale * ca, scale * -sa, -scale * sa, -scale * ca };
    }

    block.normals = { 2.0f, -1.0f, values.detail, 0.0f };
    return Give(block, to);
}

bool FillOcclusionRecord(const SceneFrame& frame, const PassSlots& slots, const OcclusionDraw& draw, uint64_t block, uint64_t unread,
    std::span<std::byte> to) {
    Record record = MakeUnreadRecord(unread, frame.black, frame.nearestSampler);
    const uint32_t quarter = std::min(draw.quarter, OCCLUSION_LAYERS - 1);

    record.blocks[OCCLUSION_BLOCK_REGISTER] = block;
    record.samplers[OCCLUSION_NEAREST_SAMPLER] = frame.nearestSampler;
    record.samplers[OCCLUSION_LINEAR_SAMPLER] = frame.frame.clampSampler;
    record.samplers[OCCLUSION_MIRROR_SAMPLER] = slots.mirrorSampler;

    switch (draw.step) {
        case OcclusionStep::Depths:
            record.images[OCCLUSION_DEPTH_IMAGE] = frame.viewDepth;
            break;
        case OcclusionStep::DepthLevel:
            if (draw.level == 0 || draw.level >= OCCLUSION_DEPTH_LEVELS) {
                return false;
            }

            for (uint32_t i = 0; i < OCCLUSION_LAYERS; i++) {
                record.images[i] = slots.halfDepthLevel[i][draw.level - 1];
            }

            break;
        case OcclusionStep::Base:
        case OcclusionStep::Layer:
            record.images[OCCLUSION_DEPTH_IMAGE] = slots.halfDepth[quarter];
            record.images[OCCLUSION_NORMALS_IMAGE] = slots.normals;
            // Read by the adaptive level alone.
            record.images[OCCLUSION_IMPORTANCE_IMAGE] = slots.importanceA;
            record.images[OCCLUSION_LAYERS_IMAGE] = slots.layers;
            break;
        case OcclusionStep::Importance:
        case OcclusionStep::Apply:
            record.images[OCCLUSION_LAYERS_IMAGE] = slots.layers;
            break;
        case OcclusionStep::ImportanceSpread:
            record.images[OCCLUSION_IMPORTANCE_IMAGE] = slots.importanceA;
            break;
        case OcclusionStep::ImportanceSum:
            record.images[OCCLUSION_IMPORTANCE_IMAGE] = slots.importanceB;
            break;
        case OcclusionStep::Blur:
            record.images[OCCLUSION_WORK_IMAGE] = draw.from == Picture::OcclusionWorkB ? slots.workB : slots.workA;
            break;
    }

    return Give(record, to);
}

// ---------------------------------------------------------------------------------------------------------------
// The mask
// ---------------------------------------------------------------------------------------------------------------

ProgramPair ShadowMaskPrograms() {
    return Screen(MASK_CONTAINER, MASK_CONTAINER);
}

bool FillShadowMask(const SceneFrame& frame, const PassSettings& settings, const SunShadows& shadows, std::span<std::byte> to) {
    SunShadows read = shadows;
    read.count = std::min(shadows.count, Maps(settings));
    // A size of 0 divides.
    read.size = std::max(shadows.size, 1.0f);

    MaskBlock block = {};

    if (!FillSunShadows(frame, read, std::as_writable_bytes(std::span(&block.shadows, 1)))) {
        return false;
    }

    block.sunDirection = TurnedToView(frame.frame.groundToView, frame.frame.light.sunDirection);
    block.switches = { Level(settings, frame.frame.width, frame.frame.height) > 0 ? 1u : 0u, 0, settings.shadowBlendCascades ? 1u : 0u, 0 };

    if (settings.shadowSoft) {
        // The points of a disc one texel wide, each farther from the middle and a constant turn after the one before: the
        // program spreads them by map.
        const float texel = 1.0f / read.size;

        for (uint32_t i = 0; i < MASK_SOFT_POINTS; i++) {
            const float reach = texel * std::sqrt((static_cast<float>(i) + 0.5f) / MASK_SOFT_POINTS);
            const float turn = static_cast<float>(i) * GOLDEN_TURN;
            Row& row = block.shadows.points[i / 2];
            (i % 2 ? row.z : row.x) = reach * std::cos(turn);
            (i % 2 ? row.w : row.y) = reach * std::sin(turn);
        }
    }

    block.points.x = settings.shadowSoft ? MASK_SOFT_POINTS : MASK_POINTS;
    return Give(block, to);
}

bool FillShadowMaskClouds(std::span<std::byte> to) {
    return Give(CloudsBlock(), to);
}

bool FillShadowMaskView(const PassView& view, std::span<std::byte> to) {
    MaskViewBlock block;

    block.toRay[0] = { view.tangentAcross, 0.0f, 0.0f, 0.0f };
    block.toRay[1] = { 0.0f, view.tangentUp, 0.0f, 0.0f };
    block.toRay[2] = { 0.0f, 0.0f, 0.0f, 1.0f };
    block.toRay[3] = { 0.0f, 0.0f, 0.0f, 1.0f };
    return Give(block, to);
}

bool FillShadowMaskPixelRecord(const SceneFrame& frame, const PassSlots& slots, const ShadowMaskBlocks& blocks, std::span<std::byte> to) {
    Record record = MakeUnreadRecord(blocks.unread, frame.black, frame.nearestSampler);

    record.blocks[MASK_BLOCK_REGISTER] = blocks.mask;
    record.blocks[MASK_CLOUDS_REGISTER] = blocks.clouds;
    record.images[MASK_NORMALS_IMAGE] = slots.normals;
    record.images[MASK_DEPTH_IMAGE] = frame.viewDepth;
    record.images[MASK_OCCLUSION_IMAGE] = slots.occlusion;
    record.images[MASK_OTHER_SHADOW_IMAGE] = frame.white;
    record.images[MASK_MAPS_IMAGE] = frame.shadowMaps;

    for (uint32_t image = MASK_FIRST_UNREAD_IMAGE; image <= MASK_LAST_UNREAD_IMAGE; image++) {
        record.images[image] = frame.black;
    }

    record.samplers[MASK_NEAREST_SAMPLER] = frame.nearestSampler;
    record.samplers[MASK_COMPARING_SAMPLER] = frame.shadowSampler;
    record.samplers[MASK_REPEATING_SAMPLER] = frame.frame.layerSampler;
    return Give(record, to);
}

bool FillShadowMaskVertexRecord(const ShadowMaskBlocks& blocks, std::span<std::byte> to) {
    Record record = MakeUnreadRecord(blocks.unread, 0, 0);

    record.blocks[MASK_VIEW_REGISTER] = blocks.view;
    return Give(record, to);
}

// ---------------------------------------------------------------------------------------------------------------
// The light image
// ---------------------------------------------------------------------------------------------------------------

ProgramPair LightImagePrograms() {
    return Screen(LAMP_VERTEX, LAMP_PIXEL);
}

namespace {

/// A lamp of numbers, that reaches somewhere.
bool IsLit(const Lamp& lamp, const PlacedLamp& placed) {
    return std::isfinite(placed.place.x) && std::isfinite(placed.place.y) && std::isfinite(placed.place.z) && std::isfinite(lamp.start) && std::isfinite(lamp.end) && lamp.end > 0.0f;
}

} // namespace

LampOnScreen PlaceLamp(const SceneFrame& frame, const PassView& view, const Lamp& lamp, PlacedLamp& placed) {
    placed = {};

    if (lamp.cone) {
        return LampOnScreen::Cone;
    }

    const Matrix& toView = frame.frame.groundToView;
    const auto inView = [&](uint32_t i) {
        return lamp.place.x * At(toView, 0, i) + lamp.place.y * At(toView, 1, i) + lamp.place.z * At(toView, 2, i) + At(toView, MATRIX_MOVE_ROW, i);
    };

    placed.place = { inView(0), inView(1), inView(2) };

    const float reach = lamp.end;

    if (!IsLit(lamp, placed) || !std::isfinite(view.tangentAcross) || !std::isfinite(view.tangentUp)) {
        return LampOnScreen::OutOfView;
    }

    const float z = placed.place.z;
    const float tanX = view.tangentAcross;
    const float tanY = view.tangentUp;

    if (z + reach <= LAMP_NEAREST) {
        return LampOnScreen::OutOfView;
    }

    // Wholly outside one of the four planes that bound the view.
    const float lengthX = std::sqrt(1.0f + tanX * tanX);
    const float lengthY = std::sqrt(1.0f + tanY * tanY);

    if ((tanX * z - std::fabs(placed.place.x)) / lengthX <= -reach || (tanY * z - std::fabs(placed.place.y)) / lengthY <= -reach) {
        return LampOnScreen::OutOfView;
    }

    const auto span = [&](float centre, float tangent, float& low, float& high) {
        if (z - reach <= LAMP_NEAREST) {
            low = -1.0f;
            high = 1.0f;
            return;
        }

        const float nearest = z - reach;
        const float farthest = z + reach;
        low = std::max(-1.0f, std::min((centre - reach) / nearest, (centre - reach) / farthest) / tangent);
        high = std::min(1.0f, std::max((centre + reach) / nearest, (centre + reach) / farthest) / tangent);
    };

    span(placed.place.x, tanX, placed.rectangle[0], placed.rectangle[2]);
    span(placed.place.y, tanY, placed.rectangle[1], placed.rectangle[3]);

    if (placed.rectangle[0] >= placed.rectangle[2] || placed.rectangle[1] >= placed.rectangle[3]) {
        return LampOnScreen::OutOfView;
    }

    return LampOnScreen::Drawn;
}

bool FillLightImageScreen(std::span<std::byte> to) {
    LampScreenBlock block;

    // The pictures have their first line at the top, the screen its y up.
    block.toPicture = { 0.5f, -0.5f, 0.5f, 0.5f };
    return Give(block, to);
}

bool FillLightImageLamp(const Lamp& lamp, const PlacedLamp& placed, std::span<std::byte> to) {
    if (!IsLit(lamp, placed)) {
        return false;
    }

    const float start = std::clamp(lamp.start, 0.0f, lamp.end);
    const float fall = std::max(lamp.end - start, SHORTEST_FALL);
    LampBlock block;

    block.depthScale = { 1.0f, 0.0f, 0.0f, 0.0f };
    block.farColour = WithW(lamp.colour, 0.0f);
    block.nearColour = block.farColour;
    block.place = WithW(placed.place, 0.0f);
    block.fall = { start, 0.0f, 1.0f / fall, 0.0f };
    // The two must differ: the programs divide by their difference.
    block.colourDistances = { start + fall, start, 0.0f, 0.0f };
    return Give(block, to);
}

bool FillLightImageRectangle(const PassView& view, const PlacedLamp& placed, std::span<std::byte> to) {
    const std::array<float, 4>& r = placed.rectangle;
    const float xs[LIGHT_IMAGE_VERTICES] = { r[0], r[2], r[2], r[0], r[2], r[0] };
    const float ys[LIGHT_IMAGE_VERTICES] = { r[1], r[1], r[3], r[1], r[3], r[3] };
    std::array<LampVertex, LIGHT_IMAGE_VERTICES> vertices;

    for (uint32_t i = 0; i < LIGHT_IMAGE_VERTICES; i++) {
        vertices[i] = { { xs[i], ys[i], 0.0f }, { xs[i] * view.tangentAcross, ys[i] * view.tangentUp, 1.0f } };
    }

    return Give(vertices, to);
}

bool FillLightImagePixelRecord(const SceneFrame& frame, const PassSlots& slots, uint64_t lamp, uint64_t unread, std::span<std::byte> to) {
    Record record = MakeUnreadRecord(unread, frame.black, frame.nearestSampler);

    record.blocks[LAMP_BLOCK_REGISTER] = lamp;
    record.images[LAMP_NORMALS_IMAGE] = slots.normals;
    record.images[LAMP_DEPTH_IMAGE] = frame.viewDepth;
    record.samplers[LAMP_NEAREST_SAMPLER] = frame.nearestSampler;
    return Give(record, to);
}

bool FillLightImageVertexRecord(uint64_t screen, uint64_t unread, std::span<std::byte> to) {
    Record record = MakeUnreadRecord(unread, 0, 0);

    record.blocks[LAMP_BLOCK_REGISTER] = screen;
    return Give(record, to);
}

} // namespace ModernPrograms
