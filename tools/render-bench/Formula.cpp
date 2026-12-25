#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "engine/graphics/device/BuildingFormulas.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/device/GxPerf.h"
#include "engine/graphics/device/WorldRenderer.h"
#include "engine/graphics/device/gpu-resources/CGxTex.h"
#include "engine/graphics/device/world-programs/Formulas.h"
#include "engine/graphics/shader-effects/ShaderEffectManager.h"
#include "engine/graphics/shader-effects/ShadowCache.h"
#include "engine/graphics/util/Gxu.h"
#include "engine/math/C2Vector.h"
#include "engine/math/CImVector.h"
#include "engine/models/data/ModelData.h"
#include "engine/models/ModelFormulas.h"
#include "game/world/buildings/BuildingLights.h"
#include "tools/render-bench/BuildingReference.h"
#include "tools/render-bench/Clock.h"
#include "tools/render-bench/Formula.h"
#include "tools/render-bench/Image.h"

namespace {

// ---- What is drawn

constexpr uint32_t MAX_LOCAL_LIGHTS = 4;
constexpr uint32_t TEXTURE_SIZE = 128;
constexpr float PI = 3.14159265f;

/** GxVBF_PNCT. */
struct Vertex {
    C3Vector position;
    C3Vector normal;
    CImVector color;
    C2Vector texcoord;
};

static_assert(sizeof(Vertex) == 36);

/** GxVBF_PNC2T2. */
struct BuildingVertex {
    C3Vector position;
    C3Vector normal;
    CImVector colors[2];
    C2Vector texcoords[2];
};

static_assert(sizeof(BuildingVertex) == 48);

/** GxVBF_PNT2: a building that has no color. */
struct ColorlessVertex {
    C3Vector position;
    C3Vector normal;
    C2Vector texcoords[2];
};

static_assert(sizeof(ColorlessVertex) == 40);

struct Mesh {
    CGxBuf* vertices = nullptr;
    CGxBuf* indices = nullptr;
    EGxVertexBufferFormat format = GxVBF_PNCT;
    /// Beside them, of a newer building.
    CGxBuf* layers = nullptr;
    std::vector<BuildingLayersVertex> layerData;
    /// Those of the format are filled.
    std::vector<Vertex> vertexData;
    std::vector<BuildingVertex> buildingData;
    std::vector<ColorlessVertex> colorlessData;
    std::vector<ModelVertex> modelData;
    std::vector<uint16_t> indexData;
    /// What comes before the triangles.
    uint32_t firstIndex = 0;
    int32_t firstVertex = 0;

