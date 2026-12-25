#include "engine/graphics/device/modern-programs/Model.h"

#include <algorithm>
#include "engine/graphics/device/modern-programs/SceneBlocks.h"

namespace ModernPrograms {

namespace {

// ---------------------------------------------------------------------------------------------------------------
// The shaders of the files
// ---------------------------------------------------------------------------------------------------------------

/// Which pictures the pixel program lays by the surroundings: numbers of SurfaceBlock::alpha.y.
enum class ModelMirror : uint8_t {
    None = 0,
    First = 1,
    Second = 2,
    Both = 3,
};

/// The files of the vertex programs.
enum VertexFile : uint8_t {
    VERTEX_T1,
    VERTEX_ENV,
    VERTEX_T2,
    VERTEX_T1_T1,
    VERTEX_T1_T2,
    VERTEX_T1_ENV,
    VERTEX_ENV_T1,
    VERTEX_ENV_ENV,
    VERTEX_T1_ENV_T1,
    VERTEX_T1_ENV_T2,
    VERTEX_T1_T2_T1,
    VERTEX_T1_T2_T3,
    VERTEX_COLOUR_T1_T2_T3,
    VERTEX_EDGE_T1,
    VERTEX_EDGE_ENV,
    VERTEX_EDGE_T1_T2,
};

struct VertexProgram {
    std::string_view container;
    /// How many sets of coordinates it names, the first ones.
    uint8_t sets;
    ModelMirror mirror;
    /// The one that gives the first picture its coordinates and no other.
    VertexFile firstOnly;
    bool colour;
    /// The first picture that each of the two transforms moves; NOT_MOVED for none.
    uint8_t moved[2];
};

constexpr uint8_t NOT_MOVED = MODEL_NOT_MOVED;

constexpr VertexProgram VERTEX_PROGRAMS[] = {
    { "diffuse_t1", 1, ModelMirror::None, VERTEX_T1, false, { 0, NOT_MOVED } },
    { "diffuse_env", 1, ModelMirror::First, VERTEX_ENV, false, { NOT_MOVED, NOT_MOVED } },
    { "diffuse_t2", 2, ModelMirror::None, VERTEX_T2, false, { NOT_MOVED, 0 } },
    { "diffuse_t1_t1", 1, ModelMirror::None, VERTEX_T1, false, { 0, NOT_MOVED } },
    { "diffuse_t1_t2", 2, ModelMirror::None, VERTEX_T1, false, { 0, 1 } },
    { "diffuse_t1_env", 2, ModelMirror::Second, VERTEX_T1, false, { 0, NOT_MOVED } },
    { "diffuse_env_t1", 1, ModelMirror::First, VERTEX_ENV, false, { 1, NOT_MOVED } },
    { "diffuse_env_env", 0, ModelMirror::Both, VERTEX_ENV, false, { NOT_MOVED, NOT_MOVED } },
    { "diffuse_t1_env_t1", 1, ModelMirror::Second, VERTEX_T1, false, { 0, NOT_MOVED } },
    { "diffuse_t1_env_t2", 2, ModelMirror::Second, VERTEX_T1, false, { 0, 2 } },
    { "diffuse_t1_t2_t1", 2, ModelMirror::None, VERTEX_T1, false, { 0, 1 } },
    { "diffuse_t1_t2_t3", 3, ModelMirror::None, VERTEX_T1, false, { 0, 1 } },
    { "color_t1_t2_t3", 3, ModelMirror::None, VERTEX_T1, true, { NOT_MOVED, 0 } },
    { "diffuse_edgefade_t1", 1, ModelMirror::None, VERTEX_EDGE_T1, false, { 0, NOT_MOVED } },
    { "diffuse_edgefade_env", 0, ModelMirror::First, VERTEX_EDGE_ENV, false, { NOT_MOVED, NOT_MOVED } },
    { "diffuse_edgefade_t1_t2", 2, ModelMirror::None, VERTEX_EDGE_T1, false, { 0, 1 } },
};

/// What a texture does, which says what stands for it when it is missing or switched off.
enum class Role : uint8_t {
    Layer,
    /// Added, or mixed in by its alpha: black without an alpha shows nothing.
    Over,
    /// Twice its value multiplies the layer under it.
    Twice,
    Factor,
};

/// Where the alpha of the picture comes from.
enum class AlphaOf : uint8_t {
    /// 1, or the first texture alone: the first layer alone has the same.
    One,
    First,
    /// Of others too, by a sum in which black counts for nothing, or by a product.
    Sum,
    Product,
    /// The first texture does not stand for the picture.
    Whole,
};

struct Combiner {
    std::string_view container;
    uint8_t pictures;
    std::array<Role, MODEL_MAX_PICTURES> roles;
    AlphaOf alpha;
};

constexpr std::string_view OPAQUE_CONTAINER = "combiners_opaque";
constexpr std::string_view MOD_CONTAINER = "combiners_mod";
constexpr std::string_view TWO_CONTAINER = "Combiners_Uber_2_2";
constexpr std::string_view TWO_ALPHA_CONTAINER = "Combiners_Uber_2_2_No_Mod_Fog_Alpha";
constexpr std::string_view THREE_CONTAINER = "Combiners_Uber_3_3";

constexpr uint32_t NUMBER_OPAQUE = 0;
constexpr uint32_t NUMBER_MOD = 1;
constexpr uint32_t NUMBER_DUAL_CROSSFADE = 26;
constexpr uint32_t NUMBER_MASKED_CROSSFADE = 28;
constexpr uint32_t NUMBER_DEPTH = 33;
constexpr uint32_t NUMBER_CONSTANT = 35;
constexpr uint32_t NUMBER_TWO_DEPTH = 36;

/// By pixel number.
constexpr Combiner COMBINERS[] = {
    { OPAQUE_CONTAINER, 1, {}, AlphaOf::One },
    { MOD_CONTAINER, 1, {}, AlphaOf::First },
    { TWO_CONTAINER, 2, { Role::Layer, Role::Factor }, AlphaOf::Product },
    { TWO_CONTAINER, 2, { Role::Layer, Role::Twice }, AlphaOf::Product },
    { TWO_CONTAINER, 2, { Role::Layer, Role::Twice }, AlphaOf::One },
    { TWO_CONTAINER, 2, { Role::Layer, Role::Factor }, AlphaOf::One },
    { TWO_ALPHA_CONTAINER, 2, { Role::Layer, Role::Factor }, AlphaOf::Product },
    { TWO_ALPHA_CONTAINER, 2, { Role::Layer, Role::Twice }, AlphaOf::Product },
    { TWO_CONTAINER, 2, { Role::Layer, Role::Over }, AlphaOf::Sum },
    { TWO_CONTAINER, 2, { Role::Layer, Role::Twice }, AlphaOf::First },
    { TWO_CONTAINER, 2, { Role::Layer, Role::Over }, AlphaOf::First },
    { TWO_CONTAINER, 2, { Role::Layer, Role::Factor }, AlphaOf::First },
    { TWO_ALPHA_CONTAINER, 2, { Role::Layer, Role::Twice }, AlphaOf::One },
    { TWO_CONTAINER, 2, { Role::Layer, Role::Over }, AlphaOf::One },
    { TWO_CONTAINER, 2, { Role::Layer, Role::Over }, AlphaOf::One },
    { THREE_CONTAINER, 3, { Role::Layer, Role::Twice, Role::Over }, AlphaOf::One },
    { TWO_CONTAINER, 2, { Role::Layer, Role::Over }, AlphaOf::First },
    { TWO_CONTAINER, 2, { Role::Layer, Role::Over }, AlphaOf::Sum },
    { TWO_CONTAINER, 2, { Role::Layer, Role::Over }, AlphaOf::One },
    { THREE_CONTAINER, 3, { Role::Layer, Role::Twice, Role::Over }, AlphaOf::One },
    { TWO_CONTAINER, 2, { Role::Layer, Role::Over }, AlphaOf::One },
    { TWO_CONTAINER, 2, { Role::Layer, Role::Over }, AlphaOf::Sum },
    { TWO_CONTAINER, 2, { Role::Layer, Role::Factor }, AlphaOf::One },
    { TWO_CONTAINER, 2, { Role::Layer, Role::Over }, AlphaOf::First },
    { TWO_CONTAINER, 2, { Role::Layer, Role::Over }, AlphaOf::One },
    { THREE_CONTAINER, 3, { Role::Layer, Role::Twice, Role::Over }, AlphaOf::One },
    { "combiners_mod_dual_crossfade", 3, {}, AlphaOf::Whole },
    { THREE_CONTAINER, 3, { Role::Layer, Role::Twice, Role::Over }, AlphaOf::One },
    { "combiners_mod_masked_dual_crossfade", 4, { Role::Layer, Role::Layer, Role::Layer, Role::Factor }, AlphaOf::Whole },
    { TWO_CONTAINER, 2, { Role::Layer, Role::Over }, AlphaOf::One },
    { "guild", 3, { Role::Layer, Role::Over, Role::Over }, AlphaOf::Whole },
    { "guild_noborder", 2, { Role::Layer, Role::Over }, AlphaOf::Whole },
    { "guild_opaque", 3, { Role::Layer, Role::Over, Role::Over }, AlphaOf::Whole },
    { "combiners_mod_depth", 1, {}, AlphaOf::Whole },
    { "illum", 2, { Role::Layer, Role::Over }, AlphaOf::Whole },
    { THREE_CONTAINER, 3, { Role::Layer, Role::Factor, Role::Factor }, AlphaOf::Whole },
    { "combiners_mod_mod_depth", 2, { Role::Layer, Role::Factor }, AlphaOf::Whole },
};

/// One past the last pixel number: a refused shader.
constexpr uint32_t NUMBER_NONE = static_cast<uint32_t>(std::size(COMBINERS));

struct Effect {
    uint8_t number;
    VertexFile vertex;
};

/// The rest of a shader's number names one of these when SHADER_BY_NUMBER is set.
constexpr Effect EFFECTS[] = {
    { 12, VERTEX_T1_ENV },
    { 13, VERTEX_T1_ENV },
    { 14, VERTEX_T1_ENV },
    { 15, VERTEX_T1_ENV_T1 },
    { 16, VERTEX_T1_ENV },
    { 13, VERTEX_T1_T1 },
    { 16, VERTEX_T1_T1 },
    { 17, VERTEX_T1_ENV },
    { 18, VERTEX_T1_ENV },
    { 19, VERTEX_T1_ENV_T1 },
    { 20, VERTEX_T1_T1 },
    { 21, VERTEX_T1_ENV },
    { 22, VERTEX_T1_ENV },
    { 23, VERTEX_T1_ENV },
    { 23, VERTEX_T1_T1 },
    { 20, VERTEX_T1_T2 },
    { 24, VERTEX_T1_ENV },
    { 25, VERTEX_T1_ENV_T1 },
    { NUMBER_DUAL_CROSSFADE, VERTEX_T1 },
    { NUMBER_DEPTH, VERTEX_EDGE_T1 },
    { 27, VERTEX_T1_ENV_T2 },
    { 6, VERTEX_EDGE_T1_T2 },
    { NUMBER_MASKED_CROSSFADE, VERTEX_T1_T2 },
    { 29, VERTEX_T1_T1 },
    { 25, VERTEX_T1_ENV_T2 },
    { NUMBER_DEPTH, VERTEX_EDGE_ENV },
    { 30, VERTEX_T1_T2_T1 },
    { 31, VERTEX_T1_T2 },
    { 32, VERTEX_T1_T2_T1 },
    { 34, VERTEX_T1_T1 },
    { NUMBER_CONSTANT, VERTEX_T1_T2_T3 },
    { NUMBER_CONSTANT, VERTEX_COLOUR_T1_T2_T3 },
    { NUMBER_OPAQUE, VERTEX_T1 },
    { 7, VERTEX_EDGE_T1_T2 },
    { NUMBER_MOD, VERTEX_EDGE_T1 },
    { NUMBER_TWO_DEPTH, VERTEX_EDGE_T1_T2 },
};

/// The number of a shader without SHADER_BY_NUMBER: how the first texture is combined, then how the second is.
constexpr uint32_t SHADER_BY_NUMBER = 0x8000;
constexpr uint32_t SHADER_SECOND_SET = 0x4000;
constexpr uint32_t SHADER_FIRST_MIRRORED = 0x80;
constexpr uint32_t SHADER_SECOND_MIRRORED = 0x8;
constexpr uint32_t SHADER_FIRST_SHIFT = 4;
constexpr uint32_t SHADER_OPERATION = 0x7;

enum Operation : uint32_t {
    OPERATION_OPAQUE = 0,
    OPERATION_MOD = 1,
    OPERATION_DECAL = 2,
    OPERATION_ADD = 3,
    OPERATION_MOD2X = 4,
    OPERATION_FADE = 5,
    OPERATION_MOD2X_KEEP = 6,
    OPERATION_ADD_KEEP = 7,
};

/// Of the shaders by number, how many a stock file has: the first draws nothing, the others are the first ones of EFFECTS.
constexpr uint32_t STOCK_EFFECTS = 4;

/// By the operation of the second texture, after an opaque first one and after one that has an alpha.
constexpr uint8_t AFTER_OPAQUE[] = { 5, 2, 2, 13, 3, 2, 4, 13 };
constexpr uint8_t AFTER_MOD[] = { 11, 6, 6, 8, 7, 6, 9, 10 };

/// The number a newer file would have for a shader of a stock one.
ModelChoice FromStock(uint32_t shader, uint32_t textures, ModelBlend blend, uint32_t& newer) {
    if (shader & SHADER_BY_NUMBER) {
        const uint32_t number = shader & ~SHADER_BY_NUMBER;
        newer = SHADER_BY_NUMBER | (number - 1);
        return number == 0 ? ModelChoice::Merged : number < STOCK_EFFECTS ? ModelChoice::Chosen : ModelChoice::Shader;
    }

    const uint32_t first = shader >> SHADER_FIRST_SHIFT & SHADER_OPERATION;
    const uint32_t second = shader & SHADER_OPERATION;
    const uint32_t mirrored = shader & (SHADER_FIRST_MIRRORED | SHADER_SECOND_MIRRORED);
    const auto combine = [&](uint32_t a, uint32_t b, uint32_t set) { newer = a << SHADER_FIRST_SHIFT | b | mirrored | set; };

    if (textures == 1) {
        if (first >= OPERATION_DECAL && first <= OPERATION_FADE) {
            return ModelChoice::StockCombiner;
        }

        combine(first == OPERATION_OPAQUE ? OPERATION_OPAQUE : OPERATION_MOD, 0, shader & SHADER_SECOND_SET);
        return ModelChoice::Chosen;
    }

    // Two textures without a mirror have the first set and the second, whatever the file lists.
    const uint32_t set = mirrored ? 0 : SHADER_SECOND_SET;

    if (first == OPERATION_OPAQUE || first == OPERATION_MOD) {
        const bool added = second == OPERATION_ADD || second == OPERATION_ADD_KEEP;

        if (first == OPERATION_OPAQUE && added) {
            // The newer shader for it adds the second texture times its alpha. The one after a first texture with an alpha
            // adds it whole, and its alpha says nothing on an opaque batch.
            combine(OPERATION_MOD, second, set);
            return blend == ModelBlend::Opaque ? ModelChoice::Chosen : ModelChoice::StockCombiner;
        }

        combine(first, second, set);
        return ModelChoice::Chosen;
    }

    if ((first == OPERATION_ADD && second == OPERATION_MOD) || (first == OPERATION_MOD2X && second == OPERATION_MOD2X)) {
        return ModelChoice::StockCombiner;
    }

    if (first == OPERATION_MOD2X && second == OPERATION_MOD) {
        // Twice the first times the second is twice the product.
        combine(OPERATION_MOD, OPERATION_MOD2X, set);
        return ModelChoice::Chosen;
    }

    // The client draws every other pair as a plain product, and drops the mirrors with the rest of the number.
    newer = OPERATION_MOD << SHADER_FIRST_SHIFT | OPERATION_MOD | SHADER_SECOND_SET;
    return ModelChoice::Chosen;
}

/// The two programs of a batch, before the quality.
struct Files {
    uint32_t number = NUMBER_NONE;
    VertexFile vertex = VERTEX_T1;
};

ModelChoice FindFiles(uint32_t shader, uint32_t textures, ModelBlend blend, ModelNumbering numbering, Files& files) {
    if (textures == 0) {
        return ModelChoice::Textures;
    }

    if (blend > ModelBlend::AddedOver) {
        return ModelChoice::Blend;
    }

    if (numbering == ModelNumbering::Stock) {
        const ModelChoice choice = FromStock(shader, textures, blend, shader);

        if (choice != ModelChoice::Chosen) {
            return choice;
        }
    }

    if (shader & SHADER_BY_NUMBER) {
        const uint32_t number = shader & ~SHADER_BY_NUMBER;

        if (number >= std::size(EFFECTS)) {
            return ModelChoice::Shader;
        }

        files = { EFFECTS[number].number, EFFECTS[number].vertex };
        return ModelChoice::Chosen;
    }

    const bool opaque = (shader >> SHADER_FIRST_SHIFT & SHADER_OPERATION) == OPERATION_OPAQUE;
    const bool firstMirrored = shader & SHADER_FIRST_MIRRORED;
    const bool secondMirrored = shader & SHADER_SECOND_MIRRORED;
    const bool secondSet = shader & SHADER_SECOND_SET;

    if (textures == 1) {
        files = { opaque ? NUMBER_OPAQUE : NUMBER_MOD, firstMirrored ? VERTEX_ENV : secondSet ? VERTEX_T2 : VERTEX_T1 };
        return ModelChoice::Chosen;
    }

    files.number = (opaque ? AFTER_OPAQUE : AFTER_MOD)[shader & SHADER_OPERATION];

    if (firstMirrored) {
        files.vertex = secondMirrored ? VERTEX_ENV_ENV : VERTEX_ENV_T1;
    } else {
        files.vertex = secondMirrored ? VERTEX_T1_ENV : secondSet ? VERTEX_T1_T2 : VERTEX_T1_T1;
    }

    return ModelChoice::Chosen;
}

/// Whether the first layer alone has the alpha of all of them, where the alpha says something.
bool FirstLayerStands(uint32_t number, ModelBlend blend) {
    const AlphaOf alpha = COMBINERS[number].alpha;
    return alpha != AlphaOf::Whole && (blend == ModelBlend::Opaque || alpha == AlphaOf::One || alpha == AlphaOf::First);
}

/// The two whose files have no program for the light of each copy: they take that of the frame's block.
bool HasOneLight(uint32_t number) {
    return number == NUMBER_DEPTH || number == NUMBER_TWO_DEPTH;
}

/// The two programs once the quality is counted in.
Files Lessen(const Files& files, ModelBlend blend, const ModelQuality& quality) {
    const bool secondIsMirror = VERTEX_PROGRAMS[files.vertex].mirror == ModelMirror::Second;
    const bool noMore = !quality.layers || (!quality.reflections && secondIsMirror && COMBINERS[files.number].pictures == 2);

    if (COMBINERS[files.number].pictures == 1 || !noMore || !FirstLayerStands(files.number, blend)) {
        return files;
    }

    const bool one = blend == ModelBlend::Opaque || COMBINERS[files.number].alpha == AlphaOf::One;
    return { one ? NUMBER_OPAQUE : NUMBER_MOD, VERTEX_PROGRAMS[files.vertex].firstOnly };
}

/// What is drawn for a material; NUMBER_NONE for a refused one.
Files FindDrawn(const ModelMaterial& material, const ModelQuality& quality) {
    Files files;

    if (FindFiles(material.shader, material.textureCount, material.blend, material.numbering, files) != ModelChoice::Chosen) {
        return {};
    }

    return Lessen(files, material.blend, quality);
}

// ---------------------------------------------------------------------------------------------------------------
// The choice of programs
// ---------------------------------------------------------------------------------------------------------------

/// An entry of a pixel file is a sum of these.
constexpr uint32_t PIXEL_ALWAYS = 768;
constexpr uint32_t PIXEL_COPIES = 1;
constexpr uint32_t PIXEL_LIGHT_CELLS = 4;
constexpr uint32_t PIXEL_SHADOW_MASK = 8;
constexpr uint32_t PIXEL_SOFT_EDGE = 48;
constexpr uint32_t PIXEL_NO_FOGS = 96;
constexpr uint32_t PIXEL_GLOW = 192;
constexpr uint32_t PIXEL_SIMPLE_LIGHT = 1536;

/// The same number: with PIXEL_LIGHT_CELLS the shadow comes from the maps of the sun.
constexpr uint32_t PIXEL_SHADOW_MAPS = PIXEL_SHADOW_MASK;

/// The same for a vertex file.
constexpr uint32_t VERTEX_COPIES = 1;
constexpr uint32_t VERTEX_ONE_BONE = 8;
constexpr uint32_t VERTEX_FOUR_BONES = 16;
constexpr uint32_t VERTEX_IN_VIEW = 144;

/// The entry of a pixel file that writes depth and normals in place of the colours, and cuts as they do.
constexpr uint32_t PIXEL_PREPASS = 16;

/// The file of the pass that writes depth and normals for what is not cut out, the same name for both stages, and its
/// entries: the vertices reach their place as in the files of the colours, from the same block.
constexpr std::string_view PREPASS_CONTAINER = "prepassmodel2";
constexpr uint32_t PREPASS_PIXEL_PLAIN = 0;
constexpr uint32_t PREPASS_VERTEX_COPIES = 4;
constexpr uint32_t PREPASS_VERTEX_ONE_BONE = 8;
constexpr uint32_t PREPASS_VERTEX_FOUR_BONES = 16;
constexpr uint32_t PREPASS_VERTEX_IN_VIEW = 72;

bool IsBlended(ModelBlend blend) {
    return blend >= ModelBlend::Blended;
}

/// Whether the passes over the screen know the batch: their mask, their lights and their fog are those of what wrote its depth.
bool IsOnScreen(ModelBlend blend, bool writesDepth) {
    return !IsBlended(blend) && writesDepth;
}

uint32_t VertexEntry(ModelVertices vertices) {
    switch (vertices) {
        case ModelVertices::Still:
            return VERTEX_COPIES;
        case ModelVertices::OneBone:
            return VERTEX_COPIES + VERTEX_ONE_BONE;
        case ModelVertices::FourBones:
            return VERTEX_COPIES + VERTEX_FOUR_BONES;
        case ModelVertices::InView:
            break;
    }

    return VERTEX_COPIES + VERTEX_IN_VIEW;
}

Files FindDrawn(const ModelKind& kind) {
    Files files;

    if (FindFiles(kind.shader, kind.textureCount, kind.blend, kind.numbering, files) != ModelChoice::Chosen) {
        return {};
    }

    return Lessen(files, kind.blend, kind.quality);
}

// ---------------------------------------------------------------------------------------------------------------
// The blocks, row by row
// ---------------------------------------------------------------------------------------------------------------

/// What comes after the SurfaceBlock for each copy: the first rows of a LightBlock.
struct CopyLight {
    Row rows[8];
};

static_assert(sizeof(SurfaceBlock) == MODEL_SURFACE_START_BYTES);
static_assert(sizeof(CopyLight) == MODEL_COPY_LIGHT_BYTES);
static_assert(offsetof(LightBlock, edgesAndHighlight) == sizeof(CopyLight));

/// Pixel stage, register 1.
struct MaterialBlock {
    /// x: the pixel number.
    Words number;
};

static_assert(sizeof(MaterialBlock) == MODEL_MATERIAL_BYTES);

/// Pixel stage, register 2.
struct GlowBlock {
    /// w not 0: the back of the triangles has the normal turned.
    Row dark;
    /// w 0: the light added by an added batch takes its alpha.
    Row middle;
    /// w: the brightness of the middle one.
    Row bright;
    /// w: the power.
    Row edge;
    /// A plane the glow ends on.
    Row planePlace;
    /// w not 0: the alpha takes the brightness.
    Row planeNormal;
    /// x not 0: no plane; y: the share; z not 0: the batch is lit.
    Row use;
};

static_assert(sizeof(GlowBlock) == MODEL_GLOW_BYTES);
static_assert(offsetof(GlowBlock, use) == 6 * ROW_BYTES);

/// Vertex stage, register 0: this, then for each copy its placement and its bones, a MatrixRows each.
struct PlacesStart {
    Row clipPlane;
    /// x: how much of the light is that of a room.
    Row room;
    Row unread0;
    /// Two rows a set of coordinates: x and y multiply it, w is added.
    Row firstSet[2];
    Row secondSet[2];
    /// The two are added and held between 0 and 1.
    Row colour;
    Row addedColour;
    Row unread1[3];
    /// x: the matrices of a copy.
    Words matrices;
    Row unread2[2];
};

struct MatrixRows {
    Row rows[3];
};

static_assert(sizeof(PlacesStart) == MODEL_PLACES_START_BYTES);
static_assert(sizeof(MatrixRows) == MODEL_MATRIX_BYTES);
static_assert(sizeof(MatrixRows) == sizeof(ModelBone));
static_assert(offsetof(PlacesStart, firstSet) == 3 * ROW_BYTES);
static_assert(offsetof(PlacesStart, colour) == 7 * ROW_BYTES);
static_assert(offsetof(PlacesStart, matrices) == 12 * ROW_BYTES);
static_assert(MODEL_PLACES_START_BYTES == MODEL_PLACES_HEADER_ROWS * ROW_BYTES);
static_assert(offsetof(PlacesStart, matrices) == MODEL_MATRICES_ROW * ROW_BYTES);
static_assert(sizeof(MatrixRows) == 3 * ROW_BYTES);

/// Vertex stage, register 1.
struct EdgeFadeBlock {
    Row fade;
};

static_assert(sizeof(EdgeFadeBlock) == MODEL_EDGE_FADE_BYTES);

/// The most rows a block may have for these programs, and what bounds a draw by it.
constexpr size_t BLOCK_ROWS = 4096;
static_assert(ModelSurfaceBytes(MODEL_MAX_COPIES) <= BLOCK_ROWS * ROW_BYTES && ModelSurfaceBytes(MODEL_MAX_COPIES + 1) > BLOCK_ROWS * ROW_BYTES);
static_assert(MODEL_PLACES_START_BYTES + MODEL_MAX_MATRICES * MODEL_MATRIX_BYTES <= BLOCK_ROWS * ROW_BYTES);
static_assert(MODEL_PLACES_START_BYTES + (MODEL_MAX_MATRICES + 1) * MODEL_MATRIX_BYTES > BLOCK_ROWS * ROW_BYTES);

/// The registers of the blocks, those of SceneBlocks.h and FrameBlocks.h aside.
constexpr uint32_t PIXEL_MATERIAL_REGISTER = 1;
constexpr uint32_t PIXEL_GLOW_REGISTER = 2;
constexpr uint32_t VERTEX_PLACES_REGISTER = 0;
static_assert(VERTEX_PLACES_REGISTER == MODEL_PLACES_REGISTER);
constexpr uint32_t VERTEX_EDGE_FADE_REGISTER = 1;

/// The textures of a batch have the first registers, for the pictures and for the samplers.
constexpr uint32_t VIEW_DEPTH_IMAGE = 10;
constexpr uint32_t VIEW_DEPTH_SAMPLER = 10;

// ---------------------------------------------------------------------------------------------------------------
// The filling
// ---------------------------------------------------------------------------------------------------------------

/// What changes nothing where a batch multiplies the picture, and where it multiplies it twice.
constexpr float NEUTRAL_FACTOR = 1.0f;
constexpr float NEUTRAL_TWICE = 0.5f;
/// How near to dark and to bright the middle colour of a glow may be.
constexpr float NEAREST_BRIGHTNESS = 1.0e-3f;
/// Of an edge fade, of a depth fade and of the edge of a glow: 0 to the power 0 is no number.
constexpr float SMALLEST_POWER = 1.0e-6f;
/// A dome of mist, which fades where it turns its edge to the eye.
constexpr uint16_t MIST_SHADER = 0x8021;
/// The places of the fogs of these colours in the scene block. They are there when the others leave room, and one that
/// draws nothing.
constexpr uint32_t WHITE_FOG = MAX_FOGS - 1;
constexpr uint32_t GREY_FOG = MAX_FOGS - 2;

bool HasColourFogs(const SceneFrame& frame) {
    return AllFogs(frame) < GREY_FOG;
}

FogRecord MakeColourFog(float value, const Frame& frame) {
    const Vector3 colour = { value, value, value };
    Fog fog;
    fog.nearColour = fog.farColour = fog.lowNearColour = fog.lowFarColour = fog.sunColour = colour;
    return MakeFogRecord(fog, 1.0f, frame);
}

LightBlock MakeCopyLight(const SceneFrame& frame, const ModelPlacement& copy) {
    LightBlock block = MakeLightBlock(frame.frame.groundToView, copy.light ? *copy.light : frame.frame.light);

    for (Row* const ambient : { &block.skyAmbient, &block.horizonAmbient, &block.groundAmbient }) {
        ambient->x += copy.highlight.x;
        ambient->y += copy.highlight.y;
        ambient->z += copy.highlight.z;
    }

    return block;
}

uint32_t AlphaMode(ModelBlend blend) {
    switch (blend) {
        case ModelBlend::Opaque:
            return ALPHA_ONE;
        case ModelBlend::CutOut:
            return ALPHA_TESTED;
        case ModelBlend::AddedWhole:
        case ModelBlend::Added:
            // The colour takes what the edge fade leaves of the alpha.
            return ALPHA_ADDED;
        case ModelBlend::Blended:
        case ModelBlend::Multiplied:
        case ModelBlend::MultipliedTwice:
        case ModelBlend::AddedOver:
            break;
    }

    return ALPHA_OF_TEXTURE;
}

/// How the fogs act on a batch, by its blend: SurfaceBlock::fogUse.
void UseFogs(ModelBlend blend, bool listed, SurfaceBlock& block) {
    const bool white = blend == ModelBlend::Multiplied;

    switch (blend) {
        case ModelBlend::AddedWhole:
        case ModelBlend::Added:
            // What is added to the screen must not bring the colour of the fog a second time.
            block.fogUse.x = FOG_DARKENS;
            return;
        case ModelBlend::AddedOver:
            block.fogUse.x = FOG_TIMES_ALPHA;
            return;
        case ModelBlend::Multiplied:
        case ModelBlend::MultipliedTwice:
            break;
        default:
            block.fogUse.x = FOG_MIXES;
            return;
    }

    if (!listed) {
        block.fogUse.x = white ? GRID_TO_WHITE : GRID_TO_GREY;
        return;
    }

    // One number says how both kinds of fog act, and the list has no way to white: it mixes in the colours of a fog that is
    // white, and the grid, which would add its light then, is left out.
    block.fogUse.x = FOG_MIXES;
    block.firstFog.z = static_cast<float>(white ? WHITE_FOG : GREY_FOG);
    block.grid.w = 0.0f;
}

/// What stands for a texture that is not there, by what it does in the picture: the one that changes nothing, or that shows least.
uint32_t FlatPicture(const SceneFrame& frame, Role role, AlphaOf alpha, ModelBlend blend) {
    switch (role) {
        case Role::Over:
            return frame.black;
        case Role::Factor:
            return frame.white;
        case Role::Twice:
            return alpha == AlphaOf::Product ? frame.greyTwice : frame.grey;
        case Role::Layer:
            break;
    }

    // The batch itself then: by its blend, nothing where that can be, and grey where it hides what is behind it.
    switch (blend) {
        case ModelBlend::Added:
        case ModelBlend::AddedWhole:
        case ModelBlend::AddedOver:
            return frame.black;
        case ModelBlend::Multiplied:
            return frame.white;
        default:
            return frame.grey;
    }
}

/// Row @p i of the placement of a copy.
Row PlacementRow(const SceneFrame& frame, const ModelPlacement& copy, uint32_t i) {
    return copy.bonesToView ? BlockRow(Matrix(), i) : BlockRowThrough(copy.toGround, frame.frame.groundToView, i);
}

uint32_t PrepassVertexEntry(ModelVertices vertices) {
    switch (vertices) {
        case ModelVertices::Still:
            return PREPASS_VERTEX_COPIES;
        case ModelVertices::OneBone:
            return PREPASS_VERTEX_COPIES + PREPASS_VERTEX_ONE_BONE;
        case ModelVertices::FourBones:
            return PREPASS_VERTEX_COPIES + PREPASS_VERTEX_FOUR_BONES;
        case ModelVertices::InView:
            break;
    }

    return PREPASS_VERTEX_COPIES + PREPASS_VERTEX_IN_VIEW;
}

} // namespace

ModelKind MakeModelKind(const ModelMaterial& material, ModelVertices vertices, const ModelQuality& quality, const SceneWays& ways) {
    ModelKind kind;

    kind.shader = material.shader;
    kind.numbering = material.numbering;
    kind.textureCount = material.textureCount;
    kind.blend = material.blend;
    kind.unfogged = material.unfogged;
    kind.softEdge = material.softEdge;
    kind.writesDepth = material.writesDepth;
    kind.vertices = vertices;
    kind.quality = quality;
    kind.ways = ways;
    return kind;
}

ModelChoice ChooseModelPrograms(const ModelKind& kind, ProgramPair& programs) {
    programs = {};

    Files files;
    const ModelChoice choice = FindFiles(kind.shader, kind.textureCount, kind.blend, kind.numbering, files);

    if (choice != ModelChoice::Chosen) {
        return choice;
    }

    if (kind.motion) {
        return ModelChoice::Motion;
    }

    if (kind.prepass) {
        if (!IsOnScreen(kind.blend, kind.writesDepth)) {
            return ModelChoice::UnwrittenPrepass;
        }

        if (kind.blend == ModelBlend::CutOut) {
            // The program that cuts is in the pixel file of the colours, and takes what their vertex program gives.
            files = Lessen(files, kind.blend, kind.quality);
            programs.vertex = { VERTEX_PROGRAMS[files.vertex].container, VertexEntry(kind.vertices), Stage::Vertex };
            programs.pixel = { COMBINERS[files.number].container, PIXEL_ALWAYS + PIXEL_PREPASS, Stage::Pixel };
        } else {
            programs.vertex = { PREPASS_CONTAINER, PrepassVertexEntry(kind.vertices), Stage::Vertex };
            programs.pixel = { PREPASS_CONTAINER, PREPASS_PIXEL_PLAIN, Stage::Pixel };
        }

        return ModelChoice::Chosen;
    }

    files = Lessen(files, kind.blend, kind.quality);

    const ModelQuality& quality = kind.quality;
    const bool blended = IsBlended(kind.blend);
    const bool onScreen = IsOnScreen(kind.blend, kind.writesDepth);
    uint32_t entry = PIXEL_ALWAYS + (HasOneLight(files.number) ? 0 : PIXEL_COPIES);

    if (onScreen && kind.ways.lights == LightSource::Screen) {
        entry += quality.shadows || quality.occlusion ? PIXEL_SHADOW_MASK : 0;
    } else if (onScreen || quality.lightCells) {
        // The programs that read the maps of the sun are the ones that read the cells.
        const bool maps = kind.ways.shadowMaps && quality.shadows;
        entry += quality.localLights || maps ? PIXEL_LIGHT_CELLS : 0;
        entry += maps ? PIXEL_SHADOW_MAPS : 0;
    }

    entry += blended && kind.softEdge && quality.softEdges ? PIXEL_SOFT_EDGE : 0;
    entry += kind.unfogged || !quality.fogs ? PIXEL_NO_FOGS : 0;
    // The files of one light have no program that reads a glow.
    entry += kind.glow && !HasOneLight(files.number) ? PIXEL_GLOW : 0;
    entry += quality.fullLight ? 0 : PIXEL_SIMPLE_LIGHT;

    programs.vertex = { VERTEX_PROGRAMS[files.vertex].container, VertexEntry(kind.vertices), Stage::Vertex };
    programs.pixel = { COMBINERS[files.number].container, entry, Stage::Pixel };
    return ModelChoice::Chosen;
}

uint32_t ModelPixelNumber(const ModelKind& kind) {
    Files files;
    return FindFiles(kind.shader, kind.textureCount, kind.blend, kind.numbering, files) == ModelChoice::Chosen ? files.number : NUMBER_NONE;
}

uint32_t ModelPictureCount(const ModelKind& kind) {
    const Files files = FindDrawn(kind);
    return files.number == NUMBER_NONE ? 0 : COMBINERS[files.number].pictures;
}

bool ModelLightIsOfDraw(const ModelKind& kind) {
    return HasOneLight(ModelPixelNumber(kind));
}

std::array<uint32_t, 2> ModelMovedPictures(const ModelKind& kind) {
    const Files files = FindDrawn(kind);

    if (files.number == NUMBER_NONE) {
        return { MODEL_NOT_MOVED, MODEL_NOT_MOVED };
    }

    // The mask of this one, its fourth picture, is laid as the second of others is: the three it leads through lie alike.
    const VertexProgram& program = VERTEX_PROGRAMS[files.vertex];
    std::array<uint32_t, 2> moved = { program.moved[0], files.number == NUMBER_MASKED_CROSSFADE ? 3u : program.moved[1] };

    for (uint32_t& picture : moved) {
        // The programs may read more textures than the batch names.
        picture = picture < kind.textureCount ? picture : MODEL_NOT_MOVED;
    }

    return moved;
}

uint32_t ListModelVertexInputs(const ModelKind& kind, std::array<ModelVertexData, MODEL_MAX_VERTEX_INPUTS>& inputs) {
    const Files files = FindDrawn(kind);
    uint32_t count = 0;

    if (files.number == NUMBER_NONE) {
        return 0;
    }

    if (kind.motion || (kind.prepass && !IsOnScreen(kind.blend, kind.writesDepth))) {
        return 0;
    }

    const VertexProgram& program = VERTEX_PROGRAMS[files.vertex];
    inputs[count++] = ModelVertexData::Place;

    if (kind.vertices == ModelVertices::OneBone || kind.vertices == ModelVertices::FourBones) {
        inputs[count++] = ModelVertexData::Weights;
        inputs[count++] = ModelVertexData::Bones;
    }

    if (kind.prepass && kind.blend != ModelBlend::CutOut) {
        // The pair of the prepass's own, whatever the shader.
        inputs[count++] = ModelVertexData::Normal;
        inputs[count++] = ModelVertexData::Coordinates1;
        return count;
    }

    inputs[count++] = program.colour ? ModelVertexData::Colour : ModelVertexData::Normal;

    for (const ModelVertexData set : { ModelVertexData::Coordinates1, ModelVertexData::Coordinates2, ModelVertexData::Coordinates3 }) {
        if (static_cast<uint32_t>(set) - static_cast<uint32_t>(ModelVertexData::Coordinates1) < program.sets) {
            inputs[count++] = set;
        }
    }

    return count;
}

bool FillModelScene(const SceneFrame& frame, std::span<std::byte> to) {
    SceneBlock block = MakeSceneBlock(frame);

    if (HasColourFogs(frame)) {
        block.fogs[WHITE_FOG] = MakeColourFog(NEUTRAL_FACTOR, frame.frame);
        block.fogs[GREY_FOG] = MakeColourFog(NEUTRAL_TWICE, frame.frame);
    }

    return Give(block, to);
}

bool FillModelLight(const SceneFrame& frame, const ModelPlacement& copy, std::span<std::byte> to) {
    return Give(MakeCopyLight(frame, copy), to);
}

bool FillModelSurface(const SceneFrame& frame, const ModelMaterial& material, const ModelState& state, const ModelQuality& quality, std::span<const ModelPlacement> copies, std::span<std::byte> to) {
    if (copies.empty() || copies.size() > MODEL_MAX_COPIES || to.size() < ModelSurfaceBytes(copies.size())) {
        return false;
    }

    const Files files = FindDrawn(material, quality);
    const bool multiplies = material.blend == ModelBlend::Multiplied || material.blend == ModelBlend::MultipliedTwice;
    float share = material.unfogged || !quality.fogs ? 0.0f : state.fogShare;

    // Without a place for the white and the grey fog the list does nothing to what multiplies.
    if (multiplies && !HasColourFogs(frame)) {
        share = 0.0f;
    }

    SurfaceBlock block;
    TakeFogs(frame, state.fogs, state.fogCount, share, block);

    if (material.softEdge) {
        block.fogShare.x = material.depthFade.rate;
        block.fogShare.y = std::max(material.depthFade.power, SMALLEST_POWER);
    }

    block.grid.w = !IsOnScreen(material.blend, material.writesDepth) && quality.fogGrid ? SWITCH_ON : 0.0f;
    // The fogs of the groups act on a state that names them, and on no other.
    const bool hasFogs = !frame.frame.fogs.empty() || (state.fogCount != 0 && !frame.groupFogs.empty());
    UseFogs(material.blend, share > 0.0f && hasFogs, block);

    block.fade.y = state.drawnShare;
    block.dither.x = state.drawnShare < 1.0f ? 1 : 0;
    block.alpha.x = 1.0f;
    block.alpha.y = files.number == NUMBER_NONE ? 0.0f : static_cast<float>(VERTEX_PROGRAMS[files.vertex].mirror);
    // The rows are one for all shaders, and which of the two a shader reads is its own. A fourth number above 0 would switch a
    // change of colours on, from pictures no file has; with the constant colour these are black, which changes none.
    const Row shares = { state.weights[0], state.weights[1], state.weights[2], 0.0f };
    block.shares = files.number == NUMBER_CONSTANT ? WithW(material.constantColour, material.constantAlpha) : shares;
    block.otherShares = shares;

    for (size_t i = 0; i < material.tabard.size(); i++) {
        block.tabard[i] = WithW(material.tabard[i], 0.0f);
    }

    block.colour = { 1.0f, 1.0f, 0.0f, 0.0f };
    block.modes = { AlphaMode(material.blend), material.unlit ? LIGHT_NONE : LIGHT_PLAIN, 0, 0 };
    Give(block, to);

    CopyLight ofFrame;
    const LightBlock light = MakeCopyLight(frame, ModelPlacement());
    std::memcpy(&ofFrame, &light, sizeof(ofFrame));

    for (size_t i = 0; i < copies.size(); i++) {
        const ModelPlacement& copy = copies[i];
        const std::span<std::byte> at = to.subspan(ModelSurfaceBytes(i));

        if (!copy.light && copy.highlight.x == 0.0f && copy.highlight.y == 0.0f && copy.highlight.z == 0.0f) {
            Give(ofFrame, at);
            continue;
        }

        CopyLight ofCopy;
        const LightBlock own = MakeCopyLight(frame, copy);
        std::memcpy(&ofCopy, &own, sizeof(ofCopy));
        Give(ofCopy, at);
    }

    return true;
}

namespace {

/// What the block of the places starts with, for copies of so many matrices each.
PlacesStart MakePlacesStart(const ModelState& state, size_t matrices) {
    PlacesStart start;
    start.room.x = state.inRoom ? 1.0f : 0.0f;

    for (uint32_t set = 0; set < state.transforms.size(); set++) {
        const ModelTextureTransform& transform = state.transforms[set];
        Row* const rows = set == 0 ? start.firstSet : start.secondSet;
        rows[0] = { transform.rowU.x, transform.rowU.y, 0.0f, transform.move.x };
        rows[1] = { transform.rowV.x, transform.rowV.y, 0.0f, transform.move.y };
    }

    start.colour = WithW(state.colour, state.alpha);
    start.matrices.x = static_cast<uint32_t>(matrices);
    return start;
}

MatrixRows MakePlacement(const SceneFrame& frame, const ModelPlacement& copy) {
    MatrixRows placement;

    for (uint32_t row = 0; row < 3; row++) {
        placement.rows[row] = PlacementRow(frame, copy, row);
    }

    return placement;
}

} // namespace

bool FillModelPlacesWithoutBones(const SceneFrame& frame, const ModelState& state, std::span<const ModelPlacement> copies, uint32_t bonesOfCopy, std::span<std::byte> to) {
    if (copies.empty() || copies.size() > MODEL_MAX_COPIES || bonesOfCopy > MODEL_MAX_MATRICES) {
        return false;
    }

    const size_t matrices = ModelCopyMatrices(bonesOfCopy);

    if (matrices * copies.size() > MODEL_MAX_MATRICES || to.size() < ModelPlacesBytes(copies.size(), bonesOfCopy)) {
        return false;
    }

    Give(MakePlacesStart(state, matrices), to);

    for (size_t i = 0; i < copies.size(); i++) {
        Give(MakePlacement(frame, copies[i]), to.subspan(ModelPlacesBytes(i, bonesOfCopy)));

        if (bonesOfCopy == 0) {
            Give(ModelBone(), to.subspan(ModelBonesAt(i, bonesOfCopy)));
        }
    }

    return true;
}

bool FillModelPlaces(const SceneFrame& frame, const ModelState& state, std::span<const ModelPlacement> copies, uint32_t bonesOfCopy, std::span<const ModelBone> bones, std::span<std::byte> to) {
    if (bones.size() != copies.size() * bonesOfCopy || !FillModelPlacesWithoutBones(frame, state, copies, bonesOfCopy, to)) {
        return false;
    }

    for (size_t i = 0; bonesOfCopy != 0 && i < copies.size(); i++) {
        std::memcpy(to.data() + ModelBonesAt(i, bonesOfCopy), bones.data() + i * bonesOfCopy, bonesOfCopy * sizeof(ModelBone));
    }

    return true;
}

bool FillModelPlacesApart(const SceneFrame& frame, const ModelState& state, std::span<const ModelPlacement> copies, std::span<std::byte> to) {
    if (copies.empty() || copies.size() > MODEL_MAX_COPIES || to.size() < ModelPlacesApartBytes(copies.size())) {
        return false;
    }

    // One matrix a copy: its placement.
    Give(MakePlacesStart(state, 1), to);

    for (size_t i = 0; i < copies.size(); i++) {
        Give(MakePlacement(frame, copies[i]), to.subspan(ModelPlacesApartBytes(i)));
    }

    return true;
}

bool FillModelFirstBones(std::span<const uint32_t> firstBones, std::span<std::byte> to) {
    if (firstBones.empty() || firstBones.size() > MODEL_MAX_COPIES || to.size() < ModelFirstBonesBytes(firstBones.size())) {
        return false;
    }

    std::memcpy(to.data(), firstBones.data(), ModelFirstBonesBytes(firstBones.size()));
    return true;
}

bool FillModelMaterial(const ModelMaterial& material, const ModelQuality& quality, std::span<std::byte> to) {
    MaterialBlock block;

    block.number.x = FindDrawn(material, quality).number;
    return Give(block, to);
}

ModelEdgeFade DefaultEdgeFade(uint16_t shader) {
    return shader == MIST_SHADER ? ModelEdgeFade{ 0.72f, 0.385f, 1.22f } : ModelEdgeFade{};
}

bool FillModelEdgeFade(const ModelMaterial& material, std::span<std::byte> to) {
    const ModelEdgeFade fade = material.edgeFade.value_or(DefaultEdgeFade(material.shader));
    EdgeFadeBlock block;

    // The program guards what divides itself, not the power.
    block.fade = { fade.whole, fade.none, std::max(fade.power, SMALLEST_POWER), 0.0f };
    return Give(block, to);
}

bool FillModelGlow(const ModelGlow& glow, std::span<std::byte> to) {
    GlowBlock block;

    block.dark = WithW(glow.dark, 0.0f);
    block.middle = WithW(glow.middle, 0.0f);
    // The brightness of the middle divides, on both sides of it.
    block.bright = WithW(glow.bright, std::clamp(glow.middleAt, NEAREST_BRIGHTNESS, 1.0f - NEAREST_BRIGHTNESS));
    block.edge = WithW(glow.edge, std::max(glow.edgePower, SMALLEST_POWER));
    block.planeNormal.w = glow.alphaByBrightness ? SWITCH_ON : 0.0f;
    block.use = { SWITCH_ON, glow.share, SWITCH_ON, 0.0f };
    return Give(block, to);
}

bool FillModelPixelRecord(const SceneFrame& frame, const ModelMaterial& material, const ModelQuality& quality, const ModelPixelBlocks& blocks, std::span<std::byte> to) {
    // A register these programs do not read still names a slot that holds a picture.
    Record record = MakeUnreadRecord(blocks.unread, frame.black, frame.frame.clampSampler);

    record.blocks[PIXEL_SURFACE_REGISTER] = blocks.surface;
    record.blocks[PIXEL_MATERIAL_REGISTER] = blocks.material;
    record.blocks[PIXEL_GLOW_REGISTER] = blocks.glow;
    record.blocks[PIXEL_CELLS_REGISTER] = blocks.cells;
    record.blocks[PIXEL_SCENE_REGISTER] = blocks.scene;
    record.blocks[PIXEL_SCREEN_REGISTER] = blocks.screen;
    record.blocks[PIXEL_EXTRA_LIGHT_REGISTER] = blocks.extraLight;
    record.blocks[PIXEL_LIGHT_REGISTER] = blocks.light;
    record.blocks[PIXEL_SHADOWS_REGISTER] = blocks.shadows;

    const Files files = FindDrawn(material, quality);
    const uint32_t pictures = files.number == NUMBER_NONE ? 0 : COMBINERS[files.number].pictures;

    for (uint32_t i = 0; i < pictures; i++) {
        const Combiner& combiner = COMBINERS[files.number];
        // A mirror whose alpha multiplies that of the batch would hide it if it were flat.
        const bool mirrorOff = !quality.reflections && i == 1 && VERTEX_PROGRAMS[files.vertex].mirror == ModelMirror::Second && combiner.alpha != AlphaOf::Product;
        const bool flat = i >= material.textureCount || material.pictures[i] == MODEL_NO_PICTURE || mirrorOff;
        record.images[i] = flat ? FlatPicture(frame, combiner.roles[i], combiner.alpha, material.blend) : material.pictures[i];
        record.samplers[i] = PictureSampler(frame, material.clampU[i], material.clampV[i]);
    }

    // What is on the screen behind a batch is not what lights it.
    const bool screenLights = quality.localLights && IsOnScreen(material.blend, material.writesDepth);
    record.images[LIGHT0_IMAGE] = screenLights ? frame.frame.light0 : frame.black;
    record.images[LIGHT1_IMAGE] = screenLights ? frame.frame.light1 : frame.black;
    record.images[LIGHT_VOLUME_IMAGE] = frame.blackVolume;
    record.images[SHADOW_MASK_IMAGE] = frame.frame.shadowMask;
    record.images[FOG_GRID_IMAGE] = frame.frame.fogGrid;
    record.images[SHADOW_MAPS_IMAGE] = frame.shadowMaps;
    record.samplers[SHADOW_MAPS_SAMPLER] = frame.shadowSampler;
    record.images[VIEW_DEPTH_IMAGE] = frame.viewDepth;
    record.samplers[VIEW_DEPTH_SAMPLER] = frame.nearestSampler;
    return Give(record, to);
}

bool FillModelVertexRecord(const SceneFrame& frame, const ModelVertexBlocks& blocks, std::span<std::byte> to) {
    // The vertex programs of the models read no picture; the slots are valid ones all the same.
    Record record = MakeUnreadRecord(blocks.unread, frame.black, frame.frame.clampSampler);

    record.blocks[VERTEX_PLACES_REGISTER] = blocks.places;
    record.blocks[VERTEX_EDGE_FADE_REGISTER] = blocks.edgeFade;
    record.blocks[VERTEX_PROJECTION_REGISTER] = blocks.projection;

    // The addresses of the bones apart, in the part of the record no register has.
    const uint64_t apart[] = { blocks.bones, blocks.firstBones, blocks.previousBones, blocks.previousFirstBones };
    static_assert(RECORD_BONES_BYTE == offsetof(Record, unused) && RECORD_FIRST_BONES_BYTE == RECORD_BONES_BYTE + 8);
    static_assert(RECORD_PREVIOUS_BONES_BYTE == RECORD_BONES_BYTE + 16 && RECORD_PREVIOUS_FIRST_BONES_BYTE == RECORD_BONES_BYTE + 24);
    static_assert(sizeof(apart) <= sizeof(record.unused));

    // No program reads the bones of the frame before without those of this frame.
    if (blocks.previousBones != 0 && blocks.bones == 0) {
        return false;
    }

    for (size_t pair = 0; pair < std::size(apart); pair += 2) {
        if ((apart[pair] == 0) != (apart[pair + 1] == 0) || apart[pair] % ROW_BYTES != 0 || apart[pair + 1] % MODEL_FIRST_BONE_BYTES != 0) {
            return false;
        }
    }

    std::memcpy(record.unused, apart, sizeof(apart));
    return Give(record, to);
}

} // namespace ModernPrograms
