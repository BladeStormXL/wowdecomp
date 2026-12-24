#include "engine/graphics/device/modern-programs/Ground.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <type_traits>

namespace ModernPrograms {

namespace {

// ---------------------------------------------------------------------------------------------------------------
// The choice of programs
// ---------------------------------------------------------------------------------------------------------------

/// The file of the ground's programs, the same name for both stages.
constexpr std::string_view GROUND_CONTAINER = "terrain";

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

struct Row {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 0.0f;
};

constexpr size_t ROW_BYTES = 16;
static_assert(sizeof(Row) == ROW_BYTES);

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

struct FogRecord {
    /// start, end, density, offset.
    Row range;
    /// x not 0: an older fog, clamp((y - distance) * z, 0, 1) ^ w, which reads neither the row before nor the heights.
    Row older;
    /// The plane of the height, in view space: the height of a place over it is its dot with (place, 1).
    Row plane;
    /// The near colour; w: 1 / the thickness of the band over the plane.
    Row nearColourAndRange;
    /// x: the density over the band; y, z, w: the far colour.
    Row lowDensityAndFarColour;
    /// x: the cosine at which the sun's cone starts; y, z, w: the sun's colour in the fog.
    Row sunConeAndColour;
    /// The near colour over the band; w: the distance from the near colour to the far one.
    Row lowNearColourAndDistance;
    /// x: the strength of the sun in the fog.
    Row sunStrength;
    /// Toward the sun, in view space; w: the slack of the height.
    Row towardSunAndSlack;
    /// A cubic of 1 - the height in the band: 1 minus its result is the share of what is over the band.
    Row heightCurve;
    /// The end fog on the plane, and over the band.
    Row endCurve;
    Row endLowCurve;
    /// The far and the near distance of the end fog, the share of the ordinary fog that is kept, the weight.
    Row endAndWeight;
    /// The far colour over the band; w: where the colours start to change.
    Row lowFarColourAndStart;
};

constexpr size_t FOG_RECORD_ROWS = 14;
static_assert(sizeof(FogRecord) == FOG_RECORD_ROWS * ROW_BYTES);
static_assert(offsetof(FogRecord, endAndWeight) == 12 * ROW_BYTES);

/// Pixel stage, register 5.
struct SceneBlock {
    FogRecord fogs[GROUND_MAX_FOGS];
    /// x: the far end of the fog grid; y not 0: no fog of the list is drawn.
    Row gridAndSwitch;
    /// x and y: 1 / the size of the screen, for the lights, then for the mask.
    Row lightScreen;
    Row maskScreen;
    Row unread0;
    /// y above 0: the light is added up in linear space.
    Row lightMode;
    /// The world's up, in view space.
    Row up;
    Row unread1[4];
    /// x: the near end of the lights kept in a volume; z: what its depth is divided by.
    Row volume;
    /// y: the saturation of that volume.
    Row volumeColour;
};

static_assert(sizeof(SceneBlock) == GROUND_SCENE_BYTES);
static_assert(offsetof(SceneBlock, gridAndSwitch) == 168 * ROW_BYTES);
static_assert(offsetof(SceneBlock, lightMode) == 172 * ROW_BYTES);
static_assert(offsetof(SceneBlock, up) == 173 * ROW_BYTES);
static_assert(offsetof(SceneBlock, volume) == 178 * ROW_BYTES);

/// Pixel stage, register 7.
struct ExtraLightBlock {
    /// The direction, in view space; w: the strength, 0 for none.
    Row directionAndStrength;
    Row colour;
};

static_assert(sizeof(ExtraLightBlock) == GROUND_EXTRA_LIGHT_BYTES);

/// Pixel stage, register 8.
struct LightBlock {
    Row skyAmbient;
    Row horizonAmbient;
    Row groundAmbient;
    /// The way the sunlight travels, in view space.
    Row sunDirection;
    /// Where the sunlight fades around, then x: where the fade starts, y: 1 / its length, z: its strength, 0 for none.
    Row fadeCentre;
    Row fade;
    Row sunColour;
    Row highlightColour;
    /// x not 0: the edges of the triangles are darkened; y: the strength of the highlight.
    Row edgesAndHighlight;
    Row unread;
    /// The world's up, in view space.
    Row up;
};

static_assert(sizeof(LightBlock) == GROUND_LIGHT_BYTES);
static_assert(offsetof(LightBlock, sunColour) == 6 * ROW_BYTES);
static_assert(offsetof(LightBlock, up) == 10 * ROW_BYTES);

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

/// Vertex stage, register 4.
struct ProjectionBlock {
    Row toClip[4];
    /// The frame before, for the passes that write motion.
    Row unread[12];
};

static_assert(sizeof(ProjectionBlock) == GROUND_PROJECTION_BYTES);

/// The record of a draw, as Layout.h describes it.
constexpr uint32_t RECORD_IMAGE_REGISTERS = 64;
constexpr uint32_t RECORD_SAMPLER_REGISTERS = 16;

struct Record {
    uint64_t blocks[RECORD_BLOCK_ADDRESSES];
    uint32_t unused[RECORD_FIRST_IMAGE_WORD];
    uint32_t images[RECORD_IMAGE_REGISTERS];
    uint32_t samplers[RECORD_SAMPLER_REGISTERS];
};

static_assert(sizeof(Record) == RECORD_BYTES);
static_assert(offsetof(Record, images) == sizeof(uint64_t) * RECORD_BLOCK_ADDRESSES + sizeof(uint32_t) * RECORD_FIRST_IMAGE_WORD);
static_assert(offsetof(Record, samplers) == sizeof(uint64_t) * RECORD_BLOCK_ADDRESSES + sizeof(uint32_t) * RECORD_FIRST_SAMPLER_WORD);

/// The registers of the blocks.
constexpr uint32_t PIXEL_LAYERS_REGISTER = 1;
constexpr uint32_t PIXEL_PLACEMENT_REGISTER = 2;
constexpr uint32_t PIXEL_FOG_CHOICE_REGISTER = 3;
constexpr uint32_t PIXEL_SCENE_REGISTER = 5;
constexpr uint32_t PIXEL_EXTRA_LIGHT_REGISTER = 7;
constexpr uint32_t PIXEL_LIGHT_REGISTER = 8;
constexpr uint32_t VERTEX_PLACE_REGISTER = 3;
constexpr uint32_t VERTEX_PROJECTION_REGISTER = 4;

/// The registers of the pictures.
constexpr uint32_t BAKED_SHADOW_IMAGE = 4;
constexpr uint32_t REFLECTION_IMAGE = 5;
constexpr uint32_t LIGHT0_IMAGE = 11;
constexpr uint32_t SHADOW_MASK_IMAGE = 12;
constexpr uint32_t LIGHT1_IMAGE = 13;
constexpr uint32_t FOG_GRID_IMAGE = 16;
constexpr uint32_t PICTURES_IMAGE = 17;

/// The sampler of the layers; every other register clamps.
constexpr uint32_t LAYER_SAMPLER = 0;

// ---------------------------------------------------------------------------------------------------------------
// Values no file gives, and the limits of the ones that can break a picture
// ---------------------------------------------------------------------------------------------------------------

/// The highlight's sharpness in linear light; the other mode has the same number built in.
constexpr float HIGHLIGHT_POWER = 20.0f;
/// The far end of the fog grid: the ground reads no grid, but the number divides elsewhere.
constexpr float FOG_GRID_FAR = 1000.0f;
/// The volume of lights is not drawn: these keep its formulas whole.
constexpr float LIGHT_VOLUME_NEAR = 1.0f;
constexpr float LIGHT_VOLUME_DEPTH = 1.0f;
constexpr float LIGHT_VOLUME_SATURATION = 1.0f;
/// Far heights are never moved: the start is beyond every view.
constexpr float HEIGHT_MOVE_START = 1.0e6f;
/// A sun cone that starts at 1 divides by 0.
constexpr float MAX_SUN_CONE = 0.999f;
constexpr float SWITCH_ON = 1.0f;

/// The numbers of a matrix, as GroundMatrix lays them.
constexpr uint32_t MATRIX_SIDE = 4;
constexpr uint32_t MATRIX_UP_ROW = 2;
constexpr uint32_t MATRIX_MOVE_ROW = 3;

float At(const GroundMatrix& matrix, uint32_t row, uint32_t column) {
    return matrix.m[row * MATRIX_SIDE + column];
}

/// Row @p i of a block: what gives number i of the result when it is multiplied with (place, 1).
Row BlockRow(const GroundMatrix& matrix, uint32_t i) {
    return { At(matrix, 0, i), At(matrix, 1, i), At(matrix, 2, i), At(matrix, 3, i) };
}

/// A direction of the world in view space. Moving the origin does not turn it.
GroundVector3 ToView(const GroundMatrix& groundToView, const GroundVector3& direction) {
    GroundVector3 view;
    view.x = direction.x * At(groundToView, 0, 0) + direction.y * At(groundToView, 1, 0) + direction.z * At(groundToView, 2, 0);
    view.y = direction.x * At(groundToView, 0, 1) + direction.y * At(groundToView, 1, 1) + direction.z * At(groundToView, 2, 1);
    view.z = direction.x * At(groundToView, 0, 2) + direction.y * At(groundToView, 1, 2) + direction.z * At(groundToView, 2, 2);
    return view;
}

GroundVector3 UpInView(const GroundMatrix& groundToView) {
    return { At(groundToView, MATRIX_UP_ROW, 0), At(groundToView, MATRIX_UP_ROW, 1), At(groundToView, MATRIX_UP_ROW, 2) };
}

/// The height of the eye over the origin. Summed in double: the three products nearly cancel.
float EyeHeight(const GroundMatrix& groundToView) {
    double height = 0.0;

    for (uint32_t i = 0; i < 3; i++) {
        height -= static_cast<double>(At(groundToView, MATRIX_MOVE_ROW, i)) * static_cast<double>(At(groundToView, MATRIX_UP_ROW, i));
    }

    return static_cast<float>(height);
}

Row WithW(const GroundVector3& v, float w) {
    return { v.x, v.y, v.z, w };
}

Row FromCurve(const std::array<float, 4>& curve) {
    return { curve[0], curve[1], curve[2], curve[3] };
}

Row ScreenScale(const GroundFrame& frame) {
    // A frame without a size must not divide by 0.
    const float width = static_cast<float>(std::max(frame.width, 1u));
    const float height = static_cast<float>(std::max(frame.height, 1u));
    return { 1.0f / width, 1.0f / height, 0.0f, 0.0f };
}

uint32_t LayerCount(const GroundChunk& chunk) {
    return std::clamp(chunk.layers, 1u, GROUND_MAX_LAYERS);
}

uint32_t MixedFogs(const GroundFrame& frame) {
    return static_cast<uint32_t>(std::min<size_t>(frame.fogs.size(), GROUND_MIXED_FOGS));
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

/**
 * The record of a fog, with every value that could break the picture brought back to one that cannot.
 *
 * @param weight  its share, the shares of the mixed fogs already summing to 1
 */
FogRecord MakeFogRecord(const GroundFog& given, float weight, const GroundFrame& frame) {
    const GroundFog neutral;
    const GroundVector3 up = UpInView(frame.groundToView);
    const GroundVector3 sun = ToView(frame.groundToView, frame.light.sunDirection);
    // An end of 0 would make the fog opaque from the eye on.
    const float end = given.end > 0.0f ? given.end : neutral.end;
    // Both divide.
    const float colourDistance = given.colourDistance != 0.0f ? given.colourDistance : neutral.colourDistance;
    const bool endsDiffer = given.endFar != given.endNear;

    FogRecord record;
    record.range = { given.start, end, given.density, given.offset };

    if (given.older) {
        // A line without a length would divide by 0, and one that falls backwards is no fog of any map. One without
        // an end has a slope of 0, which the program would take as fog everywhere.
        const float length = given.end - given.start;
        const float slope = 1.0f / length;
        const bool draws = given.end > 0.0f && length > 0.0f && std::isnormal(slope) && given.olderPower > 0.0f && std::isfinite(given.olderPower);
        record.older = draws ? Row{ SWITCH_ON, given.end, slope, given.olderPower } : Row{ SWITCH_ON, neutral.end, 1.0f, 1.0f };
    }

    // Both heights are taken over the origin: the eye's by the matrix, the plane's here.
    record.plane = WithW(up, EyeHeight(frame.groundToView) - (given.height - frame.origin.z));
    record.nearColourAndRange = WithW(given.nearColour, given.heightRange);
    record.lowDensityAndFarColour = { given.heightDensity, given.farColour.x, given.farColour.y, given.farColour.z };
    record.sunConeAndColour = { std::min(given.sunCone, MAX_SUN_CONE), given.sunColour.x, given.sunColour.y, given.sunColour.z };
    record.lowNearColourAndDistance = WithW(given.lowNearColour, colourDistance);
    record.sunStrength = { given.sunStrength, 0.0f, 0.0f, 0.0f };
    record.towardSunAndSlack = { -sun.x, -sun.y, -sun.z, given.heightSlack };
    record.heightCurve = FromCurve(given.heightCurve);
    record.endCurve = FromCurve(given.endCurve);
    record.endLowCurve = FromCurve(given.endLowCurve);
    record.endAndWeight = { endsDiffer ? given.endFar : neutral.endFar, endsDiffer ? given.endNear : neutral.endNear, given.endShare, weight };
    record.lowFarColourAndStart = WithW(given.lowFarColour, given.colourStart);
    return record;
}

/// Copies a block over the memory of the caller, once.
template <typename Block>
bool Give(const Block& block, std::span<std::byte> to) {
    static_assert(std::is_trivially_copyable_v<Block>);

    if (to.size() < sizeof(Block)) {
        return false;
    }

    std::memcpy(to.data(), &block, sizeof(Block));
    return true;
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
        return GroundChoice::Prepass;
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
    SceneBlock block;

    const uint32_t fogs = static_cast<uint32_t>(std::min<size_t>(frame.fogs.size(), GROUND_MAX_FOGS));
    const uint32_t mixed = MixedFogs(frame);
    float sum = 0.0f;

    for (uint32_t fog = 0; fog < mixed; fog++) {
        sum += std::max(frame.fogs[fog].weight, 0.0f);
    }

    for (uint32_t fog = 0; fog < fogs; fog++) {
        float weight = std::max(frame.fogs[fog].weight, 0.0f);

        // The shares of the fogs a pixel mixes must sum to 1; shares that are all 0 become equal ones.
        if (fog < mixed) {
            weight = sum > 0.0f ? weight / sum : 1.0f / static_cast<float>(mixed);
        }

        block.fogs[fog] = MakeFogRecord(frame.fogs[fog], weight, frame);
    }

    if (fogs == 0) {
        block.fogs[0] = MakeFogRecord(GroundFog(), 1.0f, frame);
    }

    block.gridAndSwitch = { FOG_GRID_FAR, fogs == 0 ? SWITCH_ON : 0.0f, 0.0f, 0.0f };
    block.lightScreen = ScreenScale(frame);
    block.maskScreen = ScreenScale(frame);
    block.lightMode = { 0.0f, frame.light.linear ? SWITCH_ON : 0.0f, 0.0f, 0.0f };
    block.up = WithW(UpInView(frame.groundToView), 0.0f);
    block.volume = { LIGHT_VOLUME_NEAR, 0.0f, LIGHT_VOLUME_DEPTH, 0.0f };
    block.volumeColour = { 0.0f, LIGHT_VOLUME_SATURATION, 0.0f, 0.0f };
    return Give(block, to);
}

bool FillGroundExtraLight(const GroundFrame&, std::span<std::byte> to) {
    return Give(ExtraLightBlock(), to);
}

bool FillGroundLight(const GroundFrame& frame, std::span<std::byte> to) {
    const GroundLight& light = frame.light;
    LightBlock block;

    block.skyAmbient = WithW(light.skyAmbient, 0.0f);
    block.horizonAmbient = WithW(light.horizonAmbient, 0.0f);
    block.groundAmbient = WithW(light.groundAmbient, 0.0f);
    block.sunDirection = WithW(ToView(frame.groundToView, light.sunDirection), 0.0f);
    block.sunColour = WithW(light.sunColour, 0.0f);
    block.highlightColour = WithW(light.highlightColour, 0.0f);
    block.edgesAndHighlight = { 0.0f, light.highlightStrength, 0.0f, 0.0f };
    block.up = WithW(UpInView(frame.groundToView), 0.0f);
    return Give(block, to);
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
    ProjectionBlock block;

    for (uint32_t i = 0; i < MATRIX_SIDE; i++) {
        block.toClip[i] = BlockRow(frame.viewToClip, i);
    }

    return Give(block, to);
}

bool FillGroundPixelRecord(const GroundFrame& frame, const GroundChunk& chunk, const GroundPixelBlocks& blocks, std::span<std::byte> to) {
    Record record = {};

    std::fill(std::begin(record.blocks), std::end(record.blocks), blocks.unread);
    record.blocks[PIXEL_LAYERS_REGISTER] = blocks.layers;
    record.blocks[PIXEL_PLACEMENT_REGISTER] = blocks.placement;
    record.blocks[PIXEL_FOG_CHOICE_REGISTER] = blocks.fogChoice;
    record.blocks[PIXEL_SCENE_REGISTER] = blocks.scene;
    record.blocks[PIXEL_EXTRA_LIGHT_REGISTER] = blocks.extraLight;
    record.blocks[PIXEL_LIGHT_REGISTER] = blocks.light;

    // A register these programs do not read still names a slot that holds a picture: a black one.
    std::fill(std::begin(record.images), std::end(record.images), frame.light0);
    // A chunk without a baked shadow has the white picture of a mask that is off.
    record.images[BAKED_SHADOW_IMAGE] = chunk.bakedShadow ? chunk.bakedShadowSlot : frame.shadowMask;
    record.images[REFLECTION_IMAGE] = frame.reflection;
    record.images[LIGHT0_IMAGE] = frame.light0;
    record.images[SHADOW_MASK_IMAGE] = frame.shadowMask;
    record.images[LIGHT1_IMAGE] = frame.light1;
    record.images[FOG_GRID_IMAGE] = frame.fogGrid;
    record.images[PICTURES_IMAGE] = chunk.pictures;

    std::fill(std::begin(record.samplers), std::end(record.samplers), frame.clampSampler);
    record.samplers[LAYER_SAMPLER] = frame.layerSampler;
    return Give(record, to);
}

bool FillGroundVertexRecord(const GroundFrame& frame, const GroundVertexBlocks& blocks, std::span<std::byte> to) {
    Record record = {};

    std::fill(std::begin(record.blocks), std::end(record.blocks), blocks.unread);
    record.blocks[VERTEX_PLACE_REGISTER] = blocks.place;
    record.blocks[VERTEX_PROJECTION_REGISTER] = blocks.projection;

    // The vertex programs of the ground read no picture; the slots are valid ones all the same.
    std::fill(std::begin(record.images), std::end(record.images), frame.light0);
    std::fill(std::begin(record.samplers), std::end(record.samplers), frame.clampSampler);
    return Give(record, to);
}

} // namespace ModernPrograms
