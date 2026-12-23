#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <span>
#include <vector>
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

struct Mesh {
    CGxBuf* vertices = nullptr;
    CGxBuf* indices = nullptr;
    std::vector<Vertex> vertexData;
    std::vector<uint16_t> indexData;
    /// What comes before the triangles.
    uint32_t firstIndex = 0;
    int32_t firstVertex = 0;

    uint32_t IndexCount() const { return static_cast<uint32_t>(this->indexData.size()) - this->firstIndex; }
};

struct LocalLight {
    C3Vector position;
    C3Vector color;
    float constant;
    float linear;
    float quadratic;
};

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

/** What both programs are given for a picture. */
struct Scene {
    Look look;
    const Mesh* mesh;
    std::vector<C44Matrix> objects;
    /// Our view and our objects are in the camera's space, as the game's program has them: the two then compute the same
    /// positions to the last bit. Else they are in the world, as the renderer will have them, and an edge may move.
    bool cameraSpace;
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
/// The small one again, behind triangles and vertices that are not to be drawn.
Mesh s_shiftedSphere;

using TextureLevel = std::vector<CImVector>;
std::vector<TextureLevel> s_levels;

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

    for (uint32_t size = TEXTURE_SIZE; ; size /= 2) {
        s_levels.push_back(level);

        if (size == 1) {
            return;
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

void UpdateTexture(EGxTexCommand command, uint32_t width, uint32_t height, uint32_t depth, uint32_t mipLevel, void* userArg, uint32_t& texelStrideInBytes, const void*& texels) {
    if (command == GxTex_Latch) {
        texelStrideInBytes = width * sizeof(CImVector);
        texels = s_levels[mipLevel].data();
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
    mesh.vertices = CreateBuffer(GxPoolTarget_Vertex, usage, mesh.vertexData);
    mesh.indices = CreateBuffer(GxPoolTarget_Index, usage, mesh.indexData);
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

bool CreateResources() {
    MakeTextureLevels();
    // Sampled as the client's settings have the world's textures sampled, which is how the records name theirs.
    const CGxTexFlags flags(GxTex_Anisotropic, 1, 1, 0, 0, 0, 16);

    if (!GxTexCreate(TEXTURE_SIZE, TEXTURE_SIZE, GxTex_Argb8888, flags, nullptr, UpdateTexture, s_texture)) {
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
    return CreateShadowMaps() && CShaderEffectManager::GetEffect("MapObjDiffuse") && CShaderEffectManager::GetEffect("MapObjUDiffuse");
}

// ---- The camera

C44Matrix s_view;

/** Before each picture. */
void Prepare() {
    for (const Mesh* mesh : { &s_sphere, &s_whiteSphere, &s_smallSphere, &s_shiftedSphere, &s_wall }) {
        FillBuffer(mesh->vertices, mesh->vertexData);
        FillBuffer(mesh->indices, mesh->indexData);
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
    CGxBatch batch = { GxPrim_Triangles, 0, mesh.IndexCount(), 0, static_cast<uint16_t>(mesh.vertexData.size() - 1) };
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
    GxPrimVertexPtr(mesh.vertices, GxVBF_PNCT);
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

/** Those of a building have no color of the object. The one that adds the vertex colors has a constant in the place of a tint. */
bool UsesModelProgram(const Look& look) {
    return look.colored && look.rule != GXVK_LIGHT_ADDED;
}

CImVector ObjectColor(const Look& look, size_t object) {
    CImVector color = look.colored ? OBJECT_COLORS[object % std::size(OBJECT_COLORS)] : CImVector(255, 255, 255, 255);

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
    GxRsSet(GxRs_Texture0, s_texture);

    const bool model = UsesModelProgram(look);
    CShaderEffect* effect = model ? s_modelEffect : CShaderEffectManager::GetEffect(look.rule == GXVK_LIGHT_ADDED ? "MapObjUDiffuse" : "MapObjDiffuse");
    effect->SetCurrent();
    CShaderEffect::SetAlphaRefDefault();
    SetGameShadow(look);
    CShaderEffect::SetShaders((lit ? 1 : 0) + 2 * (look.localLights + 15 * std::min(look.shadow, 2u)), CShaderEffect::SelectShadowShader());
    CShaderEffect::UpdateProjMatrix();
    CShaderEffect::SetTexMtx_Identity(0);
    CShaderEffect::SetFogParams(FOG_START, FOG_END, FOG_DENSITY, FOG_COLOR);
    CShaderEffect::SetFogEnabled(look.fog);

    // The two programs have the sun and the ambient light in each other's place.
    SetVertexConstants(9, { Extend(AMBIENT, 0.0f), Extend(model ? SUN_COLOR : AMBIENT, 0.0f), Extend(model ? AMBIENT : SUN_COLOR, 0.0f), Extend(DirectionInView(SUN_DIRECTION), 0.0f) });
    CShaderEffect::SetDiffuse(C4Vector(CImVector(127, 127, 127, 255)));
    CShaderEffect::SetEmissive(Extend(look.emissive ? EMISSIVE : C3Vector(0.0f, 0.0f, 0.0f), 0.0f));
    SetGameLocalLights(look.localLights);

    GxPrimVertexPtr(mesh.vertices, GxVBF_PNCT);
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

uint32_t AddLight(WorldRenderer& renderer, const Look& look, bool cameraSpace) {
    GxVk::LightGpu light = {};
    light.shadow = look.shadow ? AddShadow(renderer, look, cameraSpace) : 0;
    s_refused |= look.shadow && !light.shadow;
    light.rule = look.rule;
    Set(light.sunDirection, cameraSpace ? DirectionInView(SUN_DIRECTION) : SUN_DIRECTION);
    Set(light.sunColor, SUN_COLOR);

    for (GxVk::float4& ambient : light.ambient) {
        ambient[0] = AMBIENT.x;
        ambient[1] = AMBIENT.y;
        ambient[2] = AMBIENT.z;
    }

    const C4Vector fogColor(FOG_COLOR);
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

MaterialNumber CreateMaterial(WorldRenderer& renderer, const Look& look) {
    GxVk::MaterialGpu material = {};
    material.flags = look.cutout ? GXVK_MATERIAL_CUTOUT : 0;
    material.alphaTest = (look.cutout ? CUTOUT_ALPHA : static_cast<float>(CGxDevice::s_alphaRef[look.blend])) / 255.0f;
    material.textures[0] = renderer.TextureWord(s_texture);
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
    draw.pipeline.formula = GXVK_FORMULA_BUILDING_DIFFUSE;
    draw.pipeline.vertices = GxVBF_PNCT;
    draw.pipeline.blend = look.blend;
    draw.pipeline.shadow = look.shadow || look.looksForShadow;
    draw.pipeline.depthTest = look.depth;
    draw.pipeline.depthWrite = look.depth;
    draw.pipeline.depthFunc = look.depthFunc;
    draw.pipeline.culling = look.culling;
    draw.blendFactor = static_cast<float>(look.factor) / 255.0f;
    draw.vertices = scene.mesh->vertices;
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

Image ReadImage() {
    CRect window = { 0.0f, 0.0f, 0.0f, 0.0f };
    g_theGxDevicePtr->CapsWindowSize(window);
    CiRect rect;
    rect.minX = 0;
    rect.minY = 0;
    rect.maxX = static_cast<int32_t>(window.maxX - window.minX);
    rect.maxY = static_cast<int32_t>(window.maxY - window.minY);
    TSGrowableArray<CImVector> pixels;
    GxReadPixels(rect, pixels);

    Image image;
    image.width = static_cast<uint32_t>(rect.maxX);
    image.height = static_cast<uint32_t>(rect.maxY);
    image.pixels.reserve(static_cast<size_t>(image.width) * image.height * 4);

    for (uint32_t i = 0; i < pixels.Count(); i++) {
        const CImVector& pixel = pixels[i];
        image.pixels.insert(image.pixels.end(), { pixel.b, pixel.g, pixel.r, pixel.a });
    }

    return image;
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

/**
 * Counts the pixels that are not on an edge that moved: further apart than they may be, and of a color the game's picture has
 * nowhere among the 9 pixels around.
 */
uint32_t CountStrays(const Image& game, const Image& ours) {
    const int32_t width = static_cast<int32_t>(game.width);
    const int32_t height = static_cast<int32_t>(game.height);
    const int32_t apart = LARGEST_DIFFERENCE;
    const auto color = [&](const Image& image, int32_t x, int32_t y, int32_t channel) { return static_cast<int32_t>(image.pixels[static_cast<size_t>(y * width + x) * 4 + static_cast<size_t>(channel)]); };
    uint32_t strays = 0;

    for (int32_t y = 0; y < height; y++) {
        for (int32_t x = 0; x < width; x++) {
            bool differs = false;
            bool found = true;

            for (int32_t channel = 0; channel < 3; channel++) {
                differs |= abs(color(game, x, y, channel) - color(ours, x, y, channel)) > apart;
            }

            for (int32_t channel = 0; differs && channel < 3; channel++) {
                int32_t least = 255;
                int32_t most = 0;

                for (int32_t row = std::max(y - 1, 0); row <= std::min(y + 1, height - 1); row++) {
                    for (int32_t column = std::max(x - 1, 0); column <= std::min(x + 1, width - 1); column++) {
                        least = std::min(least, color(game, column, row, channel));
                        most = std::max(most, color(game, column, row, channel));
                    }
                }

                const int32_t value = color(ours, x, y, channel);
                found &= value >= least - apart && value <= most + apart;
            }

            strays += differs && !found;
        }
    }

    return strays;
}

/** Prints how far our picture is from the game's, and writes both when that is too far. */
bool Compare(const char* name, bool cameraSpace, const Image& game, const Image& ours, const std::string& folder) {
    ImageDifference result;
    Image difference;
    const bool drawn = !s_refused && ShowsSomething(game) && ImageCompare(game, ours, LARGEST_DIFFERENCE, 64, result, difference);
    const uint32_t strays = drawn && !cameraSpace ? CountStrays(game, ours) : 0;
    const bool alike = drawn && (cameraSpace ? result.largest <= LARGEST_DIFFERENCE : result.share <= LARGEST_EDGE_SHARE && strays <= MOST_STRAYS);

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
    const Scene scene = { look, UsesModelProgram(look) ? &s_whiteSphere : &s_sphere, PlaceBalls(), cameraSpace };
    WorldRenderer& renderer = *g_theGxDevicePtr->World();
    Prepare();

    if (look.shadow) {
        DrawShadowMaps(*scene.mesh, scene.objects, look.comparedByHardware);
        Prepare();
    }

    Clear();
    DrawWithGame(scene);
    const Image game = ReadImage();
    Prepare();
    Clear();
    const MaterialNumber material = CreateMaterial(renderer, look);
    DrawWithOurs(scene, material, true);
    const Image ours = ReadImage();
    renderer.DestroyMaterial(material);
    return Compare(look.name, cameraSpace, game, ours, folder);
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

    const Image game = ReadImage();
    WorldRenderer& renderer = *g_theGxDevicePtr->World();
    const MaterialNumber material = CreateMaterial(renderer, mixed.world);
    world.mesh = &s_shiftedSphere;
    drawBefore();
    DrawWithOurs(world, material, true);
    drawAfter();
    const Image ours = ReadImage();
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

/**
 * One frame of the times of a scene.
 *
 * @return whether it was the last
 */
bool TimeScene(const Scene& scene, uint32_t frame) {
    static std::array<Times, PROGRAMS> s_times;
    static MaterialNumber s_material;
    static double s_start;
    const double start = ClockRealSeconds();

    if (frame == 0) {
        s_times = {};
        s_material = CreateMaterial(*g_theGxDevicePtr->World(), scene.look);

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
        return true;
    }

    s_start = start;
    Prepare();
    Clear();
    const uint32_t program = frame / TURN_FRAMES % PROGRAMS;
    const double before = ClockRealSeconds();

    if (program == PROGRAM_GAME) {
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
    static uint32_t s_mixed;
    static uint32_t s_timed;
    static uint32_t s_frame;
    static bool s_alike = true;
    static std::vector<Scene> s_scenes;

    if (!s_texture) {
        if (!g_theGxDevicePtr->World() || !CreateResources()) {
            printf("the programs of the game or their resources are missing\n");
            return FORMULA_DIFFERENT;
        }

        s_scenes = { MakeDrawsScene(draws), MakePixelsScene("pixels", 0), MakeWallsScene("walls", GxBlend_Alpha, false),
            MakeWallsScene("walls-near-first", GxBlend_Opaque, true), MakeWallsScene("walls-far-first", GxBlend_Opaque, false), MakePixelsScene("pixels-near", GXVK_SHADOW_NEAR), MakePixelsScene("pixels-bands", GXVK_SHADOW_BANDS),
            MakePixelsScene("pixels-dynamic", GXVK_SHADOW_DYNAMIC_BANDS) };
    }

    if (s_picture < 2 * std::size(LOOKS)) {
        const bool cameraSpace = s_picture % 2 == 0;

        // Where a pixel has several samples, an edge of the world's space that moves by one of them gives it a mix the game has
        // nowhere around: only the camera's space says something then.
        if (cameraSpace || g_theGxDevicePtr->m_format.multisampleCount <= 1) {
            s_alike = ComparePictures(LOOKS[s_picture / 2], cameraSpace, folder) && s_alike;
        }

        s_picture++;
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
