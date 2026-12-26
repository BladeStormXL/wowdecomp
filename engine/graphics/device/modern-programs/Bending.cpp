#include "engine/graphics/device/modern-programs/Bending.h"

#include <algorithm>
#include <cmath>
#include "engine/graphics/device/modern-programs/FrameBlocks.h"
#include "engine/graphics/device/modern-programs/SceneBlocks.h"

namespace ModernPrograms {

namespace {

/// The vertex program of the emitters of three textures: four pairs of coordinates pass through it.
constexpr std::string_view HEIGHTS_VERTEX = "particle_color_t4";
constexpr std::string_view HEIGHTS_PIXEL = "refraction";
/// Draws one triangle over the screen and hands on coordinates, all the same when its steps are 0. The pixel program takes the
/// first two, one for the scene and one for the heights.
constexpr std::string_view APPLY_VERTEX = "fourtapblur";
constexpr std::string_view APPLY_PIXEL = "refractionapply";

/// The entries of the program of a particle. Two more, 8 further, declare a second target and never write it.
constexpr uint32_t HARD_EDGES = 16;
constexpr uint32_t SOFT_EDGES = 18;

/// Heights, vertex stage, register 0.
struct PlacesBlock {
    Row unread[12];
    /// Three rows each, the second one first: from the corner, then to view space.
    Row toView[3];
    Row fromCorner[3];
};

static_assert(sizeof(PlacesBlock) == BEND_PLACES_BYTES);
static_assert(offsetof(PlacesBlock, toView) == 12 * ROW_BYTES);

/// Heights, pixel stage, register 0.
struct HeightsBlock {
    Row unread[7];
    /// w: the form of the soft edge.
    Row edge;
};

static_assert(sizeof(HeightsBlock) == BEND_SURFACE_BYTES);

/// Heights, pixel stage, register 6.
struct HeightsScreenBlock {
    Row unread;
    /// x, y: what the place of a pixel is multiplied by; z, w: what is added.
    Row toPicture;
};

static_assert(sizeof(HeightsScreenBlock) == BEND_SCREEN_BYTES);

/// Apply, vertex stage, register 1.
struct ApplyVertexBlock {
    /// z, w: added to the coordinates.
    Row move;
    /// x, y: the steps between the pairs of coordinates, 0 here.
    Row steps;
};

static_assert(sizeof(ApplyVertexBlock) == BEND_APPLY_VERTEX_BYTES);

/// Apply, pixel stage, register 1.
struct ApplyPixelBlock {
    /// x, y: from a pixel to its neighbours; z, w: how far the scene lies, across and down.
    Row stepAndDistance;
    /// x: the ratio of the two indices.
    Row ratio;
};

static_assert(sizeof(ApplyPixelBlock) == BEND_APPLY_PIXEL_BYTES);

constexpr uint32_t VERTEX_PLACES_REGISTER = 0;
constexpr uint32_t VERTEX_FOG_REGISTER = 3;
constexpr uint32_t HEIGHTS_REGISTER = 0;
constexpr uint32_t APPLY_REGISTER = 1;
constexpr uint32_t TEXTURE_IMAGE = 0;
constexpr uint32_t VIEW_DEPTH_IMAGE = 10;
constexpr uint32_t SCENE_COPY_IMAGE = 0;
constexpr uint32_t HEIGHTS_IMAGE = 1;

/// The size of picture BendValues::distance is given for.
constexpr float LINES = 1080.0f;

float Within(float number, float least, float most, float otherwise) {
    return number >= least && number <= most ? number : otherwise;
}

} // namespace

BendChoice ChooseBending(const BendSettings& settings, const BendHas& has) {
    BendChoice choice;

    if (!settings.refraction || !has.sceneCopy || has.underLiquid) {
        return choice;
    }

    choice.drawn = true;
    choice.readsDepth = has.viewDepth;
    // The depth buffer has the size of the screen: without the picture of the depth, so have the heights.
    choice.halfHeights = settings.refraction == 1 && has.viewDepth;
    choice.heights.vertex = { HEIGHTS_VERTEX, 0, Stage::Vertex };
    choice.heights.pixel = { HEIGHTS_PIXEL, has.viewDepth ? SOFT_EDGES : HARD_EDGES, Stage::Pixel };
    choice.apply.vertex = { APPLY_VERTEX, 0, Stage::Vertex };
    choice.apply.pixel = { APPLY_PIXEL, 0, Stage::Pixel };
    return choice;
}

BendPicture DescribeHeights(const BendChoice& choice, uint32_t width, uint32_t height) {
    if (!choice.drawn || !width || !height) {
        return {};
    }

    constexpr uint64_t PIXEL_BYTES = 2;
    BendPicture picture;
    picture.width = choice.halfHeights ? width / 2 + width % 2 : width;
    picture.height = choice.halfHeights ? height / 2 + height % 2 : height;
    picture.bytes = PIXEL_BYTES * picture.width * picture.height;
    return picture;
}

BendPlan PlanBending(const BendChoice& choice, uint32_t emitters) {
    BendPlan plan;

    if (choice.drawn && emitters) {
        plan.steps = { BendStep::ClearHeights, BendStep::DrawHeights, BendStep::CopyScene, BendStep::Apply };
        plan.count = BEND_STEPS;
    }

    return plan;
}

bool FillBendPlaces(std::span<std::byte> to) {
    PlacesBlock block;

    for (Row* const rows : { block.toView, block.fromCorner }) {
        rows[0].x = rows[1].y = rows[2].z = 1.0f;
    }

    return Give(block, to);
}

bool FillBendSurface(const BendValues& values, std::span<std::byte> to) {
    HeightsBlock block;
    block.edge.w = Within(values.edgeForm, 0.0f, 1.0f, BendValues().edgeForm);
    return Give(block, to);
}

bool FillBendScreen(const BendPicture& heights, std::span<std::byte> to) {
    HeightsScreenBlock block;
    block.toPicture = { 1.0f / static_cast<float>(std::max(heights.width, 1u)), 1.0f / static_cast<float>(std::max(heights.height, 1u)), 0.0f, 0.0f };
    return Give(block, to);
}

bool FillBendApplyVertex(uint32_t width, uint32_t height, float viewportShift, std::span<std::byte> to) {
    const float shift = std::isfinite(viewportShift) ? viewportShift : 0.0f;
    ApplyVertexBlock block;
    // The coordinates go down the picture, as the shift does.
    block.move = { 0.0f, 0.0f, shift / static_cast<float>(std::max(width, 1u)), shift / static_cast<float>(std::max(height, 1u)) };
    return Give(block, to);
}

bool FillBendApplyPixel(const BendPicture& heights, const BendValues& values, std::span<std::byte> to) {
    const BendValues defaults;
    const float width = static_cast<float>(std::max(heights.width, 1u));
    const float height = static_cast<float>(std::max(heights.height, 1u));
    const float ratio = values.ratio > 0.0f && values.ratio < 1.0f ? values.ratio : defaults.ratio;
    const float distance = std::isfinite(values.distance) && values.distance >= 0.0f ? values.distance : defaults.distance;
    // A slope is the difference over two pixels: the more pixels, the smaller. This makes it one of a share of the picture.
    const float down = distance * height / LINES;
    ApplyPixelBlock block;
    // The program counts its slope upwards and its coordinates go down: the second distance is under 0, or a drop would widen what is
    // behind it across and narrow it down. As many pixels both ways.
    block.stepAndDistance = { 1.0f / width, 1.0f / height, down * height / width, -down };
    block.ratio.x = ratio;
    return Give(block, to);
}

bool FillBendHeightsVertexRecord(const SceneFrame& frame, const BendBlocks& blocks, std::span<std::byte> to) {
    Record record = MakeUnreadRecord(blocks.unread, frame.black, frame.frame.clampSampler);
    record.blocks[VERTEX_PLACES_REGISTER] = blocks.places;
    record.blocks[VERTEX_FOG_REGISTER] = blocks.scene;
    record.blocks[VERTEX_PROJECTION_REGISTER] = blocks.projection;
    return Give(record, to);
}

bool FillBendHeightsPixelRecord(const SceneFrame& frame, const BendChoice& choice, const BendTexture& texture, const BendBlocks& blocks, std::span<std::byte> to) {
    Record record = MakeUnreadRecord(blocks.unread, frame.black, frame.frame.clampSampler);
    record.images[TEXTURE_IMAGE] = texture.picture;
    record.samplers[TEXTURE_IMAGE] = PictureSampler(frame, texture.clampU, texture.clampV);

    if (choice.readsDepth) {
        record.blocks[HEIGHTS_REGISTER] = blocks.surface;
        record.blocks[PIXEL_SCREEN_REGISTER] = blocks.screen;
        record.images[VIEW_DEPTH_IMAGE] = frame.viewDepth;
        record.samplers[VIEW_DEPTH_IMAGE] = frame.nearestSampler;
    }

    return Give(record, to);
}

bool FillBendApplyVertexRecord(const SceneFrame& frame, const BendBlocks& blocks, std::span<std::byte> to) {
    Record record = MakeUnreadRecord(blocks.unread, frame.black, frame.frame.clampSampler);
    record.blocks[APPLY_REGISTER] = blocks.applyVertex;
    return Give(record, to);
}

bool FillBendApplyPixelRecord(const SceneFrame& frame, uint32_t sceneCopy, uint32_t heights, const BendBlocks& blocks, std::span<std::byte> to) {
    Record record = MakeUnreadRecord(blocks.unread, frame.black, frame.frame.clampSampler);
    record.blocks[APPLY_REGISTER] = blocks.applyPixel;
    record.images[SCENE_COPY_IMAGE] = sceneCopy;
    record.images[HEIGHTS_IMAGE] = heights;
    return Give(record, to);
}

} // namespace ModernPrograms
