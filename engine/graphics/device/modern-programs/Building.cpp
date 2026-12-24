#include "engine/graphics/device/modern-programs/Building.h"

#include <algorithm>
#include <cmath>
#include "engine/graphics/device/modern-programs/FrameBlocks.h"

namespace ModernPrograms {

namespace {

// ---------------------------------------------------------------------------------------------------------------
// The shaders of the files
// ---------------------------------------------------------------------------------------------------------------

/// What gives a set of coordinates to the pixel program, by the numbers of the vertex program.
enum class Coordinates : uint32_t {
    /// The first set of the vertex, moved, and the second one.
    First = 0,
    Second = 1,
    /// A sphere of the surroundings, and the mirrored direction as it is.
    Sphere = 2,
    Mirrored = 3,
    None = 4,
    /// The place in the world, at the size of a layer of the ground.
    OverGround = 5,
    /// The third set, which never moves.
    Third = 6,
};

/// What a texture of a file does, which says what stands for it when it is missing or switched off.
enum class Role : uint8_t {
    /// Mixed by its alpha or by the vertices.
    Layer,
    /// Added over the light.
    Mirror,
    /// Twice its value multiplies the layer under it.
    MirrorFactor,
    Glow,
    /// Added to the light that the first layer takes, so black when it is missing.
    Baked,
};

struct Shader {
    uint32_t number;
    uint32_t pictures;
    std::array<Role, 3> roles;
    std::array<Coordinates, 3> coordinates;
    uint32_t vertexNeeds;
    /// The shader that draws the same less the mirror, and the one that draws the first layer alone. Its own number: none does.
    uint32_t withoutMirror;
    uint32_t firstLayer;
};

/// The first texture alone: with its alpha, and without.
constexpr uint32_t SHADER_DIFFUSE = 0;
constexpr uint32_t SHADER_OPAQUE = 4;
constexpr uint32_t SHADER_TWO_LAYERS_OPAQUE = 13;
constexpr uint32_t SHADER_LAST = 24;

constexpr uint32_t SHADER_TWO_LAYERS_TERRAIN = 8;
constexpr uint32_t SHADER_WATER_WINDOW = 10;
constexpr uint32_t SHADER_SUBMARINE_WINDOW = 14;
constexpr uint32_t SHADER_BAKED = 21;
constexpr uint32_t SHADER_PARALLAX = 22;
/// Its first texture is mirrored, the next four are layers and the last four their heights.
constexpr uint32_t SHADER_LAYERS_HEIGHTS = 23;

constexpr std::array<Role, 3> ONE_LAYER = { Role::Layer, Role::Layer, Role::Layer };
constexpr std::array<Coordinates, 3> FIRST_ONLY = { Coordinates::First, Coordinates::None, Coordinates::None };
constexpr std::array<Coordinates, 3> FIRST_SECOND = { Coordinates::First, Coordinates::Second, Coordinates::None };
constexpr std::array<Coordinates, 3> FIRST_MIRRORED = { Coordinates::First, Coordinates::Mirrored, Coordinates::None };
constexpr std::array<Coordinates, 3> FIRST_SPHERE_SECOND = { Coordinates::First, Coordinates::Sphere, Coordinates::Second };
constexpr std::array<Coordinates, 3> FIRST_SECOND_THIRD = { Coordinates::First, Coordinates::Second, Coordinates::Third };
constexpr uint32_t TWO_LAYERS_NEED = BUILDING_SECOND_COLOUR | BUILDING_COORDINATES_2;

constexpr Shader SHADERS[] = {
    { 0, 1, ONE_LAYER, FIRST_ONLY, 0, 0, 0 },
    { 1, 1, ONE_LAYER, FIRST_ONLY, 0, 1, 1 },
    { 2, 1, ONE_LAYER, FIRST_ONLY, 0, 2, 2 },
    { 3, 2, { Role::Layer, Role::Mirror, Role::Layer }, FIRST_MIRRORED, 0, SHADER_OPAQUE, 3 },
    { 4, 1, ONE_LAYER, FIRST_ONLY, 0, 4, 4 },
    { 5, 2, { Role::Layer, Role::Mirror, Role::Layer }, FIRST_MIRRORED, 0, SHADER_OPAQUE, 5 },
    { 6, 2, ONE_LAYER, FIRST_SECOND, TWO_LAYERS_NEED, 6, SHADER_DIFFUSE },
    { 7, 3, { Role::Layer, Role::Layer, Role::Mirror }, { Coordinates::First, Coordinates::Second, Coordinates::Sphere }, TWO_LAYERS_NEED, SHADER_TWO_LAYERS_OPAQUE, SHADER_OPAQUE },
    { 8, 2, ONE_LAYER, { Coordinates::First, Coordinates::OverGround, Coordinates::None }, BUILDING_SECOND_COLOUR, 8, SHADER_DIFFUSE },
    { 9, 2, { Role::Layer, Role::Glow, Role::Layer }, FIRST_SECOND, TWO_LAYERS_NEED, 9, SHADER_DIFFUSE },
    { 11, 3, { Role::Layer, Role::MirrorFactor, Role::Glow }, FIRST_SPHERE_SECOND, TWO_LAYERS_NEED, 11, SHADER_OPAQUE },
    { 12, 3, { Role::Layer, Role::Mirror, Role::Glow }, FIRST_SPHERE_SECOND, TWO_LAYERS_NEED, 12, SHADER_OPAQUE },
    { 13, 2, ONE_LAYER, FIRST_SECOND, TWO_LAYERS_NEED, 13, SHADER_OPAQUE },
    { 15, 2, { Role::Layer, Role::Glow, Role::Layer }, FIRST_SECOND, TWO_LAYERS_NEED, 15, SHADER_DIFFUSE },
    { 16, 1, ONE_LAYER, FIRST_ONLY, 0, 16, 16 },
    { 17, 3, { Role::Layer, Role::MirrorFactor, Role::Glow }, FIRST_SPHERE_SECOND, TWO_LAYERS_NEED, 17, SHADER_OPAQUE },
    { 18, 3, ONE_LAYER, FIRST_SECOND_THIRD, TWO_LAYERS_NEED | BUILDING_COORDINATES_3, 18, SHADER_DIFFUSE },
    { 19, 2, ONE_LAYER, FIRST_SECOND, TWO_LAYERS_NEED, 19, SHADER_DIFFUSE },
    { 20, 3, ONE_LAYER, FIRST_SECOND_THIRD, BUILDING_COORDINATES_2 | BUILDING_COORDINATES_3, 20, SHADER_DIFFUSE },
    // Its second texture is the baked light, all three on the first set.
    { SHADER_BAKED, 3, { Role::Layer, Role::Baked, Role::Glow }, FIRST_ONLY, 0, SHADER_BAKED, SHADER_BAKED },
    // The vertex program gives it the four sets of the vertex whatever the coordinates here.
    { SHADER_LAYERS_HEIGHTS, 9, { Role::Mirror, Role::Layer, Role::Layer }, FIRST_ONLY, BUILDING_COORDINATES_2 | BUILDING_COORDINATES_3 | BUILDING_COORDINATES_4 | BUILDING_WEIGHTS,
        SHADER_LAYERS_HEIGHTS, SHADER_OPAQUE },
    // The mirror of shader 5, with the alpha of a third texture.
    { SHADER_LAST, 3, { Role::Layer, Role::Mirror, Role::Layer }, FIRST_MIRRORED, 0, SHADER_LAST, SHADER_LAST },
};

const Shader* FindShader(uint32_t number) {
    const Shader* const found = std::ranges::find(SHADERS, number, &Shader::number);
    return found == std::end(SHADERS) ? nullptr : found;
}

/// What is drawn for a shader of a file once the quality is counted in.
struct Drawn {
    const Shader* shader;
    /// The texture of the file that the shader's first one is.
    uint32_t firstPicture;
};

/// The programs draw the first texture alone for a number they do not know: so does this.
Drawn FindDrawn(uint32_t number, const BuildingQuality& quality) {
    const Shader* shader = FindShader(number);

    if (!shader) {
        return { &SHADERS[0], 0 };
    }

    Drawn drawn = { shader, 0 };

    if (!quality.layers && shader->firstLayer != shader->number) {
        drawn = { FindShader(shader->firstLayer), number == SHADER_LAYERS_HEIGHTS ? 1u : 0u };
    }

    if (!quality.reflections && drawn.shader->withoutMirror != drawn.shader->number) {
        drawn.shader = FindShader(drawn.shader->withoutMirror);
    }

    return drawn;
}

// ---------------------------------------------------------------------------------------------------------------
// The choice of programs
// ---------------------------------------------------------------------------------------------------------------

/// The files of the programs, the same names for both stages: one for the colours and for what is cut out of the prepass, one for
/// the rest of the prepass.
constexpr std::string_view COLOUR_CONTAINER = "uber";
constexpr std::string_view PREPASS_CONTAINER = "prepassmapobj";

/// An entry of the pixel file of the colours is a sum of these.
constexpr uint32_t PIXEL_ALWAYS = 48;
constexpr uint32_t PIXEL_LIGHT_CELLS = 1;
constexpr uint32_t PIXEL_SHADOW_MASK = 2;
constexpr uint32_t PIXEL_PREPASS = 4;
constexpr uint32_t PIXEL_NO_FOGS = 12;
constexpr uint32_t PIXEL_SIMPLE_LIGHT = 96;

/// The same number: with PIXEL_LIGHT_CELLS the shadow comes from the maps of the sun.
constexpr uint32_t PIXEL_SHADOW_MAPS = PIXEL_SHADOW_MASK;

/// The same for the vertex files. All placements of a draw are in one block.
constexpr uint32_t VERTEX_PLACES = 2;
constexpr uint32_t VERTEX_PREPASS = 8;
constexpr uint32_t PREPASS_VERTEX_PLACES = 4;
constexpr uint32_t PREPASS_PIXEL_PLAIN = 0;

bool IsBlended(BuildingBlend blend) {
    return blend == BuildingBlend::Blended || blend == BuildingBlend::Added;
}

/// Whether the program of the prepass takes a cut out batch for a whole one: it does not read the alpha that the program
/// of the colours cuts by.
bool IsUncutInPrepass(uint32_t drawnShader) {
    return drawnShader == SHADER_TWO_LAYERS_TERRAIN || drawnShader == SHADER_BAKED || drawnShader == SHADER_LAST;
}

// ---------------------------------------------------------------------------------------------------------------
// The blocks, row by row
// ---------------------------------------------------------------------------------------------------------------

/// Four whole numbers of a block.
struct Words {
    uint32_t x = 0;
    uint32_t y = 0;
    uint32_t z = 0;
    uint32_t w = 0;
};

static_assert(sizeof(Words) == ROW_BYTES);

/// Pixel stage, register 0.
struct SurfaceBlock {
    /// x: the number of the first fog to mix; z: that of the fog whose colours all of them take.
    Row firstFog;
    /// w not 0: the fog grid is read here.
    Row grid;
    /// x: one of the two below.
    Row fogUse;
    /// x, y, z: the numbers of the next three fogs; w: how many are mixed.
    Row otherFogs;
    Row unread0;
    /// y: how much of the pixels is drawn, 1 all of them.
    Row fade;
    /// x: multiplies the alpha.
    Row alpha;
    Row unread1[11];
    /// x multiplies the colour, y the alpha.
    Row colour;
    /// A flat colour; w: its share.
    Row flat;
    /// The rooms: what stands for the first three rows of the light block, then for the sun.
    Row skyAmbient;
    Row groundAmbient;
    Row horizonAmbient;
    Row sunColour;
    Row unread2;
    /// z: how much of the fog is taken.
    Row fogShare;
    /// x: what the alpha does; y: how the light is made; w: 1 mixes the light of the rooms in.
    Words modes;
    Words dither;
};

static_assert(sizeof(SurfaceBlock) == BUILDING_SURFACE_BYTES);
static_assert(offsetof(SurfaceBlock, fade) == 5 * ROW_BYTES);
static_assert(offsetof(SurfaceBlock, colour) == 18 * ROW_BYTES);
static_assert(offsetof(SurfaceBlock, skyAmbient) == 20 * ROW_BYTES);
static_assert(offsetof(SurfaceBlock, fogShare) == 25 * ROW_BYTES);
static_assert(offsetof(SurfaceBlock, modes) == 26 * ROW_BYTES);

/// SurfaceBlock::fogUse.x: the fog mixes its colour in, or it only takes light away, from the alpha too.
constexpr float FOG_MIXES = 0.0f;
constexpr float FOG_DARKENS = 1.0f;
/// SurfaceBlock::modes.x.
constexpr uint32_t ALPHA_OF_TEXTURE = 0;
constexpr uint32_t ALPHA_ONE = 1;
constexpr uint32_t ALPHA_TESTED = 2;
constexpr uint32_t ALPHA_ADDED = 4;
/// SurfaceBlock::modes.y.
constexpr uint32_t LIGHT_NONE = 0;
constexpr uint32_t LIGHT_WITH_BAKED = 2;

/// Pixel stage, register 2.
struct MaterialBlock {
    Row unread0[4];
    /// x: the shader.
    Words shader;
    Row tint;
    Row unread1[3];
};

static_assert(sizeof(MaterialBlock) == BUILDING_MATERIAL_BYTES);
static_assert(offsetof(MaterialBlock, shader) == 4 * ROW_BYTES);

/// Pixel stage, register 4.
struct CellsBlock {
    /// x: where the first slice starts; z: the end of the last one over it.
    Row depth;
    Words counts;
    /// x: 0 for no light at all.
    Words on;
};

static_assert(sizeof(CellsBlock) == BUILDING_CELLS_BYTES);

/// Pixel stage, register 6.
struct ScreenBlock {
    /// For the passes that write motion.
    Row motion;
    /// x and y: 1 / the size of the screen, for the fog grid.
    Row screen;
};

static_assert(sizeof(ScreenBlock) == BUILDING_SCREEN_BYTES);

/// Vertex stage, register 1: this, then a PlaceRows for each placement.
struct PlacesStart {
    /// Two rows a set of coordinates: x and y multiply it, w is added.
    Row firstSet[2];
    Row secondSet[2];
    Row clipPlane;
};

struct PlaceRows {
    Row toView[3];
    Row previousToView[3];
    /// x and y: a fade with the depth, 0 and 1 for none; z: the share of the baked light in the alpha outside.
    Row fade;
};

static_assert(sizeof(PlacesStart) == BUILDING_PLACES_START_BYTES);
static_assert(sizeof(PlaceRows) == BUILDING_PLACE_BYTES);

/// Vertex stage, register 2.
struct CoordinatesBlock {
    /// x: the shader.
    Words shader;
    /// x, y, z: a Coordinates for each set of the pixel program; w not 1: the first colour does not tint.
    Words sources;
};

static_assert(sizeof(CoordinatesBlock) == BUILDING_COORDINATES_BYTES);

/// A light of the list: the names say what the programs read of it.
struct LampRecord {
    Row unread0[4];
    /// In view space.
    Row place;
    /// The way a cone shines, in view space.
    Row direction;
    /// The colour far from the light, then near it; w: where the first is whole, and where the second ends.
    Row farColour;
    Row nearColour;
    /// x: where the light starts to fall; z: 1 / the distance over which it does; w: the power of the edge of a cone.
    Row fall;
    Row unread1;
    /// The cosines of a cone: x where its edge starts, y where it ends, z 1 / the difference.
    Row cone;
    /// x: one of the two below; z: flags.
    Words kind;
};

constexpr uint32_t LAMP_ALL_SIDES = 0;
constexpr uint32_t LAMP_CONE = 1;

static_assert(sizeof(LampRecord) == BUILDING_LAMP_BYTES);
static_assert(offsetof(LampRecord, place) == 4 * ROW_BYTES);
static_assert(offsetof(LampRecord, cone) == 10 * ROW_BYTES);
static_assert(offsetof(LampRecord, kind) == 11 * ROW_BYTES);

struct ShadowMapRows {
    /// From view space to the map; the last row divides.
    Row toMap[4];
    /// The part of the map that is read, in 0 to 1: its first corner, then its last.
    Row part;
    /// x: up to which distance along the view; y: the texels across.
    Row farthestAndSize;
};

/// Pixel stage, register 9.
struct ShadowsBlock {
    ShadowMapRows maps[BUILDING_MAX_SHADOW_MAPS];
    Row unread0[6];
    /// Two points beside the middle one in each row.
    Row points[2];
    Row unread1[14];
    /// x: how many maps; y not 0: the last one is for the rooms.
    Words count;
    Row unread2[95];
    /// x: multiplies what the maps let through; as whole numbers, y not 0: the maps are read, z not 0: other maps, which stay.
    float strength;
    uint32_t mapsOn;
    uint32_t stayingMapsOn;
    uint32_t unread3;
};

static_assert(sizeof(ShadowsBlock) == BUILDING_SHADOWS_BYTES);
static_assert(offsetof(ShadowsBlock, points) == 30 * ROW_BYTES);
static_assert(offsetof(ShadowsBlock, count) == 46 * ROW_BYTES);
static_assert(offsetof(ShadowsBlock, strength) == 142 * ROW_BYTES);

/// The registers of the blocks.
constexpr uint32_t PIXEL_SURFACE_REGISTER = 0;
constexpr uint32_t PIXEL_MATERIAL_REGISTER = 2;
constexpr uint32_t PIXEL_CELLS_REGISTER = 4;
constexpr uint32_t PIXEL_SCREEN_REGISTER = 6;
constexpr uint32_t PIXEL_SHADOWS_REGISTER = 9;
constexpr uint32_t VERTEX_PLACES_REGISTER = 1;
constexpr uint32_t VERTEX_COORDINATES_REGISTER = 2;

/// The registers of the pictures: those of a material in the order of its textures, then the others.
constexpr uint32_t MATERIAL_IMAGES[BUILDING_MAX_PICTURES] = { 0, 1, 2, 3, 4, 17, 18, 19, 20 };
constexpr uint32_t LIGHT1_IMAGE = 23;
constexpr uint32_t LIGHT_VOLUME_IMAGE = 24;
constexpr uint32_t SHADOW_MAPS_IMAGE = 6;
constexpr uint32_t SHADOW_MAPS_SAMPLER = 6;

/// The samplers of a material; every other register clamps.
constexpr uint32_t MATERIAL_SAMPLERS = 5;

// ---------------------------------------------------------------------------------------------------------------
// The filling
// ---------------------------------------------------------------------------------------------------------------

/// A layer that lies on the world repeats this often in a unit: 8 times over a chunk of ground.
constexpr float GROUND_REPEATS = 0.24f;
/// A light must fall over some distance.
constexpr float SHORTEST_FALL = 1.0e-3f;
constexpr float SHORTEST_COSINE_FALL = 1.0e-4f;

Vector3 Sum(const Vector3& a, const Vector3& b) {
    return { a.x + b.x, a.y + b.y, a.z + b.z };
}

/// How many fogs of the scene block are those of the frame: one that draws nothing stands for none.
uint32_t FrameFogs(const BuildingFrame& frame) {
    return static_cast<uint32_t>(std::clamp<size_t>(frame.frame.fogs.size(), 1, MAX_FOGS));
}

/// How many it holds with those of the groups. Where there is room, one that draws nothing comes after them.
uint32_t AllFogs(const BuildingFrame& frame) {
    return static_cast<uint32_t>(std::min<size_t>(FrameFogs(frame) + frame.groupFogs.size(), MAX_FOGS));
}

/// What a surface adds to the ambient colours by itself.
Vector3 OwnLight(const BuildingLight& light, const BuildingMaterial& material) {
    return material.unlit ? Vector3() : Sum(light.highlight, material.glow);
}

/// Row @p i of a block for a place in view space that goes back to the ground, then through @p next.
Row RowFromView(const Matrix& view, const Matrix& next, uint32_t i) {
    // The view turns and moves: what brings a place back is its other side.
    const auto along = [&](uint32_t axis) { return At(view, 0, axis) * At(next, 0, i) + At(view, 1, axis) * At(next, 1, i) + At(view, 2, axis) * At(next, 2, i); };
    const Row row = { along(0), along(1), along(2), 0.0f };
    return { row.x, row.y, row.z, At(next, MATRIX_MOVE_ROW, i) - At(view, MATRIX_MOVE_ROW, 0) * row.x - At(view, MATRIX_MOVE_ROW, 1) * row.y - At(view, MATRIX_MOVE_ROW, 2) * row.z };
}

/// Row @p i of the block for a place that goes through @p first, then @p second.
Row BlockRowThrough(const Matrix& first, const Matrix& second, uint32_t i) {
    const auto number = [&](uint32_t row) { return At(first, row, 0) * At(second, 0, i) + At(first, row, 1) * At(second, 1, i) + At(first, row, 2) * At(second, 2, i); };
    return { number(0), number(1), number(2), number(MATRIX_MOVE_ROW) + At(second, MATRIX_MOVE_ROW, i) };
}

/// A place of the world as number @p axis of a place in view space, 0 at a repeat of the layers of the ground.
Row WorldRow(const Frame& frame, uint32_t axis, float origin) {
    const Matrix& view = frame.groundToView;
    double move = std::fmod(static_cast<double>(origin), 1.0 / static_cast<double>(GROUND_REPEATS));

    // The view turns and moves: what brings a place back is its other side.
    for (uint32_t i = 0; i < 3; i++) {
        move -= static_cast<double>(At(view, MATRIX_MOVE_ROW, i)) * static_cast<double>(At(view, axis, i));
    }

    return { At(view, axis, 0), At(view, axis, 1), At(view, axis, 2), static_cast<float>(move) };
}

uint32_t AlphaMode(BuildingBlend blend) {
    switch (blend) {
        case BuildingBlend::Opaque:
            return ALPHA_ONE;
        case BuildingBlend::CutOut:
            return ALPHA_TESTED;
        case BuildingBlend::Blended:
            return ALPHA_OF_TEXTURE;
        case BuildingBlend::Added:
            break;
    }

    return ALPHA_ADDED;
}

uint32_t MaterialSampler(const BuildingFrame& frame, const BuildingMaterial& material) {
    if (material.clampU) {
        return material.clampV ? frame.clampBothSampler : frame.clampUSampler;
    }

    return material.clampV ? frame.clampVSampler : frame.frame.layerSampler;
}

} // namespace

BuildingChoice ChooseBuildingPrograms(const BuildingKind& kind, ProgramPair& programs) {
    programs = {};

    if (kind.shader == SHADER_WATER_WINDOW || kind.shader == SHADER_SUBMARINE_WINDOW) {
        return BuildingChoice::Window;
    }

    if (kind.shader == SHADER_PARALLAX) {
        return BuildingChoice::Parallax;
    }

    if (!FindShader(kind.shader)) {
        return BuildingChoice::Shader;
    }

    const bool blended = IsBlended(kind.blend);

    if (kind.motion) {
        return BuildingChoice::Motion;
    }

    if (kind.prepass) {
        if (blended) {
            return BuildingChoice::BlendedPrepass;
        }

        if (kind.blend == BuildingBlend::CutOut) {
            if (IsUncutInPrepass(FindDrawn(kind.shader, kind.quality).shader->number)) {
                return BuildingChoice::CutOutPrepass;
            }

            programs.vertex = { COLOUR_CONTAINER, VERTEX_PREPASS + VERTEX_PLACES, Stage::Vertex };
            programs.pixel = { COLOUR_CONTAINER, PIXEL_ALWAYS + PIXEL_PREPASS, Stage::Pixel };
        } else {
            programs.vertex = { PREPASS_CONTAINER, PREPASS_VERTEX_PLACES, Stage::Vertex };
            programs.pixel = { PREPASS_CONTAINER, PREPASS_PIXEL_PLAIN, Stage::Pixel };
        }

        return BuildingChoice::Chosen;
    }

    const BuildingQuality& quality = kind.quality;
    uint32_t entry = PIXEL_ALWAYS;

    if (!blended && kind.ways.lights == BuildingLightSource::Screen) {
        entry += quality.shadows || quality.occlusion ? PIXEL_SHADOW_MASK : 0;
    } else if (!blended || quality.lightCells) {
        // The programs that read the maps of the sun are the ones that read the cells.
        const bool maps = kind.ways.shadowMaps && quality.shadows;
        entry += quality.localLights || maps ? PIXEL_LIGHT_CELLS : 0;
        entry += maps ? PIXEL_SHADOW_MAPS : 0;
    }

    entry += kind.unfogged || !quality.fogs ? PIXEL_NO_FOGS : 0;
    entry += quality.fullLight ? 0 : PIXEL_SIMPLE_LIGHT;

    programs.vertex = { COLOUR_CONTAINER, VERTEX_PLACES, Stage::Vertex };
    programs.pixel = { COLOUR_CONTAINER, entry, Stage::Pixel };
    return BuildingChoice::Chosen;
}

uint32_t BuildingPictureCount(uint32_t shader) {
    const Shader* const found = FindShader(shader);
    return found ? found->pictures : 0;
}

uint32_t BuildingVertexNeeds(uint32_t shader) {
    const Shader* const found = FindShader(shader);
    return found ? found->vertexNeeds : 0;
}

uint32_t BuildingGroupFog(const BuildingFrame& frame, uint32_t i) {
    return std::min(FrameFogs(frame) + std::min(i, MAX_FOGS), MAX_FOGS - 1);
}

bool FillBuildingScene(const BuildingFrame& frame, std::span<std::byte> to) {
    SceneBlock block = MakeSceneBlock(frame.frame);
    const uint32_t first = FrameFogs(frame);
    const uint32_t all = AllFogs(frame);

    for (uint32_t i = first; i < all; i++) {
        const Fog& fog = frame.groupFogs[i - first];
        block.fogs[i] = MakeFogRecord(fog, std::max(fog.weight, 0.0f), frame.frame);
    }

    if (all < MAX_FOGS) {
        block.fogs[all] = MakeFogRecord(Fog(), 1.0f, frame.frame);
    }

    if (all > first) {
        // The switch of a frame without fogs would hide those of the groups as well.
        block.gridAndSwitch.y = 0.0f;
    }

    block.gridAndSwitch.x = frame.fogGridFar;
    // The programs multiply the baked light by this, and all but those of shaders 21 and 23 by a number of the light block
    // too: the strength is here and that one is 1.
    block.lightMode.z = frame.bakedLight;
    return Give(block, to);
}

bool FillBuildingExtraLight(const BuildingFrame&, std::span<std::byte> to) {
    return Give(ExtraLightBlock(), to);
}

bool BuildingLightIsOwn(const BuildingLight& light, const BuildingMaterial& material) {
    const Vector3 own = OwnLight(light, material);
    return light.ownOutside || own.x != 0.0f || own.y != 0.0f || own.z != 0.0f;
}

bool FillBuildingLight(const BuildingFrame& frame, const BuildingLight& light, const BuildingMaterial& material, std::span<std::byte> to) {
    LightBlock block = MakeLightBlock(frame.frame);

    if (light.ownOutside) {
        block.skyAmbient = block.horizonAmbient = block.groundAmbient = WithW(light.outsideAmbient, 0.0f);
        block.sunColour = WithW(light.outsideSunColour, 0.0f);
    }

    const Vector3 own = OwnLight(light, material);

    for (Row* const ambient : { &block.skyAmbient, &block.horizonAmbient, &block.groundAmbient }) {
        ambient->x += own.x;
        ambient->y += own.y;
        ambient->z += own.z;
    }

    block.edgesAndHighlight.w = 1.0f;
    return Give(block, to);
}

bool FillBuildingProjection(const BuildingFrame& frame, std::span<std::byte> to) {
    return Give(MakeProjectionBlock(frame.frame), to);
}

bool FillBuildingScreen(const BuildingFrame& frame, std::span<std::byte> to) {
    ScreenBlock block;

    block.screen = ScreenScale(frame.frame);
    return Give(block, to);
}

bool FillBuildingCells(const BuildingCells& cells, bool lights, std::span<std::byte> to) {
    CellsBlock block;

    // Off, the programs read no other number of the block. The two distances divide and go through a logarithm.
    if (lights && cells.nearest > 0.0f && cells.farthest > cells.nearest) {
        block.depth = { cells.nearest, 0.0f, cells.farthest / cells.nearest, 0.0f };
        block.counts = { cells.across, cells.down, cells.slices, 0 };
        block.on.x = 1;
    }

    return Give(block, to);
}

bool FillBuildingLamp(const BuildingFrame& frame, const BuildingLamp& lamp, std::span<std::byte> to) {
    const Matrix& view = frame.frame.groundToView;
    const auto turned = [&](const Vector3& v, uint32_t i) { return v.x * At(view, 0, i) + v.y * At(view, 1, i) + v.z * At(view, 2, i); };
    const auto toView = [&](uint32_t i) { return turned(lamp.place, i) + At(view, MATRIX_MOVE_ROW, i); };
    const float fall = std::max(lamp.end - lamp.start, SHORTEST_FALL);
    LampRecord record;

    record.place = { toView(0), toView(1), toView(2), 0.0f };
    record.direction = { 0.0f, 0.0f, 1.0f, 0.0f };
    record.farColour = WithW(lamp.colour, lamp.start + fall);
    record.nearColour = WithW(lamp.colour, lamp.start);
    record.fall = { lamp.start, 0.0f, 1.0f / fall, 1.0f };
    record.kind.x = LAMP_ALL_SIDES;

    if (lamp.cone) {
        // The programs take what is behind the lamp for a cosine of 0: under it, the back would be lit.
        const float outer = std::max(std::cos(lamp.outerAngle), 0.0f);
        const float inner = std::max(std::cos(lamp.innerAngle), outer + SHORTEST_COSINE_FALL);
        record.direction = { turned(lamp.direction, 0), turned(lamp.direction, 1), turned(lamp.direction, 2), 0.0f };
        record.fall.w = lamp.edgePower;
        record.cone = { inner, outer, 1.0f / (inner - outer), 0.0f };
        record.kind.x = LAMP_CONE;
    }

    return Give(record, to);
}

bool FillBuildingShadows(const BuildingFrame& frame, const BuildingShadows& shadows, std::span<std::byte> to) {
    ShadowsBlock block = {};
    const uint32_t count = std::min(shadows.count, BUILDING_MAX_SHADOW_MAPS);

    for (uint32_t i = 0; i < count; i++) {
        ShadowMapRows& map = block.maps[i];

        for (uint32_t row = 0; row < MATRIX_SIDE; row++) {
            map.toMap[row] = RowFromView(frame.frame.groundToView, shadows.maps[i].toMap, row);
        }

        map.part = { 0.0f, 0.0f, 1.0f, 1.0f };
        map.farthestAndSize = { shadows.maps[i].farthest, shadows.size, 0.0f, 0.0f };
    }

    const float texel = 1.0f / shadows.size;
    block.points[0] = { -texel, -texel, texel, -texel };
    block.points[1] = { -texel, texel, texel, texel };
    block.count.x = std::max(count, 1u);
    block.strength = 1.0f;
    block.mapsOn = count ? 1 : 0;
    return Give(block, to);
}

bool FillBuildingPlaces(const BuildingFrame& frame, std::span<const BuildingPlacement> placements, const BuildingMaterial& material, std::span<std::byte> to) {
    if (placements.empty() || placements.size() > BUILDING_MAX_PLACEMENTS || to.size() < BuildingPlacesBytes(placements.size())) {
        return false;
    }

    PlacesStart start;
    start.firstSet[0] = { 1.0f, 0.0f, 0.0f, material.shift[0].x };
    start.firstSet[1] = { 0.0f, 1.0f, 0.0f, material.shift[0].y };

    if (material.shader == SHADER_TWO_LAYERS_TERRAIN) {
        start.secondSet[0] = WorldRow(frame.frame, 0, frame.frame.origin.x);
        start.secondSet[1] = WorldRow(frame.frame, 1, frame.frame.origin.y);
    } else {
        start.secondSet[0] = { 1.0f, 0.0f, 0.0f, material.shift[1].x };
        start.secondSet[1] = { 0.0f, 1.0f, 0.0f, material.shift[1].y };
    }

    Give(start, to);

    for (size_t i = 0; i < placements.size(); i++) {
        PlaceRows rows;

        for (uint32_t row = 0; row < 3; row++) {
            rows.toView[row] = BlockRowThrough(placements[i].toGround, frame.frame.groundToView, row);
            rows.previousToView[row] = BlockRowThrough(placements[i].previousToGround, frame.frame.previousGroundToView, row);
        }

        rows.fade = { 0.0f, 1.0f, placements[i].bakedOutside, 0.0f };
        Give(rows, to.subspan(BuildingPlacesBytes(i)));
    }

    return true;
}

bool FillBuildingSurface(const BuildingFrame& frame, const BuildingLight& light, const BuildingMaterial& material, const BuildingQuality& quality, std::span<std::byte> to) {
    SurfaceBlock block;
    std::array<uint32_t, MIXED_FOGS> fogs = light.fogs;
    uint32_t count = std::min(light.fogCount, MIXED_FOGS);
    const float share = material.unfogged || !quality.fogs ? 0.0f : light.fogShare;
    const uint32_t all = AllFogs(frame);
    uint32_t last = all - 1;

    // Never a count of 0, which draws black.
    if (share <= 0.0f && all < MAX_FOGS) {
        // An older fog knows no share: the one that draws nothing takes the place of all.
        fogs[0] = last = all;
        count = 1;
    } else if (count == 0) {
        fogs = { 0, 1, 2, 3 };
        count = std::max(MixedFogs(frame.frame), 1u);
    }

    // Whole numbers held as floats: the programs turn them into integers themselves.
    const auto fog = [&](uint32_t i) { return i < count ? static_cast<float>(std::min(fogs[i], last)) : 0.0f; };
    block.firstFog = { fog(0), 0.0f, fog(0), 0.0f };
    block.otherFogs = { fog(1), fog(2), fog(3), static_cast<float>(count) };
    block.fogShare = { 1.0f, 1.0f, share, 0.0f };
    // What is added to the screen must not bring the colour of the fog a second time.
    block.fogUse.x = material.blend == BuildingBlend::Added ? FOG_DARKENS : FOG_MIXES;
    block.grid.w = IsBlended(material.blend) && !material.unfogged && quality.fogGrid ? SWITCH_ON : 0.0f;

    block.fade.y = 1.0f;
    block.alpha.x = 1.0f;
    block.colour = { 1.0f, 1.0f, 0.0f, 0.0f };
    const Vector3 own = OwnLight(light, material);
    block.skyAmbient = WithW(Sum(light.skyAmbient, own), 0.0f);
    block.groundAmbient = WithW(Sum(light.groundAmbient, own), 0.0f);
    block.horizonAmbient = WithW(Sum(light.horizonAmbient, own), 0.0f);
    block.sunColour = WithW(light.sunColour, 0.0f);
    block.modes = { AlphaMode(material.blend), material.unlit ? LIGHT_NONE : LIGHT_WITH_BAKED, 0, 1 };
    return Give(block, to);
}

bool FillBuildingMaterial(const BuildingMaterial& material, const BuildingQuality& quality, std::span<std::byte> to) {
    MaterialBlock block;

    block.shader.x = FindDrawn(material.shader, quality).shader->number;
    block.tint = WithW(material.tint, 0.0f);
    return Give(block, to);
}

bool FillBuildingCoordinates(const BuildingMaterial& material, const BuildingQuality& quality, std::span<std::byte> to) {
    const Shader& shader = *FindDrawn(material.shader, quality).shader;
    CoordinatesBlock block;

    block.shader.x = shader.number;
    block.sources = { static_cast<uint32_t>(shader.coordinates[0]), static_cast<uint32_t>(shader.coordinates[1]), static_cast<uint32_t>(shader.coordinates[2]), 0 };
    return Give(block, to);
}

bool FillBuildingPixelRecord(const BuildingFrame& frame, const BuildingMaterial& material, const BuildingQuality& quality, const BuildingPixelBlocks& blocks, std::span<std::byte> to) {
    // A register these programs do not read still names a slot that holds a picture.
    Record record = MakeUnreadRecord(blocks.unread, frame.black, frame.frame.clampSampler);

    record.blocks[PIXEL_SURFACE_REGISTER] = blocks.surface;
    record.blocks[PIXEL_MATERIAL_REGISTER] = blocks.material;
    record.blocks[PIXEL_CELLS_REGISTER] = blocks.cells;
    record.blocks[PIXEL_SCENE_REGISTER] = blocks.scene;
    record.blocks[PIXEL_SCREEN_REGISTER] = blocks.screen;
    record.blocks[PIXEL_EXTRA_LIGHT_REGISTER] = blocks.extraLight;
    record.blocks[PIXEL_LIGHT_REGISTER] = blocks.light;
    record.blocks[PIXEL_SHADOWS_REGISTER] = blocks.shadows;

    const Drawn drawn = FindDrawn(material.shader, quality);

    for (uint32_t i = 0; i < drawn.shader->pictures; i++) {
        const Role role = i < drawn.shader->roles.size() ? drawn.shader->roles[i] : Role::Layer;
        const uint32_t given = material.pictures[drawn.firstPicture + i];
        const bool mirror = role == Role::Mirror || role == Role::MirrorFactor;
        const bool glowOff = role == Role::Glow && !quality.layers;
        const bool flat = given == BUILDING_NO_PICTURE || (mirror && !quality.reflections) || glowOff;
        const uint32_t neutral = role == Role::Layer || role == Role::MirrorFactor ? frame.grey : frame.black;
        record.images[MATERIAL_IMAGES[i]] = flat ? neutral : given;
    }

    // What is on the screen behind a blended batch is not what lights it.
    const bool screenLights = quality.localLights && !IsBlended(material.blend);
    record.images[LIGHT0_IMAGE] = screenLights ? frame.frame.light0 : frame.black;
    record.images[LIGHT1_IMAGE] = screenLights ? frame.frame.light1 : frame.black;
    record.images[LIGHT_VOLUME_IMAGE] = frame.blackVolume;
    record.images[SHADOW_MASK_IMAGE] = frame.frame.shadowMask;
    record.images[FOG_GRID_IMAGE] = frame.frame.fogGrid;
    record.images[SHADOW_MAPS_IMAGE] = frame.shadowMaps;
    record.samplers[SHADOW_MAPS_SAMPLER] = frame.shadowSampler;

    std::fill_n(std::begin(record.samplers), MATERIAL_SAMPLERS, MaterialSampler(frame, material));
    return Give(record, to);
}

bool FillBuildingVertexRecord(const BuildingFrame& frame, const BuildingVertexBlocks& blocks, std::span<std::byte> to) {
    // The vertex programs of the buildings read no picture; the slots are valid ones all the same.
    Record record = MakeUnreadRecord(blocks.unread, frame.black, frame.frame.clampSampler);

    record.blocks[VERTEX_PLACES_REGISTER] = blocks.places;
    record.blocks[VERTEX_COORDINATES_REGISTER] = blocks.coordinates;
    record.blocks[VERTEX_PROJECTION_REGISTER] = blocks.projection;
    return Give(record, to);
}

} // namespace ModernPrograms
