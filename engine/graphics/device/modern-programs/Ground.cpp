#include "engine/graphics/device/modern-programs/Ground.h"

#include <algorithm>
#include "engine/graphics/device/modern-programs/FrameBlocks.h"

namespace ModernPrograms {

namespace {

// ---------------------------------------------------------------------------------------------------------------
// The choice of programs
// ---------------------------------------------------------------------------------------------------------------

/// The file of the ground's programs, the same name for both stages.
constexpr std::string_view GROUND_CONTAINER = "terrain";

/// The file of the pass that writes depth and normals, the same name for both stages. Its vertex entries go as those of the
/// ground's file.
constexpr std::string_view PREPASS_CONTAINER = "prepassterrain";
constexpr uint32_t PREPASS_PIXEL_PLAIN = 0;

/// An entry of the pixel file is a sum of these steps, each times the value of what it stands for.
constexpr uint32_t PIXEL_STEP_SHADOW_MASK = 336;
constexpr uint32_t PIXEL_STEP_LAYER_SETS = 56;
constexpr uint32_t PIXEL_STEP_MIX = 4;

/// The value of each mix in an entry.
constexpr uint32_t PIXEL_MIX_OVER = 0;
constexpr uint32_t PIXEL_MIX_WEIGHTS = 2;
constexpr uint32_t PIXEL_MIX_HEIGHTS = 6;

/// A set is four layers; the file has programs for one set and for two.
constexpr uint32_t LAYERS_IN_A_SET = 4;

/// The vertex program that reflects nothing, has no clip plane and may move heights with the distance.
constexpr uint32_t VERTEX_ENTRY_PLAIN = 0;

uint32_t MixValue(GroundMix mix) {
    switch (mix) {
        case GroundMix::Over:
            return PIXEL_MIX_OVER;
        case GroundMix::Weights:
            return PIXEL_MIX_WEIGHTS;
        case GroundMix::Heights:
            break;
    }

    return PIXEL_MIX_HEIGHTS;
}

// ---------------------------------------------------------------------------------------------------------------
// The blocks, row by row. A row is four numbers; the names say what the programs do with them.
// ---------------------------------------------------------------------------------------------------------------

constexpr uint32_t LAYER_SETS = 4;
constexpr uint32_t LAYER_ROWS = 16;

/// Pixel stage, register 1.
struct LayersBlock {
    /// One number a layer, a row a set: not 0 for a layer mixed like the others.
    Row ordinary[LAYER_SETS];
    Row unread;
    /// One number a layer, a row a set.
    Row heightScale[LAYER_SETS];
    Row heightOffset[LAYER_SETS];
    /// x and y: from the place inside the chunk to the picture of a layer.
    Row pictureScale[LAYER_ROWS];
    /// x: the chunk has a baked shadow; z: how sharp the highlight is in linear light.
    Row shadowAndHighlight;
    /// x and y: 1 / the size of the screen, for the shadow mask, then for the two lights.
    Row maskScreen;
    Row lightScreen;
    /// Colour tables by distance, switched by shadowAndHighlight.w.
    Row grading[LAYER_ROWS];
    Row detailLevels[LAYER_SETS];
    /// Read by programs this library does not choose; z and w must be 1 for them to light the ground.
    Row tuning;
};

static_assert(sizeof(LayersBlock) == GROUND_LAYERS_BYTES);
static_assert(offsetof(LayersBlock, heightScale) == 5 * ROW_BYTES);
static_assert(offsetof(LayersBlock, heightOffset) == 9 * ROW_BYTES);
static_assert(offsetof(LayersBlock, pictureScale) == 13 * ROW_BYTES);
static_assert(offsetof(LayersBlock, shadowAndHighlight) == 29 * ROW_BYTES);
static_assert(offsetof(LayersBlock, maskScreen) == 30 * ROW_BYTES);
static_assert(offsetof(LayersBlock, grading) == 32 * ROW_BYTES);
static_assert(offsetof(LayersBlock, tuning) == 52 * ROW_BYTES);

/// Pixel stage, register 2.
struct PlacementBlock {
    /// x and y: from the place inside the chunk to the picture of the weights; z and w: added to it.
    Row weightsScale;
    /// x and y: the chunk's corner, in the space of the vertices.
    Row corner;
    /// x and y: added to the place in a layer's picture.
    Row pictureShift[LAYER_ROWS];
};

static_assert(sizeof(PlacementBlock) == GROUND_PLACEMENT_BYTES);
static_assert(offsetof(PlacementBlock, corner) == GROUND_PLACEMENT_ORIGIN_OFFSET);
static_assert(sizeof(Row) == GROUND_PLACEMENT_ORIGIN_BYTES);
static_assert(offsetof(PlacementBlock, pictureShift) == 2 * ROW_BYTES);

/// Pixel stage, register 3.
struct FogChoiceBlock {
    /// x: the number of the first fog to mix.
    Row first;
    Row unread[2];
    /// x, y, z: the numbers of the next three; w: how many are mixed.
    Row othersAndCount;
    Row last;
};

static_assert(sizeof(FogChoiceBlock) == GROUND_FOG_CHOICE_BYTES);
static_assert(offsetof(FogChoiceBlock, othersAndCount) == 3 * ROW_BYTES);

/// Vertex stage, register 3.
struct VertexPlaceBlock {
    /// Three rows of the matrix from a vertex to view space, and the fourth, which no program reads.
    Row toView[4];
    /// From view space to the space of the reflected picture.
    Row toReflection[4];
    /// x and y: the centre around which far heights are moved; z: where it starts; w: 1 / its length, 0 for never.
    Row heightMove;
    /// x not 0: the vertices carry colours.
    Row vertexColours;
    Row clipPlane;
};

static_assert(sizeof(VertexPlaceBlock) == GROUND_VERTEX_PLACE_BYTES);
static_assert(offsetof(VertexPlaceBlock, heightMove) == 8 * ROW_BYTES);
static_assert(offsetof(VertexPlaceBlock, vertexColours) == 9 * ROW_BYTES);

/// The registers of the blocks.
constexpr uint32_t PIXEL_LAYERS_REGISTER = 1;
constexpr uint32_t PIXEL_PLACEMENT_REGISTER = 2;
constexpr uint32_t PIXEL_FOG_CHOICE_REGISTER = 3;
constexpr uint32_t VERTEX_PLACE_REGISTER = 3;

/// The registers of the pictures.
constexpr uint32_t BAKED_SHADOW_IMAGE = 4;
constexpr uint32_t REFLECTION_IMAGE = 5;
constexpr uint32_t LIGHT1_IMAGE = 13;
constexpr uint32_t PICTURES_IMAGE = 17;

/// The sampler of the layers; every other register clamps.
constexpr uint32_t LAYER_SAMPLER = 0;

// ---------------------------------------------------------------------------------------------------------------
// Values no file gives, and the limits of the ones that can break a picture
// ---------------------------------------------------------------------------------------------------------------

/// The highlight's sharpness in linear light; the other mode has the same number built in.
constexpr float HIGHLIGHT_POWER = 20.0f;
/// Far heights are never moved: the start is beyond every view.
constexpr float HEIGHT_MOVE_START = 1.0e6f;

uint32_t LayerCount(const GroundChunk& chunk) {
    return std::clamp(chunk.layers, 1u, GROUND_MAX_LAYERS);
}

/// Number @p layer of the rows that hold one number a layer.
float& OfLayer(Row* rows, uint32_t layer) {
    Row& row = rows[layer / LAYERS_IN_A_SET];

    switch (layer % LAYERS_IN_A_SET) {
        case 0:
            return row.x;
        case 1:
            return row.y;
        case 2:
            return row.z;
        default:
            return row.w;
    }
}

Row CornerRow(const GroundVector3& origin, const GroundVector3& corner) {
    return { corner.x - origin.x, corner.y - origin.y, 0.0f, 0.0f };
}

} // namespace

GroundChoice ChooseGroundPrograms(const GroundKind& kind, GroundPrograms& programs) {
    programs = {};

    if (kind.layers == 0 || kind.layers > GROUND_MAX_LAYERS) {
        return GroundChoice::LayerCount;
    }

    if (kind.reflects) {
        return GroundChoice::Reflection;
    }

    if (kind.colourGrading) {
        return GroundChoice::ColourGrading;
    }

    if (kind.prepass) {
        // One pair for every chunk: it reads the place and the normal, no layer.
        programs.vertex = { PREPASS_CONTAINER, VERTEX_ENTRY_PLAIN, Stage::Vertex };
        programs.pixel = { PREPASS_CONTAINER, PREPASS_PIXEL_PLAIN, Stage::Pixel };
        return GroundChoice::Chosen;
    }

    const uint32_t moreSets = (kind.layers - 1) / LAYERS_IN_A_SET;
    const uint32_t entry = (kind.shadowMask ? PIXEL_STEP_SHADOW_MASK : 0) + moreSets * PIXEL_STEP_LAYER_SETS + MixValue(kind.mix) * PIXEL_STEP_MIX;

    programs.vertex = { GROUND_CONTAINER, VERTEX_ENTRY_PLAIN, Stage::Vertex };
    programs.pixel = { GROUND_CONTAINER, entry, Stage::Pixel };
    return GroundChoice::Chosen;
}

bool FillGroundLayers(const GroundFrame& frame, const GroundChunk& chunk, std::span<std::byte> to) {
    LayersBlock block;

    for (Row& row : block.ordinary) {
        row = { SWITCH_ON, SWITCH_ON, SWITCH_ON, SWITCH_ON };
    }

    // An offset of 1 with a scale of 0 mixes a layer by its weight alone. It is the value of the layers a chunk
    // does not have too: offsets that are all 0 would divide 0 by 0.
    for (Row& row : block.heightOffset) {
        row = { 1.0f, 1.0f, 1.0f, 1.0f };
    }

    const uint32_t layers = LayerCount(chunk);

    for (uint32_t layer = 0; layer < layers; layer++) {
        const float scale = chunk.heightScale[layer];
        const float offset = chunk.heightOffset[layer];
        const bool neverShows = scale == 0.0f && offset == 0.0f;

        OfLayer(block.heightScale, layer) = scale;
        OfLayer(block.heightOffset, layer) = neverShows ? 1.0f : offset;

        // The programs feed a picture's u with the world's y and its v with the world's x, and both axes fall as
        // the place moves away from the north west corner: hence the sign. Both numbers are the same here.
        const float perUnit = -chunk.repeats[layer] / GROUND_CHUNK_SIDE;
        block.pictureScale[layer] = { perUnit, perUnit, 0.0f, 0.0f };
    }

    block.shadowAndHighlight = { chunk.bakedShadow ? SWITCH_ON : 0.0f, 0.0f, HIGHLIGHT_POWER, 0.0f };
    block.maskScreen = ScreenScale(frame);
    block.lightScreen = ScreenScale(frame);
    block.tuning = { 0.0f, 0.0f, SWITCH_ON, SWITCH_ON };
    return Give(block, to);
}

bool FillGroundPlacement(const GroundFrame& frame, const GroundChunk& chunk, std::span<std::byte> to) {
    PlacementBlock block;

    // The picture of the weights covers the chunk once, from the north west corner, both axes falling.
    block.weightsScale = { -1.0f / GROUND_CHUNK_SIDE, -1.0f / GROUND_CHUNK_SIDE, 0.0f, 0.0f };
    block.corner = CornerRow(frame.origin, chunk.corner);

    const uint32_t layers = LayerCount(chunk);

    // x goes with the world's x, which the programs feed to a picture's v, and y with the world's y, to its u.
    for (uint32_t layer = 0; layer < layers; layer++) {
        block.pictureShift[layer] = { chunk.shift[layer].x, chunk.shift[layer].y, 0.0f, 0.0f };
    }

    return Give(block, to);
}

bool FillGroundPlacementOrigin(const GroundVector3& origin, const GroundVector3& corner, std::span<std::byte> to) {
    return Give(CornerRow(origin, corner), to);
}

bool FillGroundFogChoice(const GroundFrame& frame, std::span<std::byte> to) {
    FogChoiceBlock block;

    // Never a count of 0: with the fogs on it draws black. An empty list mixes the one neutral fog the scene block
    // then holds, and the scene block switches the fogs off as well.
    const uint32_t mixed = std::max(MixedFogs(frame), 1u);

    // Whole numbers held as floats: the programs turn them into integers themselves.
    block.first.x = 0.0f;
    block.othersAndCount = { mixed > 1 ? 1.0f : 0.0f, mixed > 2 ? 2.0f : 0.0f, mixed > 3 ? 3.0f : 0.0f, static_cast<float>(mixed) };
    return Give(block, to);
}

bool FillGroundScene(const GroundFrame& frame, std::span<std::byte> to) {
    return Give(MakeSceneBlock(frame), to);
}

bool FillGroundExtraLight(const GroundFrame&, std::span<std::byte> to) {
    return Give(ExtraLightBlock(), to);
}

bool FillGroundLight(const GroundFrame& frame, std::span<std::byte> to) {
    return Give(MakeLightBlock(frame.groundToView, frame.light), to);
}

bool FillGroundVertexPlace(const GroundFrame& frame, bool vertexColours, std::span<std::byte> to) {
    VertexPlaceBlock block;

    for (uint32_t i = 0; i < MATRIX_SIDE; i++) {
        block.toView[i] = BlockRow(frame.groundToView, i);
        block.toReflection[i] = BlockRow(GroundMatrix(), i);
    }

    block.heightMove = { 0.0f, 0.0f, HEIGHT_MOVE_START, 0.0f };
    block.vertexColours.x = vertexColours ? SWITCH_ON : 0.0f;
    return Give(block, to);
}

bool FillGroundProjection(const GroundFrame& frame, std::span<std::byte> to) {
    return Give(MakeProjectionBlock(frame), to);
}

bool FillGroundPixelRecord(const GroundFrame& frame, const GroundChunk& chunk, const GroundPixelBlocks& blocks, std::span<std::byte> to) {
    // A register these programs do not read still names a slot that holds a picture: a black one.
    Record record = MakeUnreadRecord(blocks.unread, frame.light0, frame.clampSampler);

    record.blocks[PIXEL_LAYERS_REGISTER] = blocks.layers;
    record.blocks[PIXEL_PLACEMENT_REGISTER] = blocks.placement;
    record.blocks[PIXEL_FOG_CHOICE_REGISTER] = blocks.fogChoice;
    record.blocks[PIXEL_SCENE_REGISTER] = blocks.scene;
    record.blocks[PIXEL_EXTRA_LIGHT_REGISTER] = blocks.extraLight;
    record.blocks[PIXEL_LIGHT_REGISTER] = blocks.light;

    // A chunk without a baked shadow has the white picture of a mask that is off.
    record.images[BAKED_SHADOW_IMAGE] = chunk.bakedShadow ? chunk.bakedShadowSlot : frame.shadowMask;
    record.images[REFLECTION_IMAGE] = frame.reflection;
    record.images[LIGHT0_IMAGE] = frame.light0;
    record.images[SHADOW_MASK_IMAGE] = frame.shadowMask;
    record.images[LIGHT1_IMAGE] = frame.light1;
    record.images[FOG_GRID_IMAGE] = frame.fogGrid;
    record.images[PICTURES_IMAGE] = chunk.pictures;

    record.samplers[LAYER_SAMPLER] = frame.layerSampler;
    return Give(record, to);
}

bool FillGroundVertexRecord(const GroundFrame& frame, const GroundVertexBlocks& blocks, std::span<std::byte> to) {
    // The vertex programs of the ground read no picture; the slots are valid ones all the same.
    Record record = MakeUnreadRecord(blocks.unread, frame.light0, frame.clampSampler);

    record.blocks[VERTEX_PLACE_REGISTER] = blocks.place;
    record.blocks[VERTEX_PROJECTION_REGISTER] = blocks.projection;
    return Give(record, to);
}

} // namespace ModernPrograms
