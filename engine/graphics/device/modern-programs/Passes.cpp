#include "engine/graphics/device/modern-programs/Passes.h"

#include <algorithm>
#include <cmath>
#include "engine/graphics/device/modern-programs/SceneBlocks.h"

namespace ModernPrograms {

namespace {

/// The files of the prepass that have an entry with motion one further, in both stages.
constexpr std::string_view WITH_MOTION[] = { "prepassterrain", "prepassmapobj", "prepassmodel2" };

constexpr uint32_t SSAO_LEVELS = 4;
constexpr uint32_t SSAO_ADAPTIVE = 4;
constexpr uint32_t MAX_BLURS = 2;

uint32_t Level(const PassSettings& settings) {
    return std::min(settings.ssao, SSAO_LEVELS);
}

/// The adaptive level reads the layers while it makes them again: it cannot write them itself, so it is smoothed once at least.
uint32_t Blurs(const PassSettings& settings) {
    const uint32_t blurs = std::min(settings.ssaoBlur, MAX_BLURS);
    return Level(settings) == SSAO_ADAPTIVE ? std::max(blurs, 1u) : blurs;
}

uint32_t Maps(const PassSettings& settings) {
    return std::min(settings.shadowMaps, MAX_SHADOW_MAPS);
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

/// Whether the settings ask for a picture.
bool IsMade(Picture picture, const PassSettings& settings) {
    const uint32_t level = Level(settings);
    const uint32_t blurs = Blurs(settings);

    switch (picture) {
        case Picture::LinearDepth:
        case Picture::Normals:
            return NeedsPrepass(settings);
        case Picture::Motion:
            return NeedsPrepass(settings) && settings.motion;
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
            return NeedsShadowMask(settings);
        case Picture::LightImage:
            break;
    }

    return settings.localLights;
}

uint64_t BytesOf(const PictureDescription& description) {
    uint64_t pixels = 0;

    for (uint32_t level = 0; level < description.levels; level++) {
        pixels += static_cast<uint64_t>(std::max(description.width >> level, 1u)) * std::max(description.height >> level, 1u);
    }

    return pixels * description.layers * PictureFormatBytes(description.format);
}

} // namespace

// ---------------------------------------------------------------------------------------------------------------
// The settings and the pictures
// ---------------------------------------------------------------------------------------------------------------

bool NeedsPrepass(const PassSettings& settings) {
    return Level(settings) > 0 || Maps(settings) > 0 || settings.localLights;
}

bool NeedsShadowMask(const PassSettings& settings) {
    return Level(settings) > 0 || Maps(settings) > 0;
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
            break;
    }

    return (half + 1) / 2;
}

PictureDescription DescribePicture(Picture picture, const PassSettings& settings) {
    const PictureFacts& facts = PICTURE_FACTS[std::min<uint32_t>(static_cast<uint32_t>(picture), PICTURES - 1)];
    PictureDescription description;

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
        if (!IsMade(facts.picture, settings)) {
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

} // namespace ModernPrograms