    size_t VertexCount() const { return this->vertexData.size() + this->buildingData.size() + this->colorlessData.size() + this->modelData.size(); }
    uint32_t IndexCount() const { return static_cast<uint32_t>(this->indexData.size()) - this->firstIndex; }
};

struct LocalLight {
    C3Vector position;
    C3Vector color;
    float constant;
    float linear;
    float quadratic;
};

/// Look::shader of an older building.
constexpr uint32_t OLDER_BUILDING = 0xFFFFFFFF;
constexpr uint32_t BUILDING_TEXTURES = 9;
/// Of number 23.
const CImVector TINT(90, 200, 140, 255);

/** One way to draw, which both programs know. */
struct Look {
    const char* name;
    /// GXVK_LIGHT_*.
    uint32_t rule = GXVK_LIGHT_TINTED;
    uint32_t localLights = 0;
    bool fog = false;
    bool emissive = false;
    EGxBlend blend = GxBlend_Opaque;
    bool depth = true;
    EGxCmp depthFunc = GxCmp_LEqual;
    uint32_t culling = 1;
    /// Of GxBlend_ConstantAlpha, in 8 bits as Direct3D takes it.
    uint32_t factor = 255;
    /// GxRs_PolygonOffset, which a draw of the world does not have.
    float offset = 0.0f;
    /// GXVK_SHADOW_*, 0 for none.
    uint32_t shadow = 0;
    /// Its maps are depth textures the hardware compares, else textures of distances the program compares.
    bool comparedByHardware = true;
    /// The near map gives no shadow over some height, as inside a building.
    bool cutoff = false;
    /// Ours looks for a shadow, and the light has none.
    bool looksForShadow = false;
    /// Each object has a tint, and an opacity where the game's program knows one: it is that of the models then.
    bool colored = false;
    /// The alpha a pixel needs follows the opacity.
    bool cutout = false;
    /// The number a file of the newer buildings gives. The game has programs for 0 to 6.
    uint32_t shader = OLDER_BUILDING;
    /// Those textures of the newer building its file has, a bit each.
    uint32_t textures = 0x1FF;
    /// Whether its material repeats the textures.
    bool wrapU = true;
    bool wrapV = true;
    /// The second coordinates do not leave the texture.
    bool secondWithin = false;
    /// The light is the one of the inside alone.
    bool inside = false;
    /// The textures have no detail, for the reference.
    bool smooth = false;
    /// The objects have an opacity and no tint, which the game cannot give to a building.
    bool faded = false;
    /// The shadow of the reference: all is in it.
    bool allShadowed = false;
    /// The same for the light of inside, which has a near map of its own.
    bool insideShadowed = false;
};

/** Draws of the client with ones of the world between them: how each of them looks. */
struct Mixed {
    const char* name;
    /// Of the balls that are there first.
    Look first;
    /// Of a few others just before the draw of the world, and after it of the first ones again.
    Look client;
    Look world;
    /// After the draw of the world, only the last draw of the client once more: nothing of it is set again.
    bool repeats = false;
};

struct ModelLook;

/** What both programs are given for a picture. */
struct Scene {
    Look look;
    const Mesh* mesh;
    std::vector<C44Matrix> objects;
    /// Our view and our objects are in the camera's space, as the game's program has them: the two then compute the same
    /// positions to the last bit. Else they are in the world, as the renderer will have them, and an edge may move.
    bool cameraSpace;
    /// For models, in the place of the look.
    const ModelLook* model = nullptr;
};

const Look LOOKS[] = {
    { .name = "unlit", .rule = GXVK_LIGHT_NONE },
    { .name = "unlit-fog", .rule = GXVK_LIGHT_NONE, .fog = true },
    { .name = "tinted" },
    { .name = "tinted-fog", .fog = true },
    { .name = "tinted-1-light", .localLights = 1 },
    { .name = "tinted-2-lights-fog", .localLights = 2, .fog = true },
    { .name = "tinted-3-lights", .localLights = 3 },
    { .name = "tinted-4-lights-fog", .localLights = 4, .fog = true, .emissive = true },
    { .name = "tinted-emissive", .emissive = true },
    { .name = "added", .rule = GXVK_LIGHT_ADDED },
    { .name = "added-emissive-fog", .rule = GXVK_LIGHT_ADDED, .fog = true, .emissive = true },
    { .name = "added-4-lights", .rule = GXVK_LIGHT_ADDED, .localLights = 4 },
    { .name = "alpha-key", .fog = true, .blend = GxBlend_AlphaKey },
    { .name = "alpha", .fog = true, .blend = GxBlend_Alpha, .depth = false },
    { .name = "alpha-added-light", .rule = GXVK_LIGHT_ADDED, .localLights = 2, .blend = GxBlend_Alpha, .depth = false },
    { .name = "add", .fog = true, .blend = GxBlend_Add, .depth = false },
    { .name = "shadow-none", .fog = true, .blend = GxBlend_AlphaKey, .looksForShadow = true },
    { .name = "shadow-near", .shadow = GXVK_SHADOW_NEAR },
    { .name = "shadow-near-cutoff", .fog = true, .shadow = GXVK_SHADOW_NEAR, .cutoff = true },
    { .name = "shadow-bands", .localLights = 2, .fog = true, .shadow = GXVK_SHADOW_BANDS },
    { .name = "shadow-dynamic", .emissive = true, .shadow = GXVK_SHADOW_DYNAMIC_BANDS },
    { .name = "shadow-unlit", .rule = GXVK_LIGHT_NONE, .shadow = GXVK_SHADOW_BANDS },
    { .name = "shadow-added", .rule = GXVK_LIGHT_ADDED, .fog = true, .shadow = GXVK_SHADOW_DYNAMIC_BANDS },
    { .name = "shadow-alpha-key", .fog = true, .blend = GxBlend_AlphaKey, .shadow = GXVK_SHADOW_BANDS },
    { .name = "shadow-alpha", .fog = true, .blend = GxBlend_Alpha, .depth = false, .shadow = GXVK_SHADOW_DYNAMIC_BANDS },
    { .name = "distances-near", .shadow = GXVK_SHADOW_NEAR, .comparedByHardware = false, .cutoff = true },
    { .name = "distances-bands", .fog = true, .shadow = GXVK_SHADOW_BANDS, .comparedByHardware = false },
    { .name = "distances-dynamic", .shadow = GXVK_SHADOW_DYNAMIC_BANDS, .comparedByHardware = false },
    { .name = "tint", .localLights = 2, .fog = true, .emissive = true, .colored = true },
    { .name = "tint-unlit", .rule = GXVK_LIGHT_NONE, .colored = true },
    { .name = "tint-added", .rule = GXVK_LIGHT_ADDED, .localLights = 1, .emissive = true, .colored = true },
    { .name = "tint-shadow", .fog = true, .emissive = true, .shadow = GXVK_SHADOW_BANDS, .colored = true },
    { .name = "opacity", .fog = true, .blend = GxBlend_Alpha, .depth = false, .colored = true },
    { .name = "opacity-add", .localLights = 1, .blend = GxBlend_Add, .depth = false, .colored = true },
    { .name = "opacity-mod", .fog = true, .blend = GxBlend_Mod, .depth = false, .colored = true },
    { .name = "opacity-key", .blend = GxBlend_AlphaKey, .colored = true },
    { .name = "opacity-cutout", .fog = true, .blend = GxBlend_Alpha, .colored = true, .cutout = true },
    { .name = "opacity-cutout-shadow", .blend = GxBlend_Alpha, .shadow = GXVK_SHADOW_DYNAMIC_BANDS, .colored = true, .cutout = true },
};

/// The newer buildings. Both programs have the same mesh, but for the alpha of the first color: ours has any, since it is no opacity.
const Look BUILDING_LOOKS[] = {
    { .name = "building-0", .rule = GXVK_LIGHT_ADDED, .fog = true, .emissive = true, .blend = GxBlend_Alpha, .depth = false, .shader = 0 },
    { .name = "building-0-unlit", .rule = GXVK_LIGHT_NONE, .fog = true, .shader = 0 },
    { .name = "building-4-unlit-emissive", .rule = GXVK_LIGHT_NONE, .fog = true, .emissive = true, .shader = 4 },
    { .name = "building-0-key", .rule = GXVK_LIGHT_ADDED, .localLights = 1, .blend = GxBlend_AlphaKey, .shadow = GXVK_SHADOW_BANDS, .shader = 0 },
    { .name = "building-4", .rule = GXVK_LIGHT_ADDED, .localLights = 2, .fog = true, .blend = GxBlend_Alpha, .depth = false, .shader = 4 },
    { .name = "building-4-wrap-v", .rule = GXVK_LIGHT_ADDED, .shader = 4, .wrapU = false },
    { .name = "building-4-wrap-u", .rule = GXVK_LIGHT_ADDED, .shader = 4, .wrapV = false },
    { .name = "building-3", .rule = GXVK_LIGHT_ADDED, .fog = true, .emissive = true, .shader = 3 },
    { .name = "building-3-shadow", .rule = GXVK_LIGHT_ADDED, .localLights = 4, .fog = true, .shadow = GXVK_SHADOW_NEAR, .comparedByHardware = false, .shader = 3 },
    { .name = "building-3-alpha", .rule = GXVK_LIGHT_ADDED, .blend = GxBlend_Alpha, .depth = false, .shader = 3 },
    { .name = "building-5", .rule = GXVK_LIGHT_ADDED, .localLights = 1, .fog = true, .shader = 5 },
    { .name = "building-5-shadow", .rule = GXVK_LIGHT_ADDED, .emissive = true, .shadow = GXVK_SHADOW_BANDS, .shader = 5 },
    { .name = "building-5-clamped", .rule = GXVK_LIGHT_ADDED, .fog = true, .shader = 5, .wrapU = false, .wrapV = false },
    { .name = "building-5-tint", .rule = GXVK_LIGHT_ADDED, .fog = true, .emissive = true, .colored = true, .shader = 5 },
    { .name = "building-6", .rule = GXVK_LIGHT_ADDED, .localLights = 1, .fog = true, .blend = GxBlend_Alpha, .depth = false, .shader = 6 },
    // The game repeats the second texture, where ours follows the material: the same only while its coordinates stay within it.
    { .name = "building-6-clamped", .rule = GXVK_LIGHT_ADDED, .fog = true, .shader = 6, .wrapU = false, .wrapV = false, .secondWithin = true },
    { .name = "building-6-key", .rule = GXVK_LIGHT_ADDED, .fog = true, .blend = GxBlend_AlphaKey, .shadow = GXVK_SHADOW_DYNAMIC_BANDS, .shader = 6 },
    // Not the color of what shines, which their vertices have and their pixels never read.
    { .name = "building-1", .rule = GXVK_LIGHT_ADDED, .localLights = 1, .fog = true, .emissive = true, .shader = 1 },
    { .name = "building-1-alpha", .rule = GXVK_LIGHT_ADDED, .blend = GxBlend_Alpha, .depth = false, .shader = 1 },
    { .name = "building-1-shadow", .rule = GXVK_LIGHT_ADDED, .fog = true, .shadow = GXVK_SHADOW_BANDS, .shader = 1 },
    { .name = "building-2", .rule = GXVK_LIGHT_ADDED, .localLights = 2, .fog = true, .shader = 2 },
    { .name = "building-2-key", .rule = GXVK_LIGHT_ADDED, .emissive = true, .blend = GxBlend_AlphaKey, .shader = 2 },
    { .name = "building-2-shadow", .rule = GXVK_LIGHT_ADDED, .fog = true, .shadow = GXVK_SHADOW_NEAR, .comparedByHardware = false, .shader = 2 },
    { .name = "building-13", .rule = GXVK_LIGHT_ADDED, .fog = true, .emissive = true, .shader = 13 },
    { .name = "building-13-shadow", .rule = GXVK_LIGHT_ADDED, .localLights = 3, .shadow = GXVK_SHADOW_NEAR, .cutoff = true, .shader = 13 },
};

/// What shines on the patch.
enum LAMPS : uint32_t {
    NO_LAMPS,
    TWO_POINTS,
    A_SPOT,
    /// The first in the middle of its cone, the second where it fades.
    NARROW_SPOTS,
    /// They fade nowhere.
    SHARP_SPOTS,
    LAMP_KINDS,
};

/** A surface of a newer building beside the same computed on the processor. */
struct Referenced {
    Look look;
    /// Without the two colors.
    bool colorless = false;
    LAMPS lamps = NO_LAMPS;
    /// The first color is black where there are lamps.
    bool black = false;
};

const Referenced REFERENCED[] = {
    { { .name = "reference-0", .rule = GXVK_LIGHT_ADDED, .emissive = true, .blend = GxBlend_Alpha, .shader = 0, .smooth = true } },
    { { .name = "reference-3", .rule = GXVK_LIGHT_ADDED, .fog = true, .shader = 3, .smooth = true, .allShadowed = true } },
    { { .name = "reference-4", .rule = GXVK_LIGHT_ADDED, .fog = true, .blend = GxBlend_Alpha, .shader = 4, .smooth = true, .faded = true } },
    { { .name = "reference-5", .rule = GXVK_LIGHT_ADDED, .fog = true, .blend = GxBlend_Alpha, .shader = 5, .smooth = true } },
    { { .name = "reference-6", .rule = GXVK_LIGHT_ADDED, .blend = GxBlend_Alpha, .shader = 6, .smooth = true } },
    { { .name = "reference-7", .rule = GXVK_LIGHT_ADDED, .fog = true, .emissive = true, .shader = 7, .smooth = true } },
    { { .name = "reference-7-alpha", .rule = GXVK_LIGHT_ADDED, .blend = GxBlend_Alpha, .shader = 7, .smooth = true, .faded = true } },
    { { .name = "reference-7-shadow", .rule = GXVK_LIGHT_ADDED, .fog = true, .shader = 7, .smooth = true, .allShadowed = true } },
    { { .name = "reference-7-clamped", .rule = GXVK_LIGHT_ADDED, .shader = 7, .wrapU = false, .wrapV = false, .smooth = true } },
    { { .name = "reference-6-clamped", .rule = GXVK_LIGHT_ADDED, .shader = 6, .wrapU = false, .wrapV = false, .smooth = true } },
    { { .name = "reference-5-clamped", .rule = GXVK_LIGHT_ADDED, .fog = true, .shader = 5, .wrapU = false, .wrapV = false, .smooth = true } },
    { { .name = "reference-21-clamped", .rule = GXVK_LIGHT_ADDED, .shader = 21, .wrapU = false, .smooth = true } },
    { { .name = "reference-10", .rule = GXVK_LIGHT_ADDED, .fog = true, .blend = GxBlend_Alpha, .shader = 10, .smooth = true } },
    { { .name = "reference-13", .rule = GXVK_LIGHT_ADDED, .fog = true, .blend = GxBlend_Alpha, .shader = 13, .smooth = true } },
    { { .name = "reference-16", .rule = GXVK_LIGHT_ADDED, .fog = true, .blend = GxBlend_Alpha, .shader = 16, .smooth = true } },
    { { .name = "reference-21", .rule = GXVK_LIGHT_ADDED, .fog = true, .emissive = true, .shader = 21, .smooth = true } },
    { { .name = "reference-21-alpha", .rule = GXVK_LIGHT_ADDED, .blend = GxBlend_Alpha, .shader = 21, .smooth = true } },
    { { .name = "reference-21-shadow", .rule = GXVK_LIGHT_ADDED, .fog = true, .shader = 21, .smooth = true, .allShadowed = true } },
    { { .name = "reference-between-4", .rule = GXVK_LIGHT_BETWEEN, .fog = true, .shader = 4, .smooth = true } },
    { { .name = "reference-between-7", .rule = GXVK_LIGHT_BETWEEN, .fog = true, .emissive = true, .shader = 7, .smooth = true, .allShadowed = true } },
    { { .name = "reference-between-0", .rule = GXVK_LIGHT_BETWEEN, .blend = GxBlend_Alpha, .shader = 0, .smooth = true } },
    { { .name = "reference-between-inside-shadow", .rule = GXVK_LIGHT_BETWEEN, .fog = true, .shader = 4, .smooth = true, .insideShadowed = true } },
    { { .name = "reference-between-shadows", .rule = GXVK_LIGHT_BETWEEN, .shader = 13, .smooth = true, .allShadowed = true, .insideShadowed = true } },
    { { .name = "reference-between-cutoff", .rule = GXVK_LIGHT_BETWEEN, .fog = true, .cutoff = true, .shader = 4, .smooth = true, .allShadowed = true, .insideShadowed = true } },
    // A texture is missing: the number is as 4.
    { { .name = "reference-13-lacking", .rule = GXVK_LIGHT_ADDED, .blend = GxBlend_Alpha, .shader = 13, .textures = 0x1, .smooth = true } },
    { { .name = "reference-7-lacking", .rule = GXVK_LIGHT_ADDED, .blend = GxBlend_Alpha, .shader = 7, .textures = 0x3, .smooth = true } },
    { { .name = "reference-9", .rule = GXVK_LIGHT_ADDED, .fog = true, .shader = 9, .smooth = true } },
    { { .name = "reference-9-alpha", .rule = GXVK_LIGHT_ADDED, .emissive = true, .blend = GxBlend_Alpha, .shader = 9, .smooth = true, .faded = true } },
    { { .name = "reference-9-shadow", .rule = GXVK_LIGHT_ADDED, .shader = 9, .wrapV = false, .smooth = true, .allShadowed = true } },
    { { .name = "reference-9-lacking", .rule = GXVK_LIGHT_ADDED, .blend = GxBlend_Alpha, .shader = 9, .textures = 0x1, .smooth = true } },
    { { .name = "reference-11", .rule = GXVK_LIGHT_ADDED, .shader = 11, .smooth = true } },
    { { .name = "reference-11-alpha", .rule = GXVK_LIGHT_ADDED, .fog = true, .blend = GxBlend_Alpha, .shader = 11, .wrapU = false, .wrapV = false, .smooth = true } },
    { { .name = "reference-12", .rule = GXVK_LIGHT_ADDED, .shader = 12, .smooth = true } },
    { { .name = "reference-12-alpha", .rule = GXVK_LIGHT_ADDED, .fog = true, .blend = GxBlend_Alpha, .shader = 12, .wrapU = false, .wrapV = false, .smooth = true } },
    { { .name = "reference-12-shadow", .rule = GXVK_LIGHT_ADDED, .fog = true, .shader = 12, .smooth = true, .allShadowed = true } },
    { { .name = "reference-15", .rule = GXVK_LIGHT_ADDED, .shader = 15, .smooth = true } },
    { { .name = "reference-15-alpha", .rule = GXVK_LIGHT_ADDED, .fog = true, .blend = GxBlend_Alpha, .shader = 15, .wrapU = false, .smooth = true } },
    { { .name = "reference-18", .rule = GXVK_LIGHT_ADDED, .shader = 18, .smooth = true } },
    { { .name = "reference-18-alpha", .rule = GXVK_LIGHT_ADDED, .fog = true, .blend = GxBlend_Alpha, .shader = 18, .wrapU = false, .wrapV = false, .smooth = true } },
    { { .name = "reference-19", .rule = GXVK_LIGHT_ADDED, .shader = 19, .smooth = true } },
    { { .name = "reference-19-alpha", .rule = GXVK_LIGHT_ADDED, .fog = true, .blend = GxBlend_Alpha, .shader = 19, .wrapV = false, .smooth = true } },
    { { .name = "reference-20", .rule = GXVK_LIGHT_ADDED, .shader = 20, .smooth = true } },
    { { .name = "reference-20-alpha", .rule = GXVK_LIGHT_ADDED, .fog = true, .blend = GxBlend_Alpha, .shader = 20, .smooth = true, .faded = true } },
    { { .name = "reference-20-shadow", .rule = GXVK_LIGHT_ADDED, .fog = true, .shader = 20, .smooth = true, .allShadowed = true } },
    { { .name = "reference-23", .rule = GXVK_LIGHT_ADDED, .shader = 23, .smooth = true } },
    { { .name = "reference-23-alpha", .rule = GXVK_LIGHT_ADDED, .fog = true, .blend = GxBlend_Alpha, .shader = 23, .wrapU = false, .wrapV = false, .smooth = true, .faded = true } },
    { { .name = "reference-23-shadow", .rule = GXVK_LIGHT_ADDED, .fog = true, .shader = 23, .smooth = true, .allShadowed = true } },
    // What its files leave out: what is reflected, layers, heights.
    { { .name = "reference-23-no-sphere", .rule = GXVK_LIGHT_ADDED, .shader = 23, .textures = 0x1FE, .smooth = true } },
    { { .name = "reference-23-two-layers", .rule = GXVK_LIGHT_ADDED, .shader = 23, .textures = 0x66, .smooth = true } },
    { { .name = "reference-23-a-height", .rule = GXVK_LIGHT_ADDED, .shader = 23, .textures = 0x6F, .smooth = true } },
    { { .name = "reference-23-no-height", .rule = GXVK_LIGHT_ADDED, .shader = 23, .textures = 0x6, .smooth = true } },
    { { .name = "reference-between-9", .rule = GXVK_LIGHT_BETWEEN, .fog = true, .shader = 9, .smooth = true } },
    { { .name = "reference-between-18", .rule = GXVK_LIGHT_BETWEEN, .fog = true, .shader = 18, .smooth = true, .allShadowed = true, .insideShadowed = true } },
    { { .name = "reference-between-23", .rule = GXVK_LIGHT_BETWEEN, .fog = true, .emissive = true, .shader = 23, .smooth = true } },
    { { .name = "reference-colorless-9", .rule = GXVK_LIGHT_ADDED, .fog = true, .shader = 9, .smooth = true }, true },
    { { .name = "reference-colorless-15", .rule = GXVK_LIGHT_ADDED, .shader = 15, .smooth = true }, true },
    { { .name = "reference-colorless-19", .rule = GXVK_LIGHT_ADDED, .shader = 19, .smooth = true }, true },
    { { .name = "reference-colorless-20", .rule = GXVK_LIGHT_ADDED, .fog = true, .shader = 20, .smooth = true }, true },
    { { .name = "reference-colorless-13", .rule = GXVK_LIGHT_ADDED, .fog = true, .shader = 13, .smooth = true }, true },
    { { .name = "reference-colorless-4", .rule = GXVK_LIGHT_BETWEEN, .shader = 4, .smooth = true }, true },
    // The lamps of the building: outside, inside, between the two, on black vertices and on others, with a shadow over all, beside
    // what the surface gives by itself, and an unlit surface, which has none.
    { { .name = "lamps-outside", .rule = GXVK_LIGHT_ADDED, .fog = true, .shader = 4, .smooth = true }, false, TWO_POINTS },
    { { .name = "lamps-outside-black", .rule = GXVK_LIGHT_ADDED, .shader = 0, .smooth = true }, false, TWO_POINTS, true },
    { { .name = "lamps-inside-black", .rule = GXVK_LIGHT_ADDED, .shader = 4, .inside = true, .smooth = true }, false, TWO_POINTS, true },
    { { .name = "lamps-inside", .rule = GXVK_LIGHT_ADDED, .shader = 13, .inside = true, .smooth = true }, false, TWO_POINTS },
    { { .name = "lamps-between", .rule = GXVK_LIGHT_BETWEEN, .fog = true, .shader = 4, .smooth = true }, false, TWO_POINTS },
    { { .name = "lamps-between-black", .rule = GXVK_LIGHT_BETWEEN, .shader = 9, .smooth = true }, false, TWO_POINTS, true },
    { { .name = "lamps-between-shadow", .rule = GXVK_LIGHT_BETWEEN, .shader = 13, .smooth = true, .allShadowed = true, .insideShadowed = true }, false, TWO_POINTS },
    { { .name = "lamps-glow", .rule = GXVK_LIGHT_BETWEEN, .fog = true, .emissive = true, .shader = 7, .smooth = true }, false, TWO_POINTS },
    { { .name = "lamps-unlit", .rule = GXVK_LIGHT_NONE, .shader = 4, .smooth = true }, false, TWO_POINTS },
    { { .name = "lamps-23", .rule = GXVK_LIGHT_BETWEEN, .shader = 23, .smooth = true }, false, TWO_POINTS },
    { { .name = "lamps-20", .rule = GXVK_LIGHT_ADDED, .blend = GxBlend_Alpha, .shader = 20, .smooth = true, .faded = true }, false, TWO_POINTS },
    { { .name = "lamps-spot", .rule = GXVK_LIGHT_ADDED, .shader = 4, .inside = true, .smooth = true }, false, A_SPOT },
    { { .name = "lamps-spot-black", .rule = GXVK_LIGHT_ADDED, .shader = 4, .inside = true, .smooth = true }, false, A_SPOT, true },
    { { .name = "lamps-narrow", .rule = GXVK_LIGHT_ADDED, .shader = 4, .inside = true, .smooth = true }, false, NARROW_SPOTS, true },
    { { .name = "lamps-sharp", .rule = GXVK_LIGHT_ADDED, .shader = 4, .inside = true, .smooth = true }, false, SHARP_SPOTS, true },
    { { .name = "lamps-spot-between", .rule = GXVK_LIGHT_BETWEEN, .fog = true, .shader = 13, .smooth = true }, false, A_SPOT },
};

/// The light between inside and outside, all outside then all inside, beside the light it is then.
const Look BETWEEN_LOOKS[] = {
    { .name = "between", .fog = true, .emissive = true, .shader = 0 },
    { .name = "between-lights", .localLights = 4, .shader = 13 },
    { .name = "between-shadow", .localLights = 1, .fog = true, .shadow = GXVK_SHADOW_BANDS, .shader = 5 },
    { .name = "between-tint", .colored = true, .shader = 7 },
    { .name = "between-faded", .blend = GxBlend_Alpha, .depth = false, .shader = 21, .faded = true },
};

/// In each, a state the draw of the world changed under the client would show in the draws after it.
const Mixed MIXED[] = {
    { "mixed-depth", { .fog = true }, { .rule = GXVK_LIGHT_ADDED, .fog = true }, { .rule = GXVK_LIGHT_NONE, .blend = GxBlend_ConstantAlpha, .depth = false, .culling = 0, .factor = 90 } },
    { "mixed-cull", {}, { .fog = true, .blend = GxBlend_Alpha, .depth = false }, { .localLights = 2, .culling = 2 } },
    { "mixed-factor", { .fog = true }, { .blend = GxBlend_ConstantAlpha, .depth = false, .culling = 2, .factor = 180 },
        { .rule = GXVK_LIGHT_ADDED, .fog = true, .blend = GxBlend_ConstantAlpha, .depth = false, .culling = 0, .factor = 60 } },
    { "mixed-offset", { .fog = true }, { .rule = GXVK_LIGHT_NONE, .depthFunc = GxCmp_Less, .offset = 0.0005f }, { .emissive = true, .culling = 2 } },
    { "mixed-repeat", { .rule = GXVK_LIGHT_NONE }, { .blend = GxBlend_Add, .depth = false }, { .fog = true, .blend = GxBlend_Alpha, .depth = false, .culling = 0 }, true },
};

const LocalLight LOCAL_LIGHTS[MAX_LOCAL_LIGHTS] = {
    { C3Vector(6.0f, -3.0f, 3.0f), C3Vector(1.0f, 0.6f, 0.2f), 1.0f, 0.1f, 0.02f },
    { C3Vector(9.0f, 4.0f, 1.0f), C3Vector(0.2f, 0.5f, 1.0f), 0.5f, 0.2f, 0.0f },
    { C3Vector(12.0f, 0.0f, -4.0f), C3Vector(0.3f, 0.9f, 0.3f), 0.7f, 0.0f, 0.05f },
    { C3Vector(4.0f, 1.0f, -1.0f), C3Vector(0.8f, 0.1f, 0.7f), 0.0f, 0.4f, 0.03f },
};

const C3Vector EYE(0.0f, 0.0f, 0.5f);
const C3Vector SUN_DIRECTION(0.6f, 0.48f, -0.64f);
const C3Vector SUN_COLOR(0.9f, 0.8f, 0.65f);
const C3Vector AMBIENT(0.25f, 0.3f, 0.4f);
const C3Vector AMBIENT_INSIDE(0.5f, 0.2f, 0.15f);
const C3Vector EMISSIVE(0.12f, 0.05f, 0.2f);
/// The way the maps are drawn: another one than the sun's, for a program that takes one for the other to show.
const C3Vector SHADOW_DIRECTION(0.28f, 0.72f, -0.635f);
/// Inside, the near map stops giving shadows from this height up.
constexpr float CUTOFF_HEIGHT = 0.3f;
constexpr uint32_t SHADOW_MAPS = 4;
constexpr uint32_t SHADOW_MAP_SIZE = 1024;
/// Of the depth in yards, in a map.
constexpr float SHADOW_SCALE = 0.00025f;
constexpr float SHADOW_EYE_DISTANCE = 2000.0f;

/** Where a map is, and what it takes from the depth of a surface so that it does not shade itself. */
struct MapPlace {
    C3Vector center;
    float radius;
    float bias;
};

/// Small enough for the balls to be in all of them, on their edges and past the last one. The depths taken away are the game's.
const MapPlace MAP_PLACES[SHADOW_MAPS] = {
    { C3Vector(9.0f, 0.0f, 0.0f), 8.0f, 0.1f },
    { C3Vector(6.0f, 0.0f, 0.0f), 5.0f, 0.4f },
    { C3Vector(8.0f, 0.0f, 0.0f), 8.0f, 0.8f },
    { C3Vector(8.0f, 0.0f, 0.0f), 12.0f, 1.6f },
};

/// The tints and opacities of the objects, in turns: every channel of another strength, for one read for another to show. The
/// alpha a pixel of a cutout needs falls between two whole numbers with most of the opacities.
const CImVector OBJECT_COLORS[] = { CImVector(250, 120, 60, 150), CImVector(70, 230, 160, 255), CImVector(140, 90, 255, 203), CImVector(255, 255, 255, 97) };
/// The alpha a pixel of a cutout needs, in 8 bits.
constexpr float CUTOUT_ALPHA = 224.0f;

constexpr float FOG_START = 4.0f;
constexpr float FOG_END = 30.0f;
constexpr float FOG_DENSITY = 1.3f;
const CImVector FOG_COLOR(180, 140, 90, 255);
const CImVector FOG_COLOR_INSIDE(60, 150, 210, 255);
const CImVector CLEAR_COLOR(70, 40, 30, 255);

/// A color of ours may be that far from the game's.
constexpr uint32_t LARGEST_DIFFERENCE = 1;
/// Drawn in the world's space, an edge falls on the other side of a pixel's middle here and there: such a pixel has then a color
/// the game has beside it.
constexpr double LARGEST_EDGE_SHARE = 0.00005;
/// The pixels that may have a color the game has nowhere beside them. The blended pictures have one, on the outline of a ball,
/// likely in a triangle seen almost edge-on, where a small shift changes the color a lot. A triangle that is missing gives 4 or
/// more.
constexpr uint32_t MOST_STRAYS = 1;
/// Of a model in the shadow: there what is reflected and the edge of a shadow both change fast on such a triangle.
constexpr uint32_t MOST_MODEL_STRAYS = 2;

// ---- Resources

CGxTex* s_texture;
/// The near map and the three bands: [0] of distances, [1] of depths the hardware compares.
CGxTex* s_shadowMaps[2][SHADOW_MAPS];
/// The program the game draws the simplest models with, with twice the light as for a building.
CShaderEffect* s_modelEffect;
/// What a target of depth needs beside it.
CGxTex* s_shadowColor;
Mesh s_sphere;
/// With white vertices: the program of the models knows no other.
Mesh s_whiteSphere;
Mesh s_smallSphere;
/// One triangle, larger than the picture.
Mesh s_wall;
/// The ball and the triangle of the newer buildings. A game program takes the alpha of the first color for an opacity: it has 1.
Mesh s_buildingSphere;
Mesh s_buildingSphereForGame;
Mesh s_buildingWall;
/// The two balls again, for Look::secondWithin.
Mesh s_withinSphere;
Mesh s_withinSphereForGame;
/// The ball where all the light comes from outside, then where none does.
Mesh s_betweenSpheres[2];
/// Few triangles with much between their corners, and the same without colors.
Mesh s_patch;
Mesh s_colorlessPatch;
/// The ball of the models, its bones apart, and their triangle.
Mesh s_modelSphere;
Mesh s_modelWall;
/// The patch with lamps on it, but for NO_LAMPS; [1] with a first color that is black.
Mesh s_lampPatches[LAMP_KINDS][2];
/// The small one again, behind triangles and vertices that are not to be drawn.
Mesh s_shiftedSphere;

using TextureLevel = std::vector<CImVector>;
std::vector<TextureLevel> s_levels;

/** The textures of a newer building, each unlike the others. */
struct BuildingTextures {
    std::vector<TextureLevel> levels[BUILDING_TEXTURES];
    CGxTex* textures[BUILDING_TEXTURES] = {};
};

/// [0] with some detail, [1] smooth and with one level that is looked at.
BuildingTextures s_buildingTextures[2];

/** A picture and all its smaller ones. */
std::vector<TextureLevel> MakeSmallerLevels(TextureLevel level) {
    std::vector<TextureLevel> levels;

    for (uint32_t size = TEXTURE_SIZE; ; size /= 2) {
        levels.push_back(level);

        if (size == 1) {
            return levels;
        }

        const uint32_t half = size / 2;
        TextureLevel next(half * half);

        for (uint32_t y = 0; y < half; y++) {
            for (uint32_t x = 0; x < half; x++) {
                const CImVector& a = level[2 * y * size + 2 * x];
                const CImVector& b = level[2 * y * size + 2 * x + 1];
                const CImVector& c = level[(2 * y + 1) * size + 2 * x];
                const CImVector& d = level[(2 * y + 1) * size + 2 * x + 1];
                const auto average = [](uint32_t sum) { return static_cast<uint8_t>((sum + 2) / 4); };
                next[y * half + x] = CImVector(average(a.b + b.b + c.b + d.b), average(a.g + b.g + c.g + d.g), average(a.r + b.r + c.r + d.r), average(a.a + b.a + c.a + d.a));
            }
        }

        level = std::move(next);
    }
}

/** Colors and an alpha that change at every scale, for each level and each blend to have something to show. */
void MakeTextureLevels() {
    TextureLevel level(TEXTURE_SIZE * TEXTURE_SIZE);

    for (uint32_t y = 0; y < TEXTURE_SIZE; y++) {
        for (uint32_t x = 0; x < TEXTURE_SIZE; x++) {
            const bool tile = ((x >> 4) + (y >> 4)) & 1;
            const uint32_t wave = static_cast<uint32_t>(127.5f + 127.5f * sinf(static_cast<float>(x) * 0.2f) * cosf(static_cast<float>(y) * 0.15f));
            level[y * TEXTURE_SIZE + x] = CImVector(static_cast<uint8_t>(tile ? 200 : 60), static_cast<uint8_t>(40 + x), static_cast<uint8_t>(40 + y), static_cast<uint8_t>(wave));
        }
    }

    s_levels = MakeSmallerLevels(level);
}

/** Waves of another length and direction for each channel of each texture. */
void MakeBuildingLevels() {
    for (uint32_t smooth = 0; smooth < 2; smooth++) {
        for (uint32_t texture = 0; texture < BUILDING_TEXTURES; texture++) {
            TextureLevel level(TEXTURE_SIZE * TEXTURE_SIZE);

            for (uint32_t i = 0; i < level.size(); i++) {
                const float x = 2.0f * PI * static_cast<float>(i % TEXTURE_SIZE) / TEXTURE_SIZE;
                const float y = 2.0f * PI * static_cast<float>(i / TEXTURE_SIZE) / TEXTURE_SIZE;
                // Whole waves: the texture goes on past its edge.
                const auto wave = [&](uint32_t channel) {
                    const float across = static_cast<float>(1 + (channel + texture) % 3) * (smooth ? 1.0f : 5.0f);
                    const float down = static_cast<float>(1 + (channel + 2 * texture) % 2) * (smooth ? 1.0f : 7.0f);
                    return static_cast<uint8_t>(130.0f + 110.0f * sinf(across * x + static_cast<float>(channel)) * cosf(down * y + static_cast<float>(texture)));
                };
                level[i] = CImVector(wave(0), wave(1), wave(2), wave(3));
            }

            s_buildingTextures[smooth].levels[texture] = MakeSmallerLevels(level);
        }
    }
}

void UpdateTexture(EGxTexCommand command, uint32_t width, uint32_t height, uint32_t depth, uint32_t mipLevel, void* levels, uint32_t& texelStrideInBytes, const void*& texels) {
    if (command == GxTex_Latch) {
        texelStrideInBytes = width * sizeof(CImVector);
        texels = (*static_cast<const std::vector<TextureLevel>*>(levels))[mipLevel].data();
    }
}

template<typename Item>
CGxBuf* CreateBuffer(EGxPoolTarget target, EGxPoolUsage usage, const std::vector<Item>& data) {
    const uint32_t count = static_cast<uint32_t>(data.size());
    CGxPool* pool = g_theGxDevicePtr->PoolCreate(target, usage, static_cast<int32_t>(sizeof(Item) * count), GxPoolHintBit_Unk0, "RenderBench_Formula");
    return GxBufCreate(pool, sizeof(Item), count, 0);
}

/** The first time, and once more after a lost device: what fills a buffer fills it again. */
template<typename Item>
void FillBuffer(CGxBuf* buffer, const std::vector<Item>& data) {
    if (!buffer->m_hasData || !buffer->m_valid) {
        GxBufData(buffer, data.data(), static_cast<uint32_t>(sizeof(Item) * data.size()), 0);
    }
}

/** A ball of radius 1, with a color and an alpha of its own at each vertex. */
Mesh CreateSphere(uint32_t rings, uint32_t sectors) {
    Mesh mesh;

    for (uint32_t ring = 0; ring <= rings; ring++) {
        for (uint32_t sector = 0; sector <= sectors; sector++) {
            const float down = PI * static_cast<float>(ring) / static_cast<float>(rings);
            const float around = 2.0f * PI * static_cast<float>(sector) / static_cast<float>(sectors);
            const C3Vector normal(sinf(down) * cosf(around), sinf(down) * sinf(around), cosf(down));
            const auto shade = [&](uint32_t factor, uint32_t least) { return static_cast<uint8_t>(least + (ring * factor + sector * 23) % (256 - least)); };
            mesh.vertexData.push_back({ normal, normal, CImVector(shade(31, 80), shade(47, 80), shade(13, 80), shade(19, 200)),
                C2Vector(3.0f * static_cast<float>(sector) / static_cast<float>(sectors), 1.5f * static_cast<float>(ring) / static_cast<float>(rings)) });
        }
    }

    for (uint32_t ring = 0; ring < rings; ring++) {
        for (uint32_t sector = 0; sector < sectors; sector++) {
            const uint32_t first = ring * (sectors + 1) + sector;
            const uint32_t below = first + sectors + 1;

            for (const uint32_t index : { first, below, first + 1, first + 1, below, below + 1 }) {
                mesh.indexData.push_back(static_cast<uint16_t>(index));
            }
        }
    }

    return mesh;
}

void CreateBuffers(Mesh& mesh, EGxPoolUsage usage) {
    switch (mesh.format) {
        case GxVBF_PNC2T2: mesh.vertices = CreateBuffer(GxPoolTarget_Vertex, usage, mesh.buildingData); break;
        case GxVBF_PNT2: mesh.vertices = CreateBuffer(GxPoolTarget_Vertex, usage, mesh.colorlessData); break;
        case GxVBF_PBNT2: mesh.vertices = CreateBuffer(GxPoolTarget_Vertex, usage, mesh.modelData); break;
        default: mesh.vertices = CreateBuffer(GxPoolTarget_Vertex, usage, mesh.vertexData); break;
    }

    mesh.indices = CreateBuffer(GxPoolTarget_Index, usage, mesh.indexData);

    if (!mesh.layerData.empty()) {
        mesh.layers = CreateBuffer(GxPoolTarget_Vertex, usage, mesh.layerData);
    }
}

/** Puts a large triangle in front of a mesh, a few times: to start anywhere else than after it would show it. */
Mesh Shift(const Mesh& mesh) {
    static constexpr uint32_t TRIANGLES = 4;
    Mesh shifted;
    const CImVector white(255, 255, 255, 255);
    const C3Vector normal(0.0f, 0.0f, 1.0f);

    for (uint16_t i = 0; i < TRIANGLES; i++) {
        shifted.vertexData.push_back({ C3Vector(-9.0f, -9.0f, 0.0f), normal, white, C2Vector(0.0f, 0.0f) });
        shifted.vertexData.push_back({ C3Vector(9.0f, -9.0f, 1.0f), normal, white, C2Vector(1.0f, 0.0f) });
        shifted.vertexData.push_back({ C3Vector(0.0f, 9.0f, 9.0f), normal, white, C2Vector(0.0f, 1.0f) });
        shifted.indexData.insert(shifted.indexData.end(), { 0, 1, 2 });
    }

    shifted.firstVertex = static_cast<int32_t>(shifted.vertexData.size());
    shifted.firstIndex = static_cast<uint32_t>(shifted.indexData.size());
    shifted.vertexData.insert(shifted.vertexData.end(), mesh.vertexData.begin(), mesh.vertexData.end());
    shifted.indexData.insert(shifted.indexData.end(), mesh.indexData.begin(), mesh.indexData.end());
    return shifted;
}

/** The mesh of a newer building in the place of an older one. */
Mesh MakeBuilding(const Mesh& mesh) {
    Mesh building;
    building.format = GxVBF_PNC2T2;
    building.indexData = mesh.indexData;

    for (const Vertex& vertex : mesh.vertexData) {
        const uint32_t i = static_cast<uint32_t>(building.buildingData.size());
        CImVector light = vertex.color;
        // Low enough for what is added to it to show.
        light = CImVector(light.b / 3, light.g / 3, light.r / 3, static_cast<uint8_t>(i * 37));
        // Without lamps.
        const CImVector layers(0, 0, 0, static_cast<uint8_t>(i * 53));
        building.buildingData.push_back({ vertex.position, vertex.normal, { light, layers }, { vertex.texcoord, C2Vector(0.7f * vertex.texcoord.y - 0.3f, 1.3f * vertex.texcoord.x) } });
        building.layerData.push_back({ { C2Vector(0.8f * vertex.texcoord.x, 0.9f * vertex.texcoord.y), C2Vector(1.1f * vertex.texcoord.y, 0.6f * vertex.texcoord.x) }, CImVector(60, 70, 80, 90) });
    }

    return building;
}

/**
 * The mesh of a model, its second coordinates as those of a building. Each vertex has a weight on four bones.
 *
 * @param still  they are the same one
 */
Mesh MakeModel(const Mesh& mesh, bool still) {
    Mesh model;
    model.format = GxVBF_PBNT2;
    model.indexData = mesh.indexData;

    for (const Vertex& vertex : mesh.vertexData) {
        // Smooth over the ball, and never so few that a weight left out does not show.
        const auto weight = [&](float at) { return static_cast<uint8_t>(60.0f + 25.0f * at); };
        const uint8_t weights[3] = { weight(vertex.normal.x), weight(vertex.normal.y), weight(vertex.normal.z) };
        const std::array<uint8_t, 4> bones = still ? std::array<uint8_t, 4>{} : std::array<uint8_t, 4>{ 3, 1, 0, 2 };
        model.modelData.push_back({ vertex.position, { weights[0], weights[1], weights[2], static_cast<uint8_t>(255 - weights[0] - weights[1] - weights[2]) }, { bones[0], bones[1], bones[2], bones[3] }, vertex.normal, { vertex.texcoord, C2Vector(0.7f * vertex.texcoord.y - 0.3f, 1.3f * vertex.texcoord.x) } });
    }

    return model;
}

/** The second coordinates stay so far from the edge of the texture that no reading mixes with the other side, wide as it is at a slant. */
Mesh WithSecondWithin(const Mesh& building) {
    Mesh mesh = building;

    for (BuildingVertex& vertex : mesh.buildingData) {
        const auto within = [](float at) { return 0.5f + 0.1f * sinf(at); };
        vertex.texcoords[1] = C2Vector(within(5.0f * vertex.texcoords[1].x), within(4.0f * vertex.texcoords[1].y));
    }

    return mesh;
}

Mesh WithOutside(const Mesh& building, uint8_t outside) {
    Mesh mesh = building;

    for (BuildingVertex& vertex : mesh.buildingData) {
        vertex.colors[0].a = outside;
    }

    return mesh;
}

/** A few squares that the camera sees at a slant and that nothing hides, larger on the picture than their textures are. */
Mesh MakePatch() {
    static constexpr uint32_t COLUMNS = 4;
    static constexpr uint32_t ROWS = 3;
    Mesh mesh;
    mesh.format = GxVBF_PNC2T2;

    for (uint32_t row = 0; row <= ROWS; row++) {
        for (uint32_t column = 0; column <= COLUMNS; column++) {
            const uint32_t i = static_cast<uint32_t>(mesh.buildingData.size());
            const float across = static_cast<float>(column) / COLUMNS;
            const float down = static_cast<float>(row) / ROWS;
            C3Vector normal(-1.0f, across - 0.6f + 0.3f * static_cast<float>(i % 3), 0.8f - down);
            normal.Normalize();
            const auto shade = [i](uint32_t factor, uint32_t most) { return static_cast<uint8_t>((i + 1) * factor % (most + 1)); };
            mesh.buildingData.push_back({ C3Vector(8.0f + 3.0f * across + 2.0f * down, 5.0f - 11.0f * across, 3.5f - 6.0f * down), normal,
                { CImVector(shade(31, 90), shade(47, 90), shade(13, 90), shade(83, 255)), CImVector(0, 0, 0, shade(119, 255)) },
                { C2Vector(1.2f * across - 0.1f, 1.1f * down - 0.15f), C2Vector(0.9f * down + 0.3f, 0.8f - 1.1f * across) } });
            // The three weights together give less than all of it, and more.
            mesh.layerData.push_back({ { C2Vector(0.7f * across + 0.2f * down, 1.2f * down - 0.1f), C2Vector(0.8f * down + 0.15f * across, 1.1f - 0.9f * across) },
                CImVector(shade(61, 160), shade(109, 140), shade(37, 180), shade(89, 230)) });
        }
    }

    for (uint32_t row = 0; row < ROWS; row++) {
        for (uint32_t column = 0; column < COLUMNS; column++) {
            const uint32_t first = row * (COLUMNS + 1) + column;
            const uint32_t below = first + COLUMNS + 1;

            for (const uint32_t index : { first, below, first + 1, first + 1, below, below + 1 }) {
                mesh.indexData.push_back(static_cast<uint16_t>(index));
            }
        }
    }

    return mesh;
}

/// One that a root has, then one that a group has.
const ReferenceLamp POINT_LAMPS[] = {
    { .position = C3Vector(7.5f, 2.0f, 1.5f), .color = C3Vector(1.0f, 0.6f, 0.2f), .start = 1.0f, .end = 7.0f, .strength = 1.2f },
    { .position = C3Vector(8.5f, -3.0f, -1.0f), .color = C3Vector(0.2f, 0.4f, 1.0f), .start = 2.5f, .end = 5.5f, .strength = 1.7f },
};
const ReferenceLamp SPOT_LAMPS[] = {
    { .spot = true, .position = C3Vector(4.0f, -1.0f, 0.3f), .color = C3Vector(0.4f, 1.0f, 0.8f), .start = 4.0f, .end = 10.0f, .strength = 1.4f, .turns = C3Vector(0.2f, 1.45f, -0.1f), .inner = 0.5f, .outer = 1.6f, .falloff = 1.7f },
};

/// Each shines along x at a vertex in the middle of the patch, which no other one of its cone is near. The colors are whole bytes: a file has no other.
const ReferenceLamp NARROW_LAMPS[] = {
    { .spot = true, .position = C3Vector(5.0f, -0.45f, 1.45f), .color = C3Vector(1.0f, 0.4f, 0.2f), .start = 1.0f, .end = 14.0f, .strength = 1.6f, .turns = C3Vector(0.0f, 0.5f * PI, 0.0f), .inner = 0.1f, .outer = 0.24f },
    { .spot = true, .position = C3Vector(5.0f, 2.03f, 1.42f), .color = C3Vector(0.2f, 0.6f, 1.0f), .start = 6.0f, .end = 14.0f, .strength = 1.6f, .turns = C3Vector(0.0f, 0.5f * PI, 0.0f), .inner = 0.06f, .outer = 0.22f },
};
const ReferenceLamp SHARP_LAMPS[] = {
    { .spot = true, .position = C3Vector(5.0f, -0.45f, 1.45f), .color = C3Vector(0.2f, 1.0f, 0.2f), .start = 1.0f, .end = 14.0f, .strength = 1.6f, .turns = C3Vector(0.0f, 0.5f * PI, 0.0f), .inner = 0.1f, .outer = 0.1f },
    { .spot = true, .position = C3Vector(5.0f, 2.03f, 1.42f), .color = C3Vector(1.0f, 0.2f, 0.8f), .start = 1.0f, .end = 14.0f, .strength = 1.6f, .turns = C3Vector(0.0f, 0.5f * PI, 0.0f), .inner = 1.2f, .outer = 1.2f, .falloff = 2.0f },
};

std::span<const ReferenceLamp> LampsOf(LAMPS lamps) {
    switch (lamps) {
        case TWO_POINTS: return POINT_LAMPS;
        case A_SPOT: return SPOT_LAMPS;
        case NARROW_SPOTS: return NARROW_LAMPS;
        case SHARP_SPOTS: return SHARP_LAMPS;
        default: return {};
    }
}

CImVector InBytes(const C3Vector& color) {
    const auto whole = [](float value) { return static_cast<uint8_t>(value * 255.0f + 0.5f); };
    return CImVector(whole(color.z), whole(color.y), whole(color.x), 255);
}

/** The second color as the client fills it for a group with these lamps. */
Mesh WithLampsOf(const Mesh& building, LAMPS lamps, bool black) {
    Mesh mesh = building;
    std::vector<BuildingNewLight> rootLights;
    std::vector<BuildingPointLight> points;
    std::vector<uint16_t> numbers;
    std::vector<C3Vector> positions;
    std::vector<C3Vector> normals;

    for (const ReferenceLamp& lamp : LampsOf(lamps)) {
        if (lamp.spot || rootLights.empty()) {
            numbers.push_back(static_cast<uint16_t>(rootLights.size()));
            BuildingNewLight& light = rootLights.emplace_back();
            light.type = lamp.spot ? BuildingNewLight::Kind::Spot : BuildingNewLight::Kind::Point;
            light.innerColor = InBytes(lamp.color);
            light.position = lamp.position;
            light.rotation = lamp.turns;
            light.attenStart = lamp.start;
            light.attenEnd = lamp.end;
            light.intensity = lamp.strength * 0.5f;
            light.intensityMultiplier = 2.0f;
            light.innerAngle = lamp.inner;
            light.outerAngle = lamp.outer;
            light.falloff = lamp.falloff;
        } else {
            points.push_back({ InBytes(lamp.color), lamp.position, lamp.start, lamp.end, lamp.strength });
        }
    }

    for (const BuildingVertex& vertex : mesh.buildingData) {
        positions.push_back(vertex.position);
        normals.push_back(vertex.normal);
    }

    BuildingGroup group;
    group.newLights = numbers;
    group.pointLights = points;
    group.positions = positions;
    group.normals = normals;
    const std::vector<CImVector> colors = BuildingLampColors(rootLights, group);

    for (size_t i = 0; i < mesh.buildingData.size(); i++) {
        CImVector* const both = mesh.buildingData[i].colors;
        both[0] = black ? CImVector(0, 0, 0, both[0].a) : both[0];
        both[1] = CImVector(colors[i].b, colors[i].g, colors[i].r, both[1].a);
    }

    return mesh;
}

Mesh WithoutColors(const Mesh& building) {
    Mesh mesh;
    mesh.format = GxVBF_PNT2;
    mesh.indexData = building.indexData;
    mesh.layerData = building.layerData;

    for (const BuildingVertex& vertex : building.buildingData) {
        mesh.colorlessData.push_back({ vertex.position, vertex.normal, { vertex.texcoords[0], vertex.texcoords[1] } });
    }

    return mesh;
}

/** A target is not filled by the client: it is drawn into. */
void KeepTarget(EGxTexCommand, uint32_t, uint32_t, uint32_t, uint32_t, void*, uint32_t&, const void*&) {
}

bool CreateTarget(EGxTexFormat format, EGxTexFilter filter, CGxTex*& texture) {
    const CGxTexFlags flags(filter, 0, 0, 0, 0, 1, 1);
    return GxTexCreate(SHADOW_MAP_SIZE, SHADOW_MAP_SIZE, format, flags, nullptr, KeepTarget, texture);
}

bool CreateShadowMaps() {
    bool created = CreateTarget(GxTex_Argb8888, GxTex_Linear, s_shadowColor);

    for (uint32_t i = 0; i < SHADOW_MAPS; i++) {
        created = created && CreateTarget(GxTex_R32F, GxTex_Nearest, s_shadowMaps[0][i]) && CreateTarget(GxTex_D24X8, GxTex_Linear, s_shadowMaps[1][i]);
    }

    return created && CShaderEffectManager::GetEffect("ShadowMapRenderSL");
}

bool CreateBuildingResources(const CGxTexFlags& flags) {
    MakeBuildingLevels();
    bool created = true;

    for (BuildingTextures& set : s_buildingTextures) {
        for (uint32_t i = 0; i < BUILDING_TEXTURES; i++) {
            created = created && GxTexCreate(TEXTURE_SIZE, TEXTURE_SIZE, GxTex_Argb8888, flags, &set.levels[i], UpdateTexture, set.textures[i]);
        }
    }

    s_buildingSphere = MakeBuilding(s_sphere);
    s_buildingSphereForGame = WithOutside(s_buildingSphere, 255);
    s_withinSphere = WithSecondWithin(s_buildingSphere);
    s_withinSphereForGame = WithOutside(s_withinSphere, 255);
    s_buildingWall = WithOutside(MakeBuilding(s_wall), 255);
    s_betweenSpheres[0] = s_buildingSphereForGame;
    s_betweenSpheres[1] = WithOutside(s_buildingSphere, 0);
    s_patch = MakePatch();
    s_colorlessPatch = WithoutColors(s_patch);
    s_modelSphere = MakeModel(s_sphere, false);
    s_modelWall = MakeModel(s_wall, true);

    for (const LAMPS lamps : { TWO_POINTS, A_SPOT, NARROW_SPOTS, SHARP_SPOTS }) {
        for (uint32_t black = 0; black < 2; black++) {
            s_lampPatches[lamps][black] = WithLampsOf(s_patch, lamps, black);
            CreateBuffers(s_lampPatches[lamps][black], GxPoolUsage_Static);
        }
    }

    for (Mesh* mesh : { &s_buildingSphere, &s_buildingSphereForGame, &s_withinSphere, &s_withinSphereForGame, &s_buildingWall, &s_betweenSpheres[0], &s_betweenSpheres[1], &s_patch, &s_colorlessPatch, &s_modelSphere, &s_modelWall }) {
        CreateBuffers(*mesh, GxPoolUsage_Static);
    }

    for (const char* name : { "MapObjUOpaque", "MapObjUEnv", "MapObjUEnvMetal", "MapObjUComposite", "MapObjUSpecular", "MapObjUMetal" }) {
        created = created && CShaderEffectManager::GetEffect(name);
    }

    return created;
}

bool CreateResources() {
    MakeTextureLevels();
    // Sampled as the client's settings have the world's textures sampled, which is how the records name theirs.
    const CGxTexFlags flags(GxTex_Anisotropic, 1, 1, 0, 0, 0, 16);

    if (!GxTexCreate(TEXTURE_SIZE, TEXTURE_SIZE, GxTex_Argb8888, flags, &s_levels, UpdateTexture, s_texture)) {
        return false;
    }

    s_sphere = CreateSphere(24, 48);
    s_smallSphere = CreateSphere(6, 8);
    s_shiftedSphere = Shift(s_smallSphere);

    for (const C2Vector& corner : { C2Vector(-1.0f, -1.0f), C2Vector(3.0f, -1.0f), C2Vector(-1.0f, 3.0f) }) {
        const CImVector color(200, 170, 120, 230);
        s_wall.vertexData.push_back({ C3Vector(0.0f, 20.0f * corner.x, 20.0f * corner.y), C3Vector(-1.0f, 0.0f, 0.0f), color, C2Vector(6.0f * corner.x, 6.0f * corner.y) });
    }

    s_wall.indexData = { 0, 1, 2 };

    s_whiteSphere = s_sphere;

    for (Vertex& vertex : s_whiteSphere.vertexData) {
        vertex.color = CImVector(255, 255, 255, 255);
    }

    CreateBuffers(s_sphere, GxPoolUsage_Static);
    CreateBuffers(s_whiteSphere, GxPoolUsage_Static);
    CreateBuffers(s_wall, GxPoolUsage_Static);
    CreateBuffers(s_smallSphere, GxPoolUsage_Static);
    // The device has all the static ones in one buffer of its own, and each pool of this kind in another: a draw that did not
    // bind its own would show.
    CreateBuffers(s_shiftedSphere, GxPoolUsage_Stream);
    s_modelEffect = CShaderEffectManager::CreateEffect("RenderBench_Model");
    s_modelEffect->InitEffect("Diffuse_T1", "Combiners_Mod2x");
    return CreateBuildingResources(flags) && CreateShadowMaps() && CShaderEffectManager::GetEffect("MapObjDiffuse") && CShaderEffectManager::GetEffect("MapObjUDiffuse");
}

// ---- The camera

C44Matrix s_view;

void FillVertices(const Mesh& mesh) {
    switch (mesh.format) {
        case GxVBF_PNC2T2: FillBuffer(mesh.vertices, mesh.buildingData); break;
        case GxVBF_PNT2: FillBuffer(mesh.vertices, mesh.colorlessData); break;
        case GxVBF_PBNT2: FillBuffer(mesh.vertices, mesh.modelData); break;
        default: FillBuffer(mesh.vertices, mesh.vertexData); break;
    }

    if (mesh.layers) {
        FillBuffer(mesh.layers, mesh.layerData);
    }
}

/** Before each picture. */
void Prepare() {
    for (const Mesh* mesh : { &s_sphere, &s_whiteSphere, &s_smallSphere, &s_shiftedSphere, &s_wall, &s_buildingSphere, &s_buildingSphereForGame, &s_withinSphere, &s_withinSphereForGame, &s_buildingWall, &s_betweenSpheres[0], &s_betweenSpheres[1], &s_patch, &s_colorlessPatch, &s_modelSphere, &s_modelWall }) {
        FillVertices(*mesh);
        FillBuffer(mesh->indices, mesh->indexData);
    }

    for (const LAMPS lamps : { TWO_POINTS, A_SPOT, NARROW_SPOTS, SHARP_SPOTS }) {
        for (const Mesh& mesh : s_lampPatches[lamps]) {
            FillVertices(mesh);
            FillBuffer(mesh.indices, mesh.indexData);
        }
    }

    C44Matrix projection;
    GxuXformCreateLookAtSgCompat(EYE, EYE + C3Vector(10.0f, 0.0f, -0.5f), C3Vector(0.0f, 0.0f, 1.0f), s_view);
    GxuXformCreateProjection_SG(1.2f, 16.0f / 9.0f, 0.5f, 100.0f, projection);
    GxXformSetViewport(0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f);
    GxXformSetProjection(projection);
    GxXformSetView(s_view);
}

C3Vector DirectionInView(const C3Vector& direction) {
    return (EYE + direction) * s_view - EYE * s_view;
}

float FogScale() {
    return -CShaderEffect::s_fogMul / (FOG_END - FOG_START);
}

// ---- With the game's program

void SetVertexConstants(uint32_t first, std::initializer_list<C4Vector> values) {
    GxShaderConstantsSet(GxSh_Vertex, first, &values.begin()->x, static_cast<uint32_t>(values.size()));
}

C4Vector Extend(const C3Vector& vector, float w) {
    C4Vector result;
    result.x = vector.x;
    result.y = vector.y;
    result.z = vector.z;
    result.w = w;
    return result;
}

void SetGameLocalLights(uint32_t count) {
    LocalLights lights;

    for (uint32_t i = 0; i < count; i++) {
        lights.m_color[i] = Extend(LOCAL_LIGHTS[i].color, 1.0f);
        lights.m_position[i] = Extend(LOCAL_LIGHTS[i].position * s_view, 1.0f);
        lights.m_constantAttenuation[i] = LOCAL_LIGHTS[i].constant;
        lights.m_linearAttenuation[i] = LOCAL_LIGHTS[i].linear;
        lights.m_quadraticAttenuation[i] = LOCAL_LIGHTS[i].quadratic;
    }

    GxShaderConstantsSet(GxSh_Vertex, 17, &lights.m_color[0].x, sizeof(lights) / sizeof(C4Vector));
}

/** Draws with what is set. */
void DrawGameBatch(const Mesh& mesh) {
    CGxBatch batch = { GxPrim_Triangles, 0, mesh.IndexCount(), 0, static_cast<uint16_t>(mesh.VertexCount() - 1) };
    GxDraw(&batch, 1);
}

/** From the world to a map's camera, which looks along the light. */
C44Matrix MapView(const MapPlace& map) {
    C44Matrix view;
    GxuXformCreateLookAtXXX(map.center - SHADOW_DIRECTION * SHADOW_EYE_DISTANCE, map.center, C3Vector(0.0f, 0.0f, 1.0f), view);
    return view;
}

C44Matrix MapProjection(const MapPlace& map) {
    C44Matrix projection;
    GxuXformCreateOrtho(-map.radius, map.radius, -map.radius, map.radius, 1.0f, 2.0f * SHADOW_EYE_DISTANCE, projection);
    return projection;
}

/** From a space to where a surface is in a map and to its depth there, as the client makes the matrix of a shadow. */
C44Matrix ToMap(const MapPlace& map, const C44Matrix& toWorld, bool comparedByHardware) {
    const C44Matrix depth = toWorld * MapView(map);
    C44Matrix matrix = depth * MapProjection(map);
    matrix.a2 = depth.a2;
    matrix.b2 = depth.b2;
    matrix.c2 = depth.c2;
    matrix.d2 = depth.d2 - (map.bias + (comparedByHardware ? 0.5f : 0.0f));

    C44Matrix scale;
    scale.Scale(C3Vector(1.0f, -1.0f, SHADOW_SCALE));
    C44Matrix half;
    half.Translate(C3Vector(0.5f / SHADOW_MAP_SIZE, 0.5f / SHADOW_MAP_SIZE, 0.0f));
    return matrix * scale * half;
}

C44Matrix ViewToWorld() {
    C44Matrix view = s_view;
    return view.Inverse(view.Determinant());
}

/** The plane of the cutoff in the camera's space, or in the world's. */
C4Vector CutoffPlane(const Look& look, bool cameraSpace) {
    if (!look.cutoff) {
        return Extend(C3Vector(0.0f, 0.0f, 0.0f), 0.0f);
    }

    const C3Vector up(0.0f, 0.0f, 1.0f);

    if (!cameraSpace) {
        return Extend(up, -CUTOFF_HEIGHT);
    }

    const C3Vector normal = DirectionInView(up);
    const C3Vector eye = EYE * s_view;
    return Extend(normal, EYE.z - CUTOFF_HEIGHT - (normal.x * eye.x + normal.y * eye.y + normal.z * eye.z));
}

/** Draws the maps with the program of the game that does. Each has the objects at another place: to read one for another shows. */
void DrawShadowMaps(const Mesh& mesh, std::span<const C44Matrix> objects, bool comparedByHardware) {
    CGxTex* color;
    CGxTex* depth;
    g_theGxDevicePtr->DeviceGetRenderTarget(GxBuffers_Color, color);
    g_theGxDevicePtr->DeviceGetRenderTarget(GxBuffers_Depth, depth);
    GxRsSet(GxRs_BlendingMode, GxBlend_Opaque);
    GxRsSet(GxRs_DepthTest, 1);
    GxRsSet(GxRs_DepthWrite, 1);
    GxRsSet(GxRs_DepthFunc, GxCmp_LEqual);
    GxRsSet(GxRs_PolygonOffset, 0.0f);
    GxRsSet(GxRs_Culling, 0);

    CShaderEffectManager::GetEffect("ShadowMapRenderSL")->SetCurrent();
    CShaderEffect::SetShaders(0, 0);
    CShaderEffect::SetTexMtx_Identity(0);
    const C4Vector scale = Extend(C3Vector(0.0f, 0.0f, 0.0f), SHADOW_SCALE);
    GxShaderConstantsSet(GxSh_Pixel, 0, &scale.x, 1);
    GxPrimVertexPtr(mesh.vertices, mesh.format);
    g_theGxDevicePtr->PrimIndexPtr(mesh.indices);

    for (uint32_t i = 0; i < SHADOW_MAPS; i++) {
        CGxTex* map = s_shadowMaps[comparedByHardware][i];
        GxRenderTargetSet(GxBuffers_Color, comparedByHardware ? s_shadowColor : map, 0);
        GxRenderTargetSet(GxBuffers_Depth, comparedByHardware ? map : nullptr, 0);
        GxXformSetProjection(MapProjection(MAP_PLACES[i]));
        CShaderEffect::UpdateProjMatrix();
        GxSceneClear(GxBufferBit_Color | GxBufferBit_Depth, CImVector(255, 255, 255, 255));
        const C44Matrix view = MapView(MAP_PLACES[i]);

        for (const C44Matrix& object : objects) {
            C44Matrix moved = object;
            moved.d1 += 0.4f * static_cast<float>(i);
            const C44Matrix worldView = (moved * view).Transpose();
            GxShaderConstantsSet(GxSh_Vertex, 31, &worldView.a0, 4);
            DrawGameBatch(mesh);
        }
    }

    GxRenderTargetSet(GxBuffers_Color, color, 0);
    GxRenderTargetSet(GxBuffers_Depth, depth, 0);
}

/** What the client gives its programs for the shadows of the world. */
void SetGameShadow(const Look& look) {
    CShaderEffect::s_shadowValue = look.shadow;
    CShaderEffect::s_usePcfFiltering = look.shadow && look.comparedByHardware;

    if (!look.shadow) {
        return;
    }

    const C44Matrix toWorld = ViewToWorld();

    for (uint32_t i = 0; i < SHADOW_MAPS; i++) {
        const C44Matrix toMap = ToMap(MAP_PLACES[i], toWorld, look.comparedByHardware).Transpose();
        GxShaderConstantsSet(GxSh_Vertex, 224 + 3 * i, &toMap.a0, 3);
        GxRsSet(static_cast<EGxRenderState>(GxRs_Texture4 + i), s_shadowMaps[look.comparedByHardware][i]);
    }

    const C4Vector cutoff = CutoffPlane(look, true);
    const C4Vector direction = Extend(DirectionInView(SHADOW_DIRECTION), 0.0f);
    GxShaderConstantsSet(GxSh_Pixel, 3, &cutoff.x, 1);
    GxShaderConstantsSet(GxSh_Pixel, 4, &direction.x, 1);
    CShadowCache::s_shadowSize = SHADOW_MAP_SIZE;
    CShadowCache::InitPcfOffsets();
    GxShaderConstantsSet(GxSh_Pixel, 5, &CShadowCache::s_pcfOffsets[0].x, 8);
}

bool IsNewer(const Look& look) {
    return look.shader != OLDER_BUILDING;
}

/** Those of a building have no color of the object. The one that adds the vertex colors has a constant in the place of a tint. */
bool UsesModelProgram(const Look& look) {
    return look.colored && look.rule != GXVK_LIGHT_ADDED && !IsNewer(look);
}

CImVector ObjectColor(const Look& look, size_t object) {
    CImVector color = look.colored ? OBJECT_COLORS[object % std::size(OBJECT_COLORS)] : CImVector(255, 255, 255, 255);

    if (look.faded) {
        return CImVector(255, 255, 255, OBJECT_COLORS[0].a);
    }

    if (!UsesModelProgram(look)) {
        color.a = 255;
    }

    return color;
}

void SetGameObjectColor(const Look& look, size_t object) {
    const CImVector color = ObjectColor(look, object);
    C4Vector diffuse(color);

    if (UsesModelProgram(look)) {
        if (look.cutout) {
            CShaderEffect::SetAlphaRef(diffuse.w * (CUTOUT_ALPHA / 255.0f));
        }

        // The pixel program takes the alpha twice.
        diffuse.w *= 0.5f;
    } else {
        const float half = 127.0f / 255.0f;
        diffuse = Extend(C3Vector(diffuse.x * half, diffuse.y * half, diffuse.z * half), 1.0f);
    }

    CShaderEffect::SetDiffuse(diffuse);
}

/** The first texture, then the others of a newer building. */
CGxTex* const* LookTextures(const Look& look) {
    return IsNewer(look) ? s_buildingTextures[look.smooth].textures : &s_texture;
}

const char* GameEffect(const Look& look) {
    if (!IsNewer(look)) {
        return look.rule == GXVK_LIGHT_ADDED ? "MapObjUDiffuse" : "MapObjDiffuse";
    }

    switch (look.shader) {
        case 1: return "MapObjUSpecular";
        case 2: return "MapObjUMetal";
        case 3: return "MapObjUEnv";
        case 4: return "MapObjUOpaque";
        case 5: return "MapObjUEnvMetal";
        case 6:
        case 13: return "MapObjUComposite";
        default: return "MapObjUDiffuse";
    }
}

/** Sets all that the game's program needs but the objects. */
void SetGameLook(const Look& look, const Mesh& mesh) {
    const bool lit = look.rule != GXVK_LIGHT_NONE;
    GxRsSet(GxRs_BlendingMode, look.blend);
    // In the middle of a step: the client cuts it to 8 bits.
    GxRsSet(GxRs_BlendFactor, (static_cast<float>(look.factor) + 0.5f) / 255.0f);
    GxRsSet(GxRs_DepthTest, look.depth);
    GxRsSet(GxRs_DepthWrite, look.depth);
    GxRsSet(GxRs_DepthFunc, look.depthFunc);
    GxRsSet(GxRs_PolygonOffset, look.offset);
    GxRsSet(GxRs_Culling, static_cast<int32_t>(look.culling));
    CGxTex* const* textures = LookTextures(look);
    GxRsSet(GxRs_Texture0, textures[0]);

    if (IsNewer(look)) {
        GxTexSetWrap(textures[0], look.wrapU ? GxTex_Wrap : GxTex_Clamp, look.wrapV ? GxTex_Wrap : GxTex_Clamp);
        GxRsSet(GxRs_Texture1, textures[1]);
    }

    const bool model = UsesModelProgram(look);
    CShaderEffect* effect = model ? s_modelEffect : CShaderEffectManager::GetEffect(GameEffect(look));
    effect->SetCurrent();
    CShaderEffect::SetAlphaRefDefault();
    SetGameShadow(look);
    CShaderEffect::SetShaders((lit ? 1 : 0) + 2 * (look.localLights + 15 * std::min(look.shadow, 2u)), CShaderEffect::SelectShadowShader());
    CShaderEffect::UpdateProjMatrix();
    CShaderEffect::SetTexMtx_Identity(0);
    CShaderEffect::SetTexMtx_Identity(1);
    CShaderEffect::SetFogParams(FOG_START, FOG_END, FOG_DENSITY, FOG_COLOR);
    CShaderEffect::SetFogEnabled(look.fog);

    // The two programs have the sun and the ambient light in each other's place.
    SetVertexConstants(9, { Extend(AMBIENT, 0.0f), Extend(model ? SUN_COLOR : AMBIENT, 0.0f), Extend(model ? AMBIENT : SUN_COLOR, 0.0f), Extend(DirectionInView(SUN_DIRECTION), 0.0f) });
    CShaderEffect::SetDiffuse(C4Vector(CImVector(127, 127, 127, 255)));
    CShaderEffect::SetEmissive(Extend(look.emissive ? EMISSIVE : C3Vector(0.0f, 0.0f, 0.0f), 0.0f));
    SetGameLocalLights(look.localLights);

    GxPrimVertexPtr(mesh.vertices, mesh.format);
    g_theGxDevicePtr->PrimIndexPtr(mesh.indices);
}

void DrawGameObjects(const Mesh& mesh, std::span<const C44Matrix> objects) {
    for (const C44Matrix& object : objects) {
        const C44Matrix worldView = (object * s_view).Transpose();
        GxShaderConstantsSet(GxSh_Vertex, 31, &worldView.a0, 4);
        DrawGameBatch(mesh);
    }
}

void DrawWithGame(const Scene& scene) {
    SetGameLook(scene.look, *scene.mesh);

    if (!scene.look.colored) {
        DrawGameObjects(*scene.mesh, scene.objects);
        return;
    }

    for (size_t i = 0; i < scene.objects.size(); i++) {
        SetGameObjectColor(scene.look, i);
        DrawGameObjects(*scene.mesh, std::span(scene.objects).subspan(i, 1));
    }
}

// ---- With ours

/// Records had no room: a picture or a time would not be of what it says.
bool s_refused = false;

void Set(GxVk::float3& target, const C3Vector& value) {
    target[0] = value.x;
    target[1] = value.y;
    target[2] = value.z;
}

uint32_t AddView(WorldRenderer& renderer, bool cameraSpace) {
    const C44Matrix& projection = g_theGxDevicePtr->m_projNative;
    const C44Matrix clip = cameraSpace ? projection : s_view * projection;
    GxVk::ViewGpu view = {};
    std::copy_n(&clip.a0, std::size(view.viewProjection), view.viewProjection);
    SetRows(view.toView, cameraSpace ? C44Matrix() : s_view);
    Set(view.eye, cameraSpace ? C3Vector(0.0f, 0.0f, 0.0f) : EYE);
    return renderer.AddView(view);
}

uint32_t AddShadow(WorldRenderer& renderer, const Look& look, bool cameraSpace) {
    GxVk::ShadowGpu shadow = {};
    shadow.rule = look.shadow;
    shadow.texelSize = 1.0f / SHADOW_MAP_SIZE;
    Set(shadow.mapDirection, cameraSpace ? DirectionInView(SHADOW_DIRECTION) : SHADOW_DIRECTION);
    const C4Vector cutoff = CutoffPlane(look, cameraSpace);
    std::copy_n(&cutoff.x, std::size(shadow.cutoff), shadow.cutoff);
    const C44Matrix toWorld = cameraSpace ? ViewToWorld() : C44Matrix();

    for (uint32_t i = 0; i < SHADOW_MAPS; i++) {
        const C44Matrix toMap = ToMap(MAP_PLACES[i], toWorld, look.comparedByHardware);
        GxVk::float3x4 rows;
        SetRows(rows, toMap);
        std::copy_n(rows, std::size(rows), shadow.toMap[i]);
        shadow.maps[i] = renderer.TextureWord(s_shadowMaps[look.comparedByHardware][i]);
    }

    return renderer.AddShadow(shadow);
}

/**
 * One with all in it, whatever its place.
 *
 * @param banded  the first band has it and the near map nothing, else the near one, which the cutoff of the look cuts
 * @param dark    without it no map has anything
 */
uint32_t AddWholeShadow(WorldRenderer& renderer, const Look& look, bool banded, bool dark) {
    GxVk::ShadowGpu shadow = {};
    shadow.rule = banded ? GXVK_SHADOW_BANDS : GXVK_SHADOW_NEAR;
    shadow.texelSize = 1.0f / SHADOW_MAP_SIZE;
    Set(shadow.mapDirection, SHADOW_DIRECTION);

    if (!banded) {
        const C4Vector cutoff = CutoffPlane(look, false);
        std::copy_n(&cutoff.x, std::size(shadow.cutoff), shadow.cutoff);
    }

    // In the middle of a map that is 0 everywhere. One without a texture is white: nothing is in it.
    shadow.toMap[0][11] = 0.5f;
    shadow.toMap[1][11] = 0.5f;
    shadow.maps[banded] = dark ? renderer.TextureWord(s_shadowMaps[0][0]) : 0;
    return renderer.AddShadow(shadow);
}

uint32_t AddLight(WorldRenderer& renderer, const Look& look, bool cameraSpace) {
    GxVk::LightGpu light = {};
    light.shadow = look.allShadowed || look.insideShadowed ? AddWholeShadow(renderer, look, look.insideShadowed, look.allShadowed) : look.shadow ? AddShadow(renderer, look, cameraSpace) : 0;
    s_refused |= (look.shadow || look.allShadowed || look.insideShadowed) && !light.shadow;
    light.rule = look.rule;
    Set(light.sunDirection, cameraSpace ? DirectionInView(SUN_DIRECTION) : SUN_DIRECTION);
    Set(light.sunColor, look.inside ? C3Vector(0.0f, 0.0f, 0.0f) : SUN_COLOR);
    Set(light.ambient, look.inside ? AMBIENT_INSIDE : AMBIENT);

    if (look.rule == GXVK_LIGHT_BETWEEN) {
        // Only its ambient light, its shadow and the color of its fog are to be read: the rest would show.
        GxVk::LightGpu inside = {};
        inside.rule = GXVK_LIGHT_NONE;
        Set(inside.ambient, AMBIENT_INSIDE);
        Set(inside.sunColor, C3Vector(1.0f, 0.0f, 1.0f));
        inside.fogOffset = 0.3f;

        const C4Vector fogColor(FOG_COLOR_INSIDE);
        Set(inside.fogColor, C3Vector(fogColor.x, fogColor.y, fogColor.z));

        if (look.shadow || look.insideShadowed) {
            Look nearOnly = look;
            nearOnly.shadow = GXVK_SHADOW_NEAR;
            inside.shadow = look.insideShadowed ? AddWholeShadow(renderer, look, false, true) : AddShadow(renderer, nearOnly, cameraSpace);
            s_refused |= !inside.shadow;
        }

        light.inside = renderer.AddLight(inside, {});
        s_refused |= !light.inside;
    }

    const C4Vector fogColor(look.inside ? FOG_COLOR_INSIDE : FOG_COLOR);
    Set(light.fogColor, C3Vector(fogColor.x, fogColor.y, fogColor.z));
    light.fogDensity = look.fog ? FOG_DENSITY : 1.0f;
    light.fogScale = look.fog ? FogScale() : 0.0f;
    light.fogOffset = look.fog ? FOG_END / (FOG_END - FOG_START) : 1.0f;

    std::array<GxVk::LocalLightGpu, MAX_LOCAL_LIGHTS> locals = {};

    for (uint32_t i = 0; i < look.localLights; i++) {
        const LocalLight& from = LOCAL_LIGHTS[i];
        Set(locals[i].position, cameraSpace ? from.position * s_view : from.position);
        Set(locals[i].color, from.color);
        Set(locals[i].attenuation, C3Vector(from.constant, from.linear, from.quadratic));
    }

    return renderer.AddLight(light, std::span(locals).first(look.localLights));
}

/** @return the formula of a look, with what it needs in the record of its material */
uint32_t SetMaterial(WorldRenderer& renderer, const Look& look, GxVk::MaterialGpu& material) {
    CGxTex* const* textures = LookTextures(look);

    if (!IsNewer(look)) {
        material.textures[0] = renderer.TextureWord(textures[0]);
        return GXVK_FORMULA_BUILDING_DIFFUSE;
    }

    uint32_t words[BUILDING_TEXTURES];

    for (uint32_t i = 0; i < BUILDING_TEXTURES; i++) {
        words[i] = look.textures & 1u << i ? renderer.TextureWord(textures[i]) : 0;
    }

    return SetBuildingMaterial(material, { look.shader, words, look.wrapU, look.wrapV, TINT });
}

MaterialNumber CreateMaterial(WorldRenderer& renderer, const Look& look) {
    GxVk::MaterialGpu material = {};
    material.flags = look.cutout ? GXVK_MATERIAL_CUTOUT : 0;
    // To the last bit what the client gives its program, for the alphas that are the limit itself.
    material.alphaTest = look.cutout ? CUTOUT_ALPHA / 255.0f : static_cast<float>(CGxDevice::s_alphaRef[look.blend]) * (1.0f / 255.0f);
    SetMaterial(renderer, look, material);
    return renderer.CreateMaterial(material);
}

/** @param instanced  one draw for all the objects, instead of one each */
void DrawWithOurs(const Scene& scene, MaterialNumber material, bool instanced) {
    static std::vector<GxVk::ObjectGpu> s_objects;
    static std::vector<GxVk::InstanceGpu> s_instances;
    WorldRenderer& renderer = *g_theGxDevicePtr->World();
    const Look& look = scene.look;
    const uint32_t light = AddLight(renderer, look, scene.cameraSpace);
    const C4Vector emissive = Extend(EMISSIVE, 0.0f);
    const uint32_t parameters = look.emissive ? renderer.AddParameters({ &emissive, 1 }) : 0;

    s_objects.resize(scene.objects.size());

    for (size_t i = 0; i < scene.objects.size(); i++) {
        SetRows(s_objects[i].toWorld, scene.cameraSpace ? scene.objects[i] * s_view : scene.objects[i]);
        s_objects[i].scale = C3Vector(scene.objects[i].a0, scene.objects[i].a1, scene.objects[i].a2).Mag();
        const CImVector color = ObjectColor(look, i);
        s_objects[i].color = color.r | color.g << 8 | color.b << 16 | static_cast<uint32_t>(color.a) << 24;
    }

    const uint32_t firstObject = renderer.AddObjects(s_objects);
    s_instances.resize(scene.objects.size());

    for (uint32_t i = 0; i < s_instances.size(); i++) {
        s_instances[i] = { firstObject + i, light, material.value, parameters };
    }

    const uint32_t firstInstance = renderer.AddInstances(s_instances);
    const uint32_t count = static_cast<uint32_t>(s_instances.size());

    // In a record 0 is the number of something else than what is meant: DrawWorld could not know.
    if (!light || !firstObject || !material.value || (look.emissive && !parameters)) {
        s_refused = true;
        return;
    }

    WorldDraw draw;
    GxVk::MaterialGpu ofFormula = {};
    draw.pipeline.formula = SetMaterial(renderer, look, ofFormula);
    draw.pipeline.vertices = scene.mesh->format;
    draw.pipeline.blend = look.blend;
    draw.pipeline.shadow = look.shadow || look.looksForShadow || look.allShadowed || look.insideShadowed;
    draw.pipeline.depthTest = look.depth;
    draw.pipeline.depthWrite = look.depth;
    draw.pipeline.depthFunc = look.depthFunc;
    draw.pipeline.culling = look.culling;
    draw.blendFactor = static_cast<float>(look.factor) / 255.0f;
    draw.vertices = scene.mesh->vertices;
    draw.layers = scene.mesh->layers;
    draw.indices = scene.mesh->indices;
    draw.firstIndex = scene.mesh->firstIndex;
    draw.firstVertex = scene.mesh->firstVertex;
    draw.indexCount = scene.mesh->IndexCount();
    draw.view = AddView(renderer, scene.cameraSpace);

    if (instanced) {
        renderer.DrawWorld(draw, firstInstance, count);
        return;
    }

    for (uint32_t i = 0; i < count; i++) {
        renderer.DrawWorld(draw, firstInstance + i, 1);
    }
}

// ---- The models

/** One of the game's programs of vertices with one of its pixels, as its files ask for them. */
struct ModelPrograms {
    const char* vertices;
    const char* pixels;
    /// ModelBatch::effect, which ours is found with.
    uint16_t shader;
    /// The blend most of the files have there.
    M2BLEND blend;
    uint32_t textures = 2;
    /// ModelSurface::secondCoordinates.
    bool second = false;
};

/// All the game's own files ask for, 22,111 models.
const ModelPrograms MODEL_PROGRAMS[] = {
    { "T1", "Opaque", 0x00, M2BLEND_OPAQUE, 1 },
    { "T1", "Mod", 0x10, M2BLEND_ALPHA_KEY, 1 },
    { "T1", "Mod2x", 0x40, M2BLEND_ADD, 1 },
    { "T2", "Mod", 0x4010, M2BLEND_ALPHA, 1, true },
    { "Env", "Opaque", 0x80, M2BLEND_OPAQUE, 1 },
    { "Env", "Mod", 0x90, M2BLEND_ADD, 1 },
    { "T1_T2", "Opaque_Opaque", 0x4000, M2BLEND_OPAQUE },
    { "T1_T2", "Opaque_Mod", 0x4001, M2BLEND_OPAQUE },
    { "T1_T2", "Opaque_Add", 0x4003, M2BLEND_OPAQUE },
    { "T1_T2", "Opaque_Mod2x", 0x4004, M2BLEND_OPAQUE },
    { "T1_T2", "Opaque_Mod2xNA", 0x4006, M2BLEND_OPAQUE },
    { "T1_T2", "Opaque_AddNA", 0x4007, M2BLEND_OPAQUE },
    { "T1_T2", "Mod_Opaque", 0x4010, M2BLEND_ADD },
    { "T1_T2", "Mod_Mod", 0x4011, M2BLEND_ADD },
    { "T1_T2", "Mod_Add", 0x4013, M2BLEND_ALPHA_KEY },
    { "T1_T2", "Mod_Mod2x", 0x4014, M2BLEND_ALPHA },
    { "T1_T2", "Mod_Mod2x", 0x4041, M2BLEND_ADD },
    { "T1_T2", "Mod_Mod2xNA", 0x4016, M2BLEND_ALPHA_KEY },
    { "T1_T2", "Mod_AddNA", 0x4017, M2BLEND_ADD },
    { "T1_T2", "Mod2x_Mod2x", 0x4044, M2BLEND_ALPHA },
    { "T1_Env", "Opaque_Opaque", 0x08, M2BLEND_OPAQUE },
    { "T1_Env", "Opaque_Mod", 0x09, M2BLEND_OPAQUE },
    { "T1_Env", "Opaque_Add", 0x0B, M2BLEND_OPAQUE },
    { "T1_Env", "Opaque_Mod2x", 0x0C, M2BLEND_OPAQUE },
    { "T1_Env", "Opaque_Mod2xNA", 0x0E, M2BLEND_OPAQUE },
    { "T1_Env", "Opaque_AddNA", 0x0F, M2BLEND_OPAQUE },
    { "T1_Env", "Opaque_Mod2xNA_Alpha", 0x8001, M2BLEND_OPAQUE },
    { "T1_Env", "Opaque_AddAlpha", 0x8002, M2BLEND_OPAQUE },
    { "T1_Env", "Opaque_AddAlpha_Alpha", 0x8003, M2BLEND_OPAQUE },
    { "T1_Env", "Mod_Opaque", 0x18, M2BLEND_ALPHA },
    { "T1_Env", "Mod_Mod", 0x19, M2BLEND_ALPHA },
    { "T1_Env", "Mod_Add", 0x1B, M2BLEND_ALPHA },
    { "T1_Env", "Mod_Mod2x", 0x1C, M2BLEND_ALPHA },
    { "T1_Env", "Mod_Mod2xNA", 0x1E, M2BLEND_ADD },
    { "T1_Env", "Mod_AddNA", 0x1F, M2BLEND_ADD },
    { "T1_Env", "Add_Mod", 0x39, M2BLEND_ADD },
    { "T1_Env", "Mod2x_Mod2x", 0x4C, M2BLEND_ALPHA },
    { "Env_T2", "Mod_Mod", 0x4091, M2BLEND_ADD },
    { "Env_T2", "Mod_Mod2x", 0x4094, M2BLEND_ALPHA },
    { "Env_Env", "Mod_Opaque", 0x98, M2BLEND_ADD },
    { "Env_Env", "Mod_Add", 0x9B, M2BLEND_ADD },
};

/** A way to draw a model, which both programs know. */
struct ModelLook {
    std::string name;
    /// Of MODEL_PROGRAMS.
    uint32_t programs = 0;
    M2BLEND blend = M2BLEND_OPAQUE;
    /// ModelFileMaterial::flags.
    uint16_t material = 0;
    uint32_t influences = 4;
    /// Whether the coordinates of each texture have a matrix.
    bool moves[2] = { true, true };
    /// ModelTexture::flags of each: 1 to repeat it across, 2 down.
    uint32_t wraps[2] = { 3, 3 };
    /// The alpha a pixel needs, 0 to 1, in place of the one the blend gives; 0 for that one.
    float limit = 0.0f;
    /// The textures it has none for, a bit each: a file may ask for one that is not there.
    uint32_t missing = 0;
    /// The models of a picture share what makes a group of them, and differ in all else: colors, opacity, light, matrices, skin.
    bool varied = true;
    /// The one color of all models, for the pictures that only ask which program drew a pixel.
    const C3Vector* paint = nullptr;
    /// The lights, the fog, the shadows, what the surface gives and the depth. The rest is not read.
    Look scene;
};

constexpr uint32_t MODEL_BONES = 4;
/// The one a model without the numbers of bones follows.
constexpr uint32_t SECTION_BONE = 2;
/// The skins and the light settings of the models, in turns.
constexpr uint32_t VARIATIONS = 2;

uint32_t FindPrograms(std::string_view vertices, std::string_view pixels) {
    const auto found = std::ranges::find_if(MODEL_PROGRAMS, [&](const ModelPrograms& programs) { return programs.vertices == vertices && programs.pixels == pixels; });
    return static_cast<uint32_t>(found - std::begin(MODEL_PROGRAMS));
}

/** Every pair of programs, in the light and in the shadow, then what they all share, each on a pair that shows it. */
std::vector<ModelLook> MakeModelLooks() {
    std::vector<ModelLook> looks;

    for (uint32_t i = 0; i < std::size(MODEL_PROGRAMS); i++) {
        const ModelPrograms& programs = MODEL_PROGRAMS[i];
        const std::string name = std::string(programs.vertices) + "-" + programs.pixels + (programs.shader == 0x4041 ? "-41" : "");
        looks.push_back({ .name = name, .programs = i, .blend = programs.blend, .scene = { .localLights = 2, .fog = true, .emissive = true } });
        // The blend shows the alpha, which most of them have no use for.
        looks.push_back({ .name = name + "-shadow", .programs = i, .blend = M2BLEND_ALPHA, .scene = { .fog = true, .shadow = GXVK_SHADOW_BANDS } });
    }

    const uint32_t opaque = FindPrograms("T1", "Opaque");
    const uint32_t mod = FindPrograms("T1", "Mod");
    const uint32_t second = FindPrograms("T2", "Mod");
    const uint32_t both = FindPrograms("T1_T2", "Mod_Add");
    const uint32_t sphere = FindPrograms("T1_Env", "Opaque_Mod2xNA_Alpha");
    const uint32_t sphereFirst = FindPrograms("Env_T2", "Mod_Mod2x");
    const std::initializer_list<ModelLook> others = {
        { .name = "bone-of-section", .programs = opaque, .influences = 0, .scene = { .localLights = 1 } },
        { .name = "bone-of-section-shadow", .programs = sphere, .influences = 0, .scene = { .fog = true, .shadow = GXVK_SHADOW_NEAR } },
        { .name = "one-bone", .programs = opaque, .influences = 1, .scene = { .localLights = 3 } },
        { .name = "one-bone-shadow", .programs = sphere, .influences = 1, .scene = { .fog = true, .shadow = GXVK_SHADOW_BANDS } },
        { .name = "two-bones", .programs = opaque, .influences = 2 },
        { .name = "sun", .programs = opaque },
        { .name = "three-lights", .programs = opaque, .scene = { .localLights = 3 } },
        { .name = "four-lights", .programs = sphere, .scene = { .localLights = 4, .fog = true } },
        { .name = "unlit", .programs = opaque, .material = ModelFileMaterial::F_UNLIT, .scene = { .localLights = 2, .fog = true, .emissive = true } },
        { .name = "unlit-shadow", .programs = opaque, .material = ModelFileMaterial::F_UNLIT, .scene = { .fog = true, .shadow = GXVK_SHADOW_BANDS } },
        { .name = "no-shadow-received", .programs = opaque, .material = ModelFileMaterial::F_NO_SHADOW_RECEIVE, .scene = { .shadow = GXVK_SHADOW_BANDS } },
        { .name = "unfogged", .programs = mod, .blend = M2BLEND_ADD, .material = ModelFileMaterial::F_UNFOGGED, .scene = { .fog = true } },
        { .name = "no-alpha-add", .programs = mod, .blend = M2BLEND_NO_ALPHA_ADD, .scene = { .fog = true } },
        { .name = "mod", .programs = mod, .blend = M2BLEND_MOD, .scene = { .localLights = 2, .fog = true, .emissive = true } },
        { .name = "mod2x", .programs = mod, .blend = M2BLEND_MOD2X, .scene = { .fog = true, .emissive = true } },
        { .name = "mod-shadow", .programs = mod, .blend = M2BLEND_MOD, .scene = { .fog = true, .emissive = true, .shadow = GXVK_SHADOW_NEAR } },
        { .name = "key", .programs = mod, .blend = M2BLEND_ALPHA_KEY, .scene = { .fog = true } },
        { .name = "key-shadow", .programs = mod, .blend = M2BLEND_ALPHA_KEY, .scene = { .fog = true, .shadow = GXVK_SHADOW_BANDS } },
        // Nearer to one whole number of 8 bits or to the other: the game rounds it.
        { .name = "key-just-below", .programs = mod, .blend = M2BLEND_ALPHA_KEY, .limit = 99.9997f / 255.0f },
        { .name = "key-over-half", .programs = mod, .blend = M2BLEND_ALPHA_KEY, .limit = 99.6f / 255.0f },
        { .name = "key-under-half", .programs = mod, .blend = M2BLEND_ALPHA_KEY, .limit = 99.4f / 255.0f },
        { .name = "key-two-textures", .programs = both, .blend = M2BLEND_ALPHA_KEY, .scene = { .shadow = GXVK_SHADOW_DYNAMIC_BANDS } },
        { .name = "opaque-shadow", .programs = opaque, .scene = { .localLights = 2, .fog = true, .shadow = GXVK_SHADOW_BANDS } },
        { .name = "shadow-cutoff", .programs = opaque, .scene = { .shadow = GXVK_SHADOW_NEAR, .cutoff = true } },
        { .name = "shadow-dynamic", .programs = sphere, .scene = { .shadow = GXVK_SHADOW_DYNAMIC_BANDS } },
        { .name = "shadow-distances", .programs = both, .blend = M2BLEND_ALPHA, .scene = { .shadow = GXVK_SHADOW_BANDS, .comparedByHardware = false } },
        { .name = "still", .programs = both, .blend = M2BLEND_ALPHA, .moves = { false, false } },
        { .name = "first-moves", .programs = both, .blend = M2BLEND_ALPHA, .moves = { true, false } },
        { .name = "second-moves", .programs = both, .blend = M2BLEND_ALPHA, .moves = { false, true } },
        { .name = "other-still", .programs = second, .blend = M2BLEND_ALPHA, .moves = { false, false } },
        { .name = "sphere-still", .programs = sphereFirst, .blend = M2BLEND_ALPHA, .moves = { false, false } },
        { .name = "clamped-first", .programs = both, .blend = M2BLEND_ALPHA, .wraps = { 0, 3 } },
        { .name = "clamped-second", .programs = both, .blend = M2BLEND_ALPHA, .wraps = { 1, 2 } },
        { .name = "clamped-sphere", .programs = sphere, .wraps = { 2, 0 } },
        { .name = "no-texture", .programs = opaque, .missing = 1, .scene = { .fog = true, .emissive = true } },
        { .name = "no-texture-blended", .programs = mod, .blend = M2BLEND_ALPHA, .missing = 1, .scene = { .fog = true } },
        { .name = "no-first-texture", .programs = both, .blend = M2BLEND_ALPHA, .missing = 1, .scene = { .fog = true } },
        { .name = "no-second-texture", .programs = both, .blend = M2BLEND_ALPHA, .missing = 2, .scene = { .fog = true } },
        { .name = "no-second-of-sphere", .programs = sphere, .missing = 2 },
        { .name = "no-textures", .programs = FindPrograms("T1_T2", "Opaque_Opaque"), .missing = 3, .scene = { .fog = true, .emissive = true } },
    };
    looks.insert(looks.end(), others);

    for (ModelLook& look : looks) {
        look.name.insert(0, "model-");
        look.scene.depth = look.blend <= M2BLEND_ALPHA_KEY;
        // What the client's own draws have in the pass of the opaque ones, which adds the others.
        static constexpr EGxBlend BLENDS[M2BLEND_COUNT] = { GxBlend_Opaque, GxBlend_AlphaKey, GxBlend_Alpha, GxBlend_NoAlphaAdd, GxBlend_Add, GxBlend_Mod, GxBlend_Mod2x };
        look.scene.blend = BLENDS[look.blend];
        look.scene.name = look.name.c_str();
        // The rule of a light is of the buildings: ours must not look at it.
        look.scene.rule = GXVK_LIGHT_NONE;
    }

    return looks;
}

/** From the space of a model to that of its object. */
C44Matrix ModelBone(uint32_t bone) {
    const float turn = static_cast<float>(bone);
    C44Matrix matrix;
    matrix.Translate(C3Vector(0.12f * turn, -0.09f * turn, 0.1f * sinf(turn * 2.0f)));
    matrix.RotateAroundZ(0.17f * turn);
    matrix.RotateAroundX(0.11f * turn);
    matrix.Scale(1.0f - 0.06f * turn);
    return matrix;
}

/** What an object of a picture has of its own. */
struct ModelObject {
    /// Its light setting and its skin.
    uint32_t variation = 0;
    C4Vector diffuse;
    C4Vector emissive;
    /// The alpha a pixel needs, 0 to 1.
    float alphaTest = 0.0f;
    C44Matrix textures[2];
};

ModelObject MakeModelObject(const ModelLook& look, uint32_t object) {
    const uint32_t number = look.varied ? object : 0;
    ModelObject result;
    result.variation = number % VARIATIONS;
    result.diffuse = C4Vector(OBJECT_COLORS[number % std::size(OBJECT_COLORS)]);
    result.emissive = Extend(look.scene.emissive ? EMISSIVE * (1.0f + 0.5f * static_cast<float>(number % 3)) : C3Vector(0.0f, 0.0f, 0.0f), 0.0f);

    if (look.paint) {
        result.diffuse = Extend(C3Vector(0.0f, 0.0f, 0.0f), 1.0f);
        result.emissive = Extend(*look.paint, 0.0f);
    }

    // As the client has them for these blends.
    if (look.blend == M2BLEND_OPAQUE) {
        result.diffuse.w = 1.0f;
    } else {
        result.alphaTest = look.blend == M2BLEND_ALPHA_KEY ? result.diffuse.w * 0.87843138f : 1.0f / 255.0f;
    }

    if (look.limit > 0.0f) {
        result.alphaTest = look.limit;
    }

    for (uint32_t i = 0; i < 2; i++) {
        const float turn = static_cast<float>(number % 3 + i);
        result.textures[i].Translate(C3Vector(0.21f * turn + 0.1f, 0.13f - 0.17f * turn, 0.0f));
        result.textures[i].RotateAroundZ(0.4f + 0.3f * turn);
        result.textures[i].Scale(0.8f + 0.2f * turn);
    }

    return result;
}

/** The light setting of a variation: the second has another count of lights, another fog and another shadow. */
Look ModelScene(const ModelLook& look, uint32_t variation) {
    Look scene = look.scene;

    if (variation) {
        scene.localLights = scene.localLights ? scene.localLights - 1 : 0;
        scene.fog = false;
        scene.shadow = 0;
    }

    return scene;
}

/** The textures of a model: the skin takes the place of the first one. */
CGxTex* ModelTexture(const ModelLook& look, uint32_t stage, uint32_t variation) {
    return look.missing >> stage & 1 ? nullptr : s_buildingTextures[look.scene.smooth].textures[stage ? 1 : 2 * variation];
}

void SetModelBones(std::span<C44Matrix, MODEL_BONES> bones, const C44Matrix& toScene) {
    for (uint32_t i = 0; i < MODEL_BONES; i++) {
        bones[i] = ModelBone(i) * toScene;
    }
}

/** Draws one as the client does (CM2SceneRender::DrawBatch). */
void DrawModelWithGame(const ModelLook& look, const Mesh& mesh, const C44Matrix& toWorld, const ModelObject& object) {
    const ModelPrograms& programs = MODEL_PROGRAMS[look.programs];
    const Look scene = ModelScene(look, object.variation);
    const bool unlit = look.material & ModelFileMaterial::F_UNLIT;
    const bool lit = !unlit && look.blend != M2BLEND_MOD && look.blend != M2BLEND_MOD2X;
    const bool special = programs.shader & ModelBatch::EFFECT_BY_NUMBER;
    GxRsSet(GxRs_BlendingMode, scene.blend);
    GxRsSet(GxRs_DepthTest, scene.depth);
    GxRsSet(GxRs_DepthWrite, scene.depth);
    GxRsSet(GxRs_DepthFunc, scene.depthFunc);
    GxRsSet(GxRs_PolygonOffset, scene.offset);
    GxRsSet(GxRs_Culling, static_cast<int32_t>(scene.culling));

    for (uint32_t i = 0; i < programs.textures; i++) {
        CGxTex* texture = ModelTexture(look, i, object.variation);
        if (texture) {
            GxTexSetWrap(texture, look.wraps[i] & 1 ? GxTex_Wrap : GxTex_Clamp, look.wraps[i] & 2 ? GxTex_Wrap : GxTex_Clamp);
        }

        GxRsSet(static_cast<EGxRenderState>(GxRs_Texture0 + i), texture);
        const uint32_t stage = programs.textures == 1 && programs.second ? 1 : i;

        if (!special && programs.shader >> (i ? 0 : 4) & M2COMBINER_ENVMAP) {
            CShaderEffect::SetTexMtx_SphereMap(stage);
        } else if (look.moves[i]) {
            CShaderEffect::SetTexMtx(object.textures[i], stage);
        } else {
            CShaderEffect::SetTexMtx_Identity(stage);
        }
    }

    const std::string vertices = std::string("Diffuse_") + programs.vertices;
    const std::string pixels = std::string("Combiners_") + programs.pixels;
    CShaderEffect* effect = CShaderEffectManager::GetEffect((vertices + pixels).c_str());

    if (!effect) {
        effect = CShaderEffectManager::CreateEffect((vertices + pixels).c_str());
        effect->InitEffect(vertices.c_str(), pixels.c_str());
    }

    Look shadowed = scene;
    shadowed.shadow = unlit || look.material & ModelFileMaterial::F_NO_SHADOW_RECEIVE ? 0 : scene.shadow;
    effect->SetCurrent();
    CShaderEffect::SetAlphaRef(object.alphaTest);
    SetGameShadow(shadowed);
    CShaderEffect::SetShaders((lit ? 1 : 0) + 2 * ((unlit ? 0 : scene.localLights) + 5 * (std::min(look.influences, 2u) + 3 * std::min(shadowed.shadow, 2u))), CShaderEffect::SelectShadowShader());
    CShaderEffect::UpdateProjMatrix();

    // CM2SceneRender::SetupLighting.
    static const CImVector FOG_COLORS[M2BLEND_COUNT] = { FOG_COLOR, FOG_COLOR, FOG_COLOR, CImVector(0, 0, 0, 0), CImVector(0, 0, 0, 0), CImVector(255, 255, 255, 0), CImVector(128, 128, 128, 0) };
    CShaderEffect::SetFogParams(FOG_START, FOG_END, FOG_DENSITY, FOG_COLORS[look.blend]);
    CShaderEffect::SetFogEnabled(scene.fog && !(look.material & ModelFileMaterial::F_UNFOGGED));
    SetVertexConstants(10, { Extend(SUN_COLOR, 0.0f), Extend(AMBIENT, 0.0f), Extend(DirectionInView(SUN_DIRECTION), 0.0f) });
    SetGameLocalLights(scene.localLights);
    CShaderEffect::SetDiffuse(object.diffuse);
    CShaderEffect::SetEmissive(object.emissive);
    GxPrimVertexPtr(mesh.vertices, mesh.format);
    g_theGxDevicePtr->PrimIndexPtr(mesh.indices);

    std::array<C44Matrix, MODEL_BONES> bones;
    SetModelBones(bones, toWorld * s_view);
    GxBonePlace place;

    if (g_theGxDevicePtr->PlaceBones(place, bones.data(), MODEL_BONES)) {
        CGxBatch batch = { GxPrim_Triangles, 0, mesh.IndexCount(), 0, static_cast<uint16_t>(mesh.VertexCount() - 1) };
        const uint32_t firstBone = place.first + (look.influences ? 0 : SECTION_BONE);
        g_theGxDevicePtr->DrawBones(&batch, &firstBone, 1);
    }
}

using ModelMaterials = std::array<MaterialNumber, VARIATIONS>;

/** @return the program, with the record of a variation */
ModelProgram SetModelRecord(WorldRenderer& renderer, const ModelLook& look, uint32_t variation, GxVk::MaterialGpu& record) {
    const ModelPrograms& programs = MODEL_PROGRAMS[look.programs];
    ModelSurface surface;
    surface.shader = programs.shader;
    surface.textureCount = programs.textures;
    surface.secondCoordinates = programs.second;
    surface.blend = look.blend;
    surface.materialFlags = look.material;
    surface.boneInfluences = look.influences;

    for (uint32_t i = 0; i < 2; i++) {
        surface.textures[i] = WrapTextureWord(renderer.TextureWord(ModelTexture(look, i, variation)), look.wraps[i] & 1, look.wraps[i] & 2);
        surface.moves[i] = look.moves[i];
    }

    const std::optional<ModelProgram> program = SetModelMaterial(record, surface);
    s_refused |= !program;
    return program.value_or(ModelProgram());
}

ModelMaterials CreateModelMaterials(WorldRenderer& renderer, const ModelLook& look) {
    ModelMaterials materials;

    for (uint32_t i = 0; i < VARIATIONS; i++) {
        GxVk::MaterialGpu record = {};
        SetModelRecord(renderer, look, i, record);
        materials[i] = renderer.CreateMaterial(record);
    }

    return materials;
}

void DestroyModelMaterials(WorldRenderer& renderer, const ModelMaterials& materials) {
    for (const MaterialNumber material : materials) {
        renderer.DestroyMaterial(material);
    }
}

void DrawModelsWithOurs(const ModelLook& look, const Scene& scene, const ModelMaterials& materials, bool instanced) {
    static std::vector<GxVk::ObjectGpu> s_objects;
    static std::vector<GxVk::InstanceGpu> s_instances;
    WorldRenderer& renderer = *g_theGxDevicePtr->World();
    GxVk::MaterialGpu record = {};
    WorldDraw draw;
    const ModelProgram program = SetModelRecord(renderer, look, 0, record);
    draw.pipeline.formula = program.formula;
    draw.pipeline.unread = program.unread;
    std::array<uint32_t, VARIATIONS> lights;

    for (uint32_t i = 0; i < VARIATIONS; i++) {
        lights[i] = AddLight(renderer, ModelScene(look, i), scene.cameraSpace);
        s_refused |= !lights[i];
    }

    const uint32_t count = static_cast<uint32_t>(scene.objects.size());
    s_objects.assign(count, {});
    s_instances.resize(count);

    for (uint32_t i = 0; i < count; i++) {
        const ModelObject object = MakeModelObject(look, i);
        std::array<C44Matrix, MODEL_BONES> bones;
        SetModelBones(bones, scene.cameraSpace ? scene.objects[i] * s_view : scene.objects[i]);
        GxBonePlace place;
        s_refused |= !g_theGxDevicePtr->PlaceBones(place, bones.data(), MODEL_BONES);
        s_objects[i].firstBone = place.first + (look.influences ? 0 : SECTION_BONE);

        std::array<C4Vector, GXVK_MODEL_ROWS + 4> rows;
        uint32_t rowCount = GXVK_MODEL_ROWS;
        rows[0] = object.diffuse;
        rows[1] = Extend(C3Vector(object.emissive.x, object.emissive.y, object.emissive.z), object.alphaTest);

        for (uint32_t texture = 0; texture < 2; texture++) {
            if (record.flags >> (GXVK_MODEL_COORDINATES_SHIFT + texture * GXVK_MODEL_COORDINATES_BITS) & GXVK_MODEL_COORDINATES_MOVED) {
                const C44Matrix& matrix = object.textures[texture];
                rows[rowCount++] = Extend(C3Vector(matrix.a0, matrix.b0, matrix.c0), matrix.d0);
                rows[rowCount++] = Extend(C3Vector(matrix.a1, matrix.b1, matrix.c1), matrix.d1);
            }
        }

        s_instances[i] = { 0, lights[object.variation], materials[object.variation].value, renderer.AddParameters(std::span(rows).first(rowCount)) };
        s_refused |= !s_instances[i].parameters || !s_instances[i].material;
    }

    const uint32_t firstObject = renderer.AddObjects(s_objects);
    s_refused |= !firstObject;

    for (uint32_t i = 0; i < count; i++) {
        s_instances[i].object = firstObject + i;
    }

    const uint32_t firstInstance = renderer.AddInstances(s_instances);

    if (s_refused) {
        return;
    }

    draw.pipeline.vertices = scene.mesh->format;
    draw.pipeline.blend = look.scene.blend;
    draw.pipeline.shadow = look.scene.shadow != 0;
    draw.pipeline.depthTest = look.scene.depth;
    draw.pipeline.depthWrite = look.scene.depth;
    draw.pipeline.depthFunc = look.scene.depthFunc;
    draw.pipeline.culling = look.scene.culling;
    draw.vertices = scene.mesh->vertices;
    draw.indices = scene.mesh->indices;
    draw.indexCount = scene.mesh->IndexCount();
    draw.view = AddView(renderer, scene.cameraSpace);

    if (instanced) {
        renderer.DrawWorld(draw, firstInstance, count);
        return;
    }

    for (uint32_t i = 0; i < count; i++) {
        renderer.DrawWorld(draw, firstInstance + i, 1);
    }
}

void DrawModelsWithGame(const ModelLook& look, const Scene& scene) {
    for (uint32_t i = 0; i < scene.objects.size(); i++) {
        DrawModelWithGame(look, *scene.mesh, scene.objects[i], MakeModelObject(look, i));
    }
}

// ---- The pictures

/** Balls of several sizes, some through one another and some half out of the picture. */
std::vector<C44Matrix> PlaceBalls() {
    std::vector<C44Matrix> objects;

    for (uint32_t i = 0; i < 14; i++) {
        const float turn = static_cast<float>(i);
        C44Matrix object;
        object.Translate(C3Vector(5.0f + 1.3f * turn, 5.0f * sinf(turn * 2.4f), 3.0f * cosf(turn * 1.7f)));
        object.RotateAroundZ(turn * 0.7f);
        object.RotateAroundX(turn * 1.1f);
        object.Scale(0.8f + 0.15f * turn);
        objects.push_back(object);
    }

    return objects;
}

void Clear() {
    GxSceneClear(GxBufferBit_Color | GxBufferBit_Depth, CLEAR_COLOR);
}

/** @return whether something else than the background is on the picture */
bool ShowsSomething(const Image& image) {
    for (size_t i = 0; i + 4 <= image.pixels.size(); i += 4) {
        if (image.pixels[i] != CLEAR_COLOR.b || image.pixels[i + 1] != CLEAR_COLOR.g || image.pixels[i + 2] != CLEAR_COLOR.r) {
            return true;
        }
    }

    return false;
}

/** Prints how far our picture is from the game's, and writes both when that is too far. */
bool Compare(const char* name, bool cameraSpace, const Image& game, const Image& ours, const std::string& folder, uint32_t mostStrays = MOST_STRAYS) {
    ImageDifference result;
    Image difference;
    const bool drawn = !s_refused && ShowsSomething(game) && ImageCompare(game, ours, LARGEST_DIFFERENCE, 64, result, difference);
    const uint32_t strays = drawn && !cameraSpace ? ImageStrays(game, ours, LARGEST_DIFFERENCE) : 0;
    const bool alike = drawn && (cameraSpace ? result.largest <= LARGEST_DIFFERENCE : result.share <= LARGEST_EDGE_SHARE && strays <= mostStrays);

    if (!drawn) {
        printf("%-20s no picture\n", name);
    } else {
        printf("%-20s %-12s largest %3u, mean %.5f, %.5f%% of the pixels over %u", name, cameraSpace ? "camera space" : "world space", result.largest, result.mean, result.share * 100.0, LARGEST_DIFFERENCE);

        if (!cameraSpace) {
            printf(", %u of a color not around them", strays);
        }

        puts(alike ? "" : ": TOO DIFFERENT");
    }

    if (!alike) {
        const std::string path = folder + "\\formula-" + name + (cameraSpace ? "" : "-world");
        ImageWriteBmp((path + "-game.bmp").c_str(), game);
        ImageWriteBmp((path + "-ours.bmp").c_str(), ours);
        ImageWriteBmp((path + "-difference.bmp").c_str(), difference);
    }

    fflush(stdout);
    return alike;
}

bool ComparePictures(const Look& look, bool cameraSpace, const std::string& folder) {
    // Close to the outline of a ball what is reflected changes fast: with some detail, an edge that moves gives any color.
    Look seen = look;
    seen.smooth = IsNewer(look) && !cameraSpace;
    Scene scene = { seen, look.secondWithin ? &s_withinSphereForGame : IsNewer(look) ? &s_buildingSphereForGame : UsesModelProgram(look) ? &s_whiteSphere : &s_sphere, PlaceBalls(), cameraSpace };
    WorldRenderer& renderer = *g_theGxDevicePtr->World();
    Prepare();

    if (look.shadow) {
        DrawShadowMaps(*scene.mesh, scene.objects, look.comparedByHardware);
        Prepare();
    }

    Clear();
    DrawWithGame(scene);
    const Image game = ImageReadScreen();
    Prepare();
    Clear();

    if (IsNewer(look)) {
        scene.mesh = look.secondWithin ? &s_withinSphere : &s_buildingSphere;
    }

    const MaterialNumber material = CreateMaterial(renderer, seen);
    DrawWithOurs(scene, material, true);
    const Image ours = ImageReadScreen();
    renderer.DestroyMaterial(material);
    return Compare(look.name, cameraSpace, game, ours, folder);
}

/** One draw of ours has all the models, whatever differs between them. */
bool CompareModels(const ModelLook& given, bool cameraSpace, const std::string& folder) {
    ModelLook look = given;
    // As for the buildings.
    look.scene.smooth = !cameraSpace;
    const Scene scene = { look.scene, &s_modelSphere, PlaceBalls(), cameraSpace, &look };
    WorldRenderer& renderer = *g_theGxDevicePtr->World();
    Prepare();

    if (look.scene.shadow) {
        DrawShadowMaps(s_sphere, scene.objects, look.scene.comparedByHardware);
        Prepare();
    }

    Clear();
    DrawModelsWithGame(look, scene);
    const Image game = ImageReadScreen();
    Prepare();
    Clear();
    const ModelMaterials materials = CreateModelMaterials(renderer, look);
    DrawModelsWithOurs(look, scene, materials, true);
    const Image ours = ImageReadScreen();
    DestroyModelMaterials(renderer, materials);
    return Compare(look.name.c_str(), cameraSpace, game, ours, folder, look.scene.shadow ? MOST_MODEL_STRAYS : MOST_STRAYS);
}

/** Where the same models are drawn with both programs, one after the other. */
struct DepthView {
    C3Vector eye;
    C3Vector target;
    float fieldOfView;
    float nearest;
    float furthest;
};

/// No round numbers: those hide what is computed in another order.
const DepthView DEPTH_VIEWS[] = {
    { C3Vector(0.137f, -0.291f, 0.533f), C3Vector(11.317f, 0.773f, 0.119f), 1.1737f, 0.2137f, 911.73f },
    { C3Vector(-7.913f, 3.371f, 4.717f), C3Vector(9.173f, -0.619f, 0.271f), 0.8713f, 0.4391f, 317.19f },
    { C3Vector(13.379f, 21.113f, -2.957f), C3Vector(12.713f, 0.131f, 0.877f), 0.6133f, 0.1117f, 1777.7f },
    { C3Vector(4.219f, 0.457f, 13.691f), C3Vector(13.177f, 0.923f, -0.313f), 1.3171f, 0.7333f, 73.37f },
};

const uint32_t DEPTH_INFLUENCES[] = { 0, 1, 4 };

void SetDepthView(const DepthView& view) {
    C44Matrix projection;
    GxuXformCreateLookAtSgCompat(view.eye, view.target, C3Vector(0.0f, 0.0f, 1.0f), s_view);
    GxuXformCreateProjection_SG(view.fieldOfView, 16.0f / 9.0f, view.nearest, view.furthest, projection);
    GxXformSetProjection(projection);
    GxXformSetView(s_view);
}

/**
 * The layers of one model lie over one another and only pass a depth test that lets equal depths through: two programs that take
 * turns on them have to give the same depth, to the last bit. One draws the models in red, then the other in green where the
 * depth is equal.
 */
bool CompareDepths(uint32_t influences, bool gameFirst, const std::string& folder) {
    static const C3Vector RED(1.0f, 0.0f, 0.0f);
    static const C3Vector GREEN(0.0f, 1.0f, 0.0f);
    WorldRenderer& renderer = *g_theGxDevicePtr->World();
    size_t covered = 0;
    size_t missed = 0;

    for (const DepthView& view : DEPTH_VIEWS) {
        ModelLook look = { .name = "depth", .programs = FindPrograms("T1", "Opaque"), .influences = influences, .paint = &RED };
        look.scene.name = "depth";
        look.scene.rule = GXVK_LIGHT_NONE;
        ModelLook over = look;
        over.paint = &GREEN;
        over.scene.depthFunc = GxCmp_Equal;
        const Scene scene = { look.scene, &s_modelSphere, PlaceBalls(), true, &look };
        Prepare();
        SetDepthView(view);
        GxSceneClear(GxBufferBit_Color | GxBufferBit_Depth, CImVector(0, 0, 0, 255));
        const ModelMaterials materials = CreateModelMaterials(renderer, look);

        if (gameFirst) {
            DrawModelsWithGame(look, scene);
            DrawModelsWithOurs(over, scene, materials, true);
        } else {
            DrawModelsWithOurs(look, scene, materials, true);
            DrawModelsWithGame(over, scene);
        }

        const Image image = ImageReadScreen();
        DestroyModelMaterials(renderer, materials);
        const size_t missedBefore = missed;

        for (size_t i = 0; i + 4 <= image.pixels.size(); i += 4) {
            const bool red = image.pixels[i + 2] != 0;
            missed += red;
            covered += red || image.pixels[i + 1];
        }

        if (missed != missedBefore) {
            ImageWriteBmp((folder + "\\depth-" + std::to_string(influences) + (gameFirst ? "-ours-" : "-game-") + std::to_string(&view - DEPTH_VIEWS) + ".bmp").c_str(), image);
        }
    }

    printf("equal depths, %u bones, %-10s %zu of %zu pixels missed%s\n", influences, gameFirst ? "ours last" : "game last", missed, covered, missed || !covered || s_refused ? ": DIFFERENT" : "");
    fflush(stdout);
    return !missed && covered && !s_refused;
}

/** A picture of ours alone. */
Image DrawOurs(const Scene& scene) {
    WorldRenderer& renderer = *g_theGxDevicePtr->World();
    Prepare();
    Clear();
    const MaterialNumber material = CreateMaterial(renderer, scene.look);
    DrawWithOurs(scene, material, true);
    const Image image = ImageReadScreen();
    renderer.DestroyMaterial(material);
    return image;
}

/**
 * The light between inside and outside at its two ends, beside the light of each.
 *
 * @param inside  at the end where nothing comes from outside
 */
bool CompareBetween(const Look& look, bool inside, const std::string& folder) {
    Scene scene = { look, &s_betweenSpheres[inside], PlaceBalls(), false };
    Prepare();

    if (look.shadow) {
        DrawShadowMaps(*scene.mesh, scene.objects, look.comparedByHardware);
    }

    scene.look.rule = GXVK_LIGHT_ADDED;
    scene.look.inside = inside;
    // Inside, what does not move gives no shadow.
    scene.look.shadow = look.shadow && inside ? GXVK_SHADOW_NEAR : look.shadow;
    const Image alone = DrawOurs(scene);
    scene.look.rule = GXVK_LIGHT_BETWEEN;
    scene.look.inside = false;
    scene.look.shadow = look.shadow;
    return Compare((std::string(look.name) + (inside ? "-inside" : "-outside")).c_str(), true, alone, DrawOurs(scene), folder);
}

/** What a number of the newer buildings is made of, in the order of the file. */
struct NumberTextures {
    uint32_t shader;
    uint32_t count;
    /// The one that is read where the eye sees something reflected.
    uint32_t reflected = BUILDING_TEXTURES;
    /// Those it cannot be drawn without, a bit each. 0 for all.
    uint32_t needed = 0;
};

const NumberTextures NUMBER_TEXTURES[] = { { 3, 2, 1 }, { 5, 2, 1 }, { 6, 2 }, { 7, 3, 2 }, { 9, 2 }, { 11, 3, 1 }, { 12, 3, 1 }, { 13, 2 }, { 15, 2 }, { 18, 3 }, { 19, 2 }, { 20, 3 }, { 21, 2 }, { 23, 9, 0, 0x2 } };

NumberTextures TexturesOf(uint32_t shader) {
    const auto found = std::ranges::find(NUMBER_TEXTURES, shader, &NumberTextures::shader);
    return found != std::end(NUMBER_TEXTURES) ? *found : NumberTextures{ shader, 1 };
}

/** All that is drawn of a picture is what the processor computes, away from the edges. */
bool CompareReference(const Referenced& referenced, const std::string& folder) {
    const Look& look = referenced.look;
    const C44Matrix place;
    const Mesh& mesh = referenced.lamps ? s_lampPatches[referenced.lamps][referenced.black] : s_patch;
    const Scene scene = { look, referenced.colorless ? &s_colorlessPatch : &mesh, { place }, false };
    Prepare();

    if (look.allShadowed || look.insideShadowed) {
        CGxTex* color;
        CGxTex* depth;
        g_theGxDevicePtr->DeviceGetRenderTarget(GxBuffers_Color, color);
        g_theGxDevicePtr->DeviceGetRenderTarget(GxBuffers_Depth, depth);
        GxRenderTargetSet(GxBuffers_Color, s_shadowMaps[0][0], 0);
        GxRenderTargetSet(GxBuffers_Depth, nullptr, 0);
        GxSceneClear(GxBufferBit_Color, CImVector(0, 0, 0, 0));
        GxRenderTargetSet(GxBuffers_Color, color, 0);
        GxRenderTargetSet(GxBuffers_Depth, depth, 0);
    }

    Image ours = DrawOurs(scene);
    const NumberTextures number = TexturesOf(look.shader);
    const uint32_t needed = number.needed ? number.needed : (1u << number.count) - 1;
    ReferenceSurface surface;
    surface.shader = (look.textures & needed) == needed ? look.shader : 4;
    const C4Vector tint(TINT);
    surface.tint = C3Vector(tint.x, tint.y, tint.z);
    surface.opacity = static_cast<float>(ObjectColor(look, 0).a) / 255.0f;
    surface.blended = look.blend == GxBlend_Alpha;

    for (uint32_t i = 0; i < BUILDING_TEXTURES; i++) {
        if (look.textures & 1u << i) {
            surface.textures[i] = { s_buildingTextures[look.smooth].levels[i][0], TEXTURE_SIZE, look.wrapU || i == number.reflected, look.wrapV || i == number.reflected };
        }
    }

    ReferenceLight light;
    light.unlit = look.rule == GXVK_LIGHT_NONE;
    light.lamps = LampsOf(referenced.lamps);
    light.sunDirection = SUN_DIRECTION;
    light.sunColor = look.inside ? C3Vector(0.0f, 0.0f, 0.0f) : SUN_COLOR;
    light.ambient = look.inside ? AMBIENT_INSIDE : AMBIENT;
    light.ambientInside = AMBIENT_INSIDE;
    light.between = look.rule == GXVK_LIGHT_BETWEEN;
    light.emissive = look.emissive ? EMISSIVE : C3Vector(0.0f, 0.0f, 0.0f);
    light.shadowed = look.allShadowed;
    light.shadowedInside = look.insideShadowed;
    light.cutoff = CutoffPlane(look, false);
    light.shadowDirection = SHADOW_DIRECTION;
    light.fogStart = FOG_START;
    light.fogEnd = FOG_END;
    light.fogDensity = look.fog ? FOG_DENSITY : 0.0f;
    const C4Vector fogColor(FOG_COLOR);
    light.fogColor = C3Vector(fogColor.x, fogColor.y, fogColor.z);
    const C4Vector fogColorInside(FOG_COLOR_INSIDE);
    light.fogColorInside = C3Vector(fogColorInside.x, fogColorInside.y, fogColorInside.z);
    std::vector<ReferenceVertex> vertices;

    for (size_t i = 0; i < s_patch.buildingData.size(); i++) {
        const BuildingVertex& vertex = mesh.buildingData[i];
        const BuildingLayersVertex& layers = s_patch.layerData[i];
        ReferenceVertex reference = { vertex.position, vertex.normal, C4Vector(vertex.colors[0]), C4Vector(vertex.colors[1]).w, { vertex.texcoords[0], vertex.texcoords[1], layers.texcoords[0], layers.texcoords[1] },
            C4Vector(layers.weights) };

        if (referenced.colorless) {
            reference.light = Extend(C3Vector(0.0f, 0.0f, 0.0f), 1.0f);
            reference.layer = 1.0f;
        }

        vertices.push_back(reference);
    }

    ReferencePicture reference = DrawReference(surface, light, vertices, s_patch.indexData, s_view, g_theGxDevicePtr->m_projNative, CLEAR_COLOR, ours.width, ours.height);
    size_t known = 0;

    for (size_t i = 0; i < reference.known.size(); i++) {
        if (reference.known[i]) {
            known++;
        } else {
            std::copy_n(reference.image.pixels.begin() + static_cast<ptrdiff_t>(4 * i), 4, ours.pixels.begin() + static_cast<ptrdiff_t>(4 * i));
        }
    }

    // Else it would say nothing.
    if (known < reference.known.size() / 4) {
        printf("%-20s only %zu pixels to compare\n", look.name, known);
        return false;
    }

    return Compare(look.name, true, reference.image, ours, folder);
}

/**
 * A draw of the world between draws of the client, in one command buffer. In the picture to compare with, the game's program
 * draws all of it and every state is set for each part; in ours the client sets nothing again after the draw of the world.
 */
bool CompareMixed(const Mixed& mixed, const std::string& folder) {
    const std::vector<C44Matrix> balls = PlaceBalls();
    const std::span few = std::span(balls).subspan(3, 3);
    Scene world = { mixed.world, &s_smallSphere, {}, true };

    for (const C44Matrix& ball : balls) {
        C44Matrix object = ball;
        object.Translate(C3Vector(0.4f, 0.5f, -0.3f));
        world.objects.push_back(object);
    }

    const auto drawAfter = [&] {
        if (mixed.repeats) {
            DrawGameBatch(s_sphere);
        } else {
            DrawGameObjects(s_sphere, balls);
        }
    };
    const auto drawBefore = [&] {
        Prepare();
        Clear();
        SetGameLook(mixed.first, s_sphere);
        DrawGameObjects(s_sphere, balls);
        SetGameLook(mixed.client, s_sphere);
        DrawGameObjects(s_sphere, few);
    };

    drawBefore();
    DrawWithGame(world);
    SetGameLook(mixed.client, s_sphere);

    if (mixed.repeats) {
        DrawGameObjects(s_sphere, few.last(1));
    } else {
        drawAfter();
    }

    const Image game = ImageReadScreen();
    WorldRenderer& renderer = *g_theGxDevicePtr->World();
    const MaterialNumber material = CreateMaterial(renderer, mixed.world);
    world.mesh = &s_shiftedSphere;
    drawBefore();
    DrawWithOurs(world, material, true);
    drawAfter();
    const Image ours = ImageReadScreen();
    renderer.DestroyMaterial(material);
    // For what the client draws next.
    SetGameLook({}, s_sphere);
    return Compare(mixed.name, true, game, ours, folder);
}

// ---- The times

enum PROGRAM {
    PROGRAM_GAME,
    PROGRAM_OURS,
    PROGRAM_OURS_INSTANCED,
    PROGRAMS,
};

const char* const PROGRAM_NAMES[PROGRAMS] = { "game", "ours, a draw each", "ours, one draw" };

/// The frames of a program are in turns with those of the others, so that what else the computer does falls on all of them.
constexpr uint32_t TURNS = 5;
constexpr uint32_t TURN_FRAMES = 60;
/// At the start of a turn: the GPU still works for the program before.
constexpr uint32_t DROPPED_FRAMES = 10;

struct Times {
    std::vector<double> record;
    std::vector<double> frame;
    std::vector<double> gpu;
};

double Median(std::vector<double>& values) {
    if (values.empty()) {
        return 0.0;
    }

    std::sort(values.begin(), values.end());
    return values[values.size() / 2];
}

/** Many small objects: what a draw costs. */
Scene MakeDrawsScene(uint32_t draws) {
    Scene scene = { { .name = "draws", .fog = true }, &s_smallSphere, {}, false };
    const uint32_t columns = static_cast<uint32_t>(ceilf(sqrtf(static_cast<float>(draws) * 16.0f / 9.0f)));

    for (uint32_t i = 0; i < draws; i++) {
        C44Matrix object;
        const float across = static_cast<float>(i % columns) / static_cast<float>(columns) - 0.5f;
        const float up = static_cast<float>(i / columns) / static_cast<float>(columns) - 0.25f;
        object.Translate(C3Vector(20.0f, across * 22.0f, up * 22.0f));
        object.RotateAroundZ(static_cast<float>(i));
        object.Scale(8.0f / static_cast<float>(columns));
        scene.objects.push_back(object);
    }

    return scene;
}

/**
 * Few objects that each cover the picture: what a pixel costs.
 *
 * @param shadow  GXVK_SHADOW_*, 0 for none
 */
Scene MakePixelsScene(const char* name, uint32_t shadow) {
    Scene scene = { { .name = name, .fog = true, .blend = GxBlend_Alpha, .depth = false, .shadow = shadow }, &s_sphere, {}, false };

    for (uint32_t i = 0; i < 48; i++) {
        C44Matrix object;
        object.Translate(C3Vector(12.0f, 0.0f, 0.0f));
        object.RotateAroundZ(static_cast<float>(i));
        object.Scale(11.0f);
        scene.objects.push_back(object);
    }

    return scene;
}

/**
 * Few triangles that each cover the picture, one behind the other: what a pixel costs, without the vertices.
 *
 * @param nearFirst  each hides all that comes after it
 */
Scene MakeWallsScene(const char* name, EGxBlend blend, bool nearFirst) {
    Scene scene = { { .name = name, .fog = true, .blend = blend, .depth = blend == GxBlend_Opaque, .culling = 0 }, &s_wall, {}, false };

    for (uint32_t i = 0; i < 48; i++) {
        C44Matrix object;
        object.Translate(C3Vector(10.0f + 0.05f * static_cast<float>(nearFirst ? i : 47 - i), 0.0f, 0.0f));
        scene.objects.push_back(object);
    }

    return scene;
}

/** The triangles of MakeWallsScene with a surface of a newer building, all of them seen. */
Scene MakeBuildingScene(const char* name, uint32_t shader) {
    Scene scene = MakeWallsScene(name, GxBlend_Alpha, false);
    scene.look.rule = GXVK_LIGHT_ADDED;
    scene.look.shader = shader;
    scene.mesh = &s_buildingWall;
    return scene;
}

/** Those of the times: what a pixel of some costs, each its own way to mix the textures, then what a vertex does. */
const std::vector<ModelLook>& TimedModels() {
    static const std::vector<ModelLook> s_looks = [] {
        std::vector<ModelLook> looks;

        for (const auto& [name, vertices, pixels] : { std::array{ "walls-T1-Opaque", "T1", "Opaque" }, std::array{ "walls-T1-Mod", "T1", "Mod" }, std::array{ "walls-T1_T2-Mod_Mod2x", "T1_T2", "Mod_Mod2x" },
                 std::array{ "walls-T1_Env-Mod2xNA_Alpha", "T1_Env", "Opaque_Mod2xNA_Alpha" }, std::array{ "walls-T1_Env-AddAlpha", "T1_Env", "Opaque_AddAlpha" } }) {
            // The blend has them all seen.
            looks.push_back({ .name = name, .programs = FindPrograms(vertices, pixels), .blend = M2BLEND_ALPHA, .moves = { false, false }, .varied = false, .scene = { .fog = true, .blend = GxBlend_Alpha, .depth = false, .culling = 0 } });
        }

        looks.push_back(looks.front());
        looks.back().name = "walls-T1-Opaque-solid";
        looks.back().blend = M2BLEND_OPAQUE;
        looks.back().scene.blend = GxBlend_Opaque;
        looks.push_back(looks[3]);
        looks.back().name = "walls-T1_Env-Mod2xNA_Alpha-bands";
        looks.back().scene.shadow = GXVK_SHADOW_BANDS;

        for (const uint32_t influences : { 1, 4 }) {
            looks.push_back({ .name = influences == 1 ? "vertices-1-bone" : "vertices-4-bones", .programs = FindPrograms("T1", "Opaque"), .influences = influences, .moves = { false, false }, .varied = false, .scene = { .fog = true } });
        }

        for (ModelLook& look : looks) {
            look.scene.name = look.name.c_str();
        }

        return looks;
    }();
    return s_looks;
}

Scene MakeModelScene(const ModelLook& look) {
    const bool walls = look.name.starts_with("walls");
    Scene scene = walls ? MakeWallsScene("", GxBlend_Alpha, false) : MakeDrawsScene(1000);
    scene.look = look.scene;
    scene.mesh = walls ? &s_modelWall : &s_modelSphere;
    scene.model = &look;
    return scene;
}

/**
 * One frame of the times of a scene.
 *
 * @return whether it was the last
 */
bool TimeScene(const Scene& scene, uint32_t frame) {
    static std::array<Times, PROGRAMS> s_times;
    static MaterialNumber s_material;
    static ModelMaterials s_modelMaterials;
    static double s_start;
    const double start = ClockRealSeconds();

    if (frame == 0) {
        s_times = {};
        s_material = CreateMaterial(*g_theGxDevicePtr->World(), scene.look);
        s_modelMaterials = scene.model ? CreateModelMaterials(*g_theGxDevicePtr->World(), *scene.model) : ModelMaterials();

        // Not those of the scene, whose balls the camera is in.
        if (scene.look.shadow) {
            Prepare();
            DrawShadowMaps(s_sphere, PlaceBalls(), scene.look.comparedByHardware);
        }
    } else if ((frame - 1) % TURN_FRAMES >= DROPPED_FRAMES) {
        Times& times = s_times[(frame - 1) / TURN_FRAMES % PROGRAMS];
        times.frame.push_back(start - s_start);
#ifdef WOWDECOMP_DEBUG_FEATURES
        times.gpu.push_back(GxPerfCounter(GxPerf_GpuMicroseconds) * 0.000001);
#endif
    }

    if (frame == TURNS * PROGRAMS * TURN_FRAMES) {
        for (uint32_t i = 0; i < PROGRAMS; i++) {
            printf("%-16s %5zu objects  %-20s recorded in %7.4f ms, frame %7.4f ms, GPU %7.4f ms\n", scene.look.name, scene.objects.size(), PROGRAM_NAMES[i], Median(s_times[i].record) * 1000.0, Median(s_times[i].frame) * 1000.0,
                Median(s_times[i].gpu) * 1000.0);
        }

        fflush(stdout);
        g_theGxDevicePtr->World()->DestroyMaterial(s_material);
        DestroyModelMaterials(*g_theGxDevicePtr->World(), s_modelMaterials);
        return true;
    }

    s_start = start;
    Prepare();
    Clear();
    const uint32_t program = frame / TURN_FRAMES % PROGRAMS;
    const double before = ClockRealSeconds();

    if (scene.model && program == PROGRAM_GAME) {
        DrawModelsWithGame(*scene.model, scene);
    } else if (scene.model) {
        DrawModelsWithOurs(*scene.model, scene, s_modelMaterials, program == PROGRAM_OURS_INSTANCED);
    } else if (program == PROGRAM_GAME) {
        DrawWithGame(scene);
    } else {
        DrawWithOurs(scene, s_material, program == PROGRAM_OURS_INSTANCED);
    }

    if (frame % TURN_FRAMES >= DROPPED_FRAMES) {
        s_times[program].record.push_back(ClockRealSeconds() - before);
    }

    return false;
}

} // namespace

