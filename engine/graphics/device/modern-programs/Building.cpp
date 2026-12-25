#include "engine/graphics/device/modern-programs/Building.h"

#include <algorithm>
#include <cmath>
#include "engine/graphics/device/modern-programs/SceneBlocks.h"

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

/// The names of the programs of numbers 0 to 23 follow the shader types of the wowdev.wiki page "WMO" and WMOShaderMapper.js of
/// wow.export (https://github.com/Kruithne/wow.export), whose licence is in Model.cpp. How many textures and sets of
/// coordinates numbers 0 to 17 have is in that page too. What the others have, what each texture does, what stands for a shader
/// without its mirror, and all of number 24, are this library's own reading.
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

/// Pixel stage, register 2.
struct MaterialBlock {
    Row unread0[4];
    /// x: the shader.
    Words shader;
    Row tint;
    Row unread1[3];
};

static_assert(SURFACE_ROWS * ROW_BYTES == BUILDING_SURFACE_BYTES);
static_assert(sizeof(MaterialBlock) == BUILDING_MATERIAL_BYTES);
static_assert(offsetof(MaterialBlock, shader) == 4 * ROW_BYTES);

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

/// The registers of the blocks.
constexpr uint32_t PIXEL_MATERIAL_REGISTER = 2;
constexpr uint32_t VERTEX_PLACES_REGISTER = 1;
constexpr uint32_t VERTEX_COORDINATES_REGISTER = 2;

/// The registers of the pictures of a material, in the order of its textures.
constexpr uint32_t MATERIAL_IMAGES[BUILDING_MAX_PICTURES] = { 0, 1, 2, 3, 4, 17, 18, 19, 20 };

/// The samplers of a material; every other register clamps.
constexpr uint32_t MATERIAL_SAMPLERS = 5;

// ---------------------------------------------------------------------------------------------------------------
// The filling
// ---------------------------------------------------------------------------------------------------------------

/// A layer that lies on the world repeats this often in a unit: 8 times over a chunk of ground.
constexpr float GROUND_REPEATS = 0.24f;

/// What a surface adds to the ambient colours by itself.
Vector3 OwnLight(const BuildingLight& light, const BuildingMaterial& material) {
    return material.unlit ? Vector3() : Sum(light.highlight, material.glow);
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

bool FillBuildingScene(const BuildingFrame& frame, std::span<std::byte> to) {
    return Give(MakeSceneBlock(frame), to);
}

bool BuildingLightIsOwn(const BuildingLight& light, const BuildingMaterial& material) {
    const Vector3 own = OwnLight(light, material);
    return light.ownOutside || own.x != 0.0f || own.y != 0.0f || own.z != 0.0f;
}

bool FillBuildingLight(const BuildingFrame& frame, const BuildingLight& light, const BuildingMaterial& material, std::span<std::byte> to) {
    LightBlock block = MakeLightBlock(frame.frame.groundToView, frame.frame.light);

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

    TakeFogs(frame, light.fogs, light.fogCount, material.unfogged || !quality.fogs ? 0.0f : light.fogShare, block);
    // What is added to the screen must not bring the colour of the fog a second time.
    block.fogUse.x = material.blend == BuildingBlend::Added ? FOG_DARKENS : FOG_MIXES;
    block.grid.w = IsBlended(material.blend) && quality.fogGrid ? SWITCH_ON : 0.0f;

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

    std::fill_n(std::begin(record.samplers), MATERIAL_SAMPLERS, PictureSampler(frame, material.clampU, material.clampV));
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