FORMULA_STATE FormulaPaint(uint32_t draws, const std::string& folder) {
    static uint32_t s_picture;
    static uint32_t s_modelPicture;
    static uint32_t s_depths;
    static uint32_t s_between;
    static uint32_t s_referenced;
    static uint32_t s_mixed;
    static uint32_t s_timed;
    static uint32_t s_frame;
    static bool s_alike = true;
    static std::vector<Scene> s_scenes;
    static const std::vector<ModelLook> s_modelLooks = MakeModelLooks();

    if (!s_texture) {
        if (!g_theGxDevicePtr->World() || !CreateResources()) {
            printf("the programs of the game or their resources are missing\n");
            return FORMULA_DIFFERENT;
        }

        s_scenes = { MakeDrawsScene(draws), MakePixelsScene("pixels", 0), MakeWallsScene("walls", GxBlend_Alpha, false),
            MakeWallsScene("walls-near-first", GxBlend_Opaque, true), MakeWallsScene("walls-far-first", GxBlend_Opaque, false), MakePixelsScene("pixels-near", GXVK_SHADOW_NEAR), MakePixelsScene("pixels-bands", GXVK_SHADOW_BANDS),
            MakePixelsScene("pixels-dynamic", GXVK_SHADOW_DYNAMIC_BANDS),
            // Where the game has no program, from 7 on, its times are those of its simplest one.
            MakeBuildingScene("walls-0", 0), MakeBuildingScene("walls-4", 4), MakeBuildingScene("walls-3", 3), MakeBuildingScene("walls-5", 5), MakeBuildingScene("walls-6", 6), MakeBuildingScene("walls-7", 7), MakeBuildingScene("walls-21", 21),
            MakeBuildingScene("walls-9", 9), MakeBuildingScene("walls-12", 12), MakeBuildingScene("walls-15", 15), MakeBuildingScene("walls-19", 19), MakeBuildingScene("walls-11", 11), MakeBuildingScene("walls-18", 18), MakeBuildingScene("walls-23", 23) };

        for (const ModelLook& look : TimedModels()) {
            s_scenes.push_back(MakeModelScene(look));
        }
    }

    if (s_picture < 2 * (std::size(LOOKS) + std::size(BUILDING_LOOKS))) {
        const uint32_t look = s_picture / 2;
        const bool cameraSpace = s_picture % 2 == 0;

        // Where a pixel has several samples, an edge of the world's space that moves by one of them gives it a mix the game has
        // nowhere around: only the camera's space says something then.
        if (cameraSpace || g_theGxDevicePtr->m_format.multisampleCount <= 1) {
            s_alike = ComparePictures(look < std::size(LOOKS) ? LOOKS[look] : BUILDING_LOOKS[look - std::size(LOOKS)], cameraSpace, folder) && s_alike;
        }

        s_picture++;
        return FORMULA_RUNNING;
    }

    if (s_modelPicture < 2 * s_modelLooks.size()) {
        const bool cameraSpace = s_modelPicture % 2 == 0;

        if (cameraSpace || g_theGxDevicePtr->m_format.multisampleCount <= 1) {
            s_alike = CompareModels(s_modelLooks[s_modelPicture / 2], cameraSpace, folder) && s_alike;
        }

        s_modelPicture++;
        return FORMULA_RUNNING;
    }

    if (s_depths < 2 * std::size(DEPTH_INFLUENCES)) {
        s_alike = CompareDepths(DEPTH_INFLUENCES[s_depths / 2], s_depths % 2 == 0, folder) && s_alike;
        s_depths++;
        return FORMULA_RUNNING;
    }

    if (s_between < 2 * std::size(BETWEEN_LOOKS)) {
        s_alike = CompareBetween(BETWEEN_LOOKS[s_between / 2], s_between % 2, folder) && s_alike;
        s_between++;
        return FORMULA_RUNNING;
    }

    if (s_referenced < std::size(REFERENCED)) {
        s_alike = CompareReference(REFERENCED[s_referenced++], folder) && s_alike;
        return FORMULA_RUNNING;
    }

    if (s_mixed < std::size(MIXED)) {
        s_alike = CompareMixed(MIXED[s_mixed++], folder) && s_alike;
        return FORMULA_RUNNING;
    }

    if (TimeScene(s_scenes[s_timed], s_frame++)) {
        s_frame = 0;
        s_timed++;
    }

    if (s_timed < s_scenes.size()) {
        return FORMULA_RUNNING;
    }

    return s_alike && !s_refused ? FORMULA_ALIKE : FORMULA_DIFFERENT;
}
