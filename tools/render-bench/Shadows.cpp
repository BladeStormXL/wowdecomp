#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <vector>
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/device/WorldRenderer.h"
#include "engine/graphics/device/world-programs/Formulas.h"
#include "engine/graphics/shader-effects/CShaderEffect.h"
#include "engine/graphics/shader-effects/ShaderEffectManager.h"
#include "engine/graphics/shader-effects/ShadowCache.h"
#include "engine/graphics/shader-effects/ShadowRecords.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/graphics/util/Gxu.h"
#include "engine/math/C2Vector.h"
#include "engine/math/CImVector.h"
#include "game/world/map/CMap.h"
#include "game/world/World.h"
#include "tools/render-bench/Image.h"
#include "tools/render-bench/Shadows.h"

namespace {

/** GxVBF_PNCT. */
struct Vertex {
    C3Vector position;
    C3Vector normal;
    CImVector color;
    C2Vector texcoord;
};

static_assert(sizeof(Vertex) == 36);

struct Ground {
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;
};

/** A square of ground around the camera. */
struct Field {
    float step;
    /// Without what is nearer than this, which the field before has.
    float hole;
};

/// The near one for the map of what moves and the first band, the far one for the two others.
const Field FIELDS[] = { { 0.75f, 0.0f }, { 5.0f, 45.0f } };
constexpr int32_t FIELD_CELLS = 120;
/// How far under the camera a floor is looked for: not over it, where a roof may be. The land is found at any height.
constexpr float FLOOR_DEPTH = 16.0f;

constexpr float PI = 3.14159265f;
/// Dark enough for no color to be cut at white, where a shadow would not show.
const C3Vector AMBIENT(0.2f, 0.2f, 0.25f);
const C3Vector SUN_COLOR(0.5f, 0.45f, 0.4f);
const CImVector CLEAR_COLOR(70, 40, 30, 255);
constexpr uint32_t LARGEST_DIFFERENCE = 1;
/// In another space than the game's, an edge of a triangle or of a texel of a map falls on the other side of a pixel here and there.
constexpr double LARGEST_EDGE_SHARE = 0.0005;
constexpr double LARGEST_STRAY_SHARE = 0.00002;
/// Of the pixels, for a picture that proves something.
constexpr double LEAST_SHADOW_SHARE = 0.0005;
/// The shadow takes more than this away, of 255, where there is one to see.
constexpr uint32_t LEAST_SHADOW = 4;

CGxPool* s_vertexPool;
CGxPool* s_indexPool;
CGxBuf* s_vertices;
CGxBuf* s_indices;
HTEXTURE s_white;

/** The highest floor under the height of the camera. */
bool FindGround(const C3Vector& camera, float x, float y, float& height) {
    const C3Vector middle(camera.x + x, camera.y + y, camera.z - 0.5f * FLOOR_DEPTH);
    const bool found = CMap::QueryHeight(middle, 0.5f * FLOOR_DEPTH, &height);
    height -= camera.z;
    return found;
}

/** The ground of the scene, from the camera. */
void AddField(const Field& field, const C3Vector& camera, Ground& ground) {
    static constexpr int32_t SIDE = FIELD_CELLS + 1;
    std::vector<float> heights(SIDE * SIDE);
    std::vector<bool> found(SIDE * SIDE);

    for (int32_t i = 0; i < SIDE * SIDE; i++) {
        found[i] = FindGround(camera, field.step * static_cast<float>(i / SIDE - FIELD_CELLS / 2), field.step * static_cast<float>(i % SIDE - FIELD_CELLS / 2), heights[i]);
    }

    const uint32_t first = static_cast<uint32_t>(ground.vertices.size());

    for (int32_t i = 0; i < SIDE * SIDE; i++) {
        const int32_t row = i / SIDE;
        const int32_t column = i % SIDE;
        const auto height = [&](int32_t r, int32_t c) { return heights[static_cast<size_t>(std::clamp(r, 0, FIELD_CELLS) * SIDE + std::clamp(c, 0, FIELD_CELLS))]; };
        C3Vector normal(height(row - 1, column) - height(row + 1, column), height(row, column - 1) - height(row, column + 1), 2.0f * field.step);
        normal.Normalize();
        const uint8_t shade = static_cast<uint8_t>(10 + (row * 7 + column * 13) % 40);
        ground.vertices.push_back({ C3Vector(field.step * static_cast<float>(row - FIELD_CELLS / 2), field.step * static_cast<float>(column - FIELD_CELLS / 2), heights[i]), normal,
            CImVector(shade, static_cast<uint8_t>(60 - shade), 30, 255), C2Vector(0.0f, 0.0f) });
    }

    for (int32_t row = 0; row < FIELD_CELLS; row++) {
        for (int32_t column = 0; column < FIELD_CELLS; column++) {
            const int32_t corner = row * SIDE + column;
            const float across = field.step * (fabsf(static_cast<float>(row - FIELD_CELLS / 2) + 0.5f) + 0.5f);
            const float along = field.step * (fabsf(static_cast<float>(column - FIELD_CELLS / 2) + 0.5f) + 0.5f);

            if (std::max(across, along) <= field.hole || !found[corner] || !found[corner + 1] || !found[corner + SIDE] || !found[corner + SIDE + 1]) {
                continue;
            }

            for (const int32_t offset : { 0, SIDE, 1, 1, SIDE, SIDE + 1 }) {
                ground.indices.push_back(static_cast<uint16_t>(first + static_cast<uint32_t>(corner + offset)));
            }
        }
    }
}

/** Balls that hang over the ground, for a shadow to fall on every side of something. */
void AddBalls(const C3Vector& camera, Ground& ground) {
    static constexpr uint32_t RINGS = 8;
    static constexpr uint32_t SECTORS = 12;
    static constexpr uint32_t BALLS = 60;

    for (uint32_t ball = 0; ball < BALLS; ball++) {
        const float turn = 2.4f * static_cast<float>(ball);
        const float distance = 4.0f + 0.05f * static_cast<float>(ball * ball);
        const float radius = 0.4f + 0.02f * distance;
        C3Vector center(distance * cosf(turn), distance * sinf(turn), 0.0f);
        float height = 0.0f;

        if (!FindGround(camera, center.x, center.y, height)) {
            continue;
        }

        center.z = height + radius * (0.5f + static_cast<float>(ball % 4));
        const uint32_t first = static_cast<uint32_t>(ground.vertices.size());

        for (uint32_t i = 0; i < (RINGS + 1) * (SECTORS + 1); i++) {
            const float down = PI * static_cast<float>(i / (SECTORS + 1)) / RINGS;
            const float around = 2.0f * PI * static_cast<float>(i % (SECTORS + 1)) / SECTORS;
            const C3Vector normal(sinf(down) * cosf(around), sinf(down) * sinf(around), cosf(down));
            ground.vertices.push_back({ center + normal * radius, normal, CImVector(45, 25, 20, 255), C2Vector(0.0f, 0.0f) });
        }

        for (uint32_t ring = 0; ring < RINGS; ring++) {
            for (uint32_t sector = 0; sector < SECTORS; sector++) {
                const uint32_t corner = first + ring * (SECTORS + 1) + sector;

                for (const uint32_t offset : { 0u, SECTORS + 1, 1u, 1u, SECTORS + 1, SECTORS + 2 }) {
                    ground.indices.push_back(static_cast<uint16_t>(corner + offset));
                }
            }
        }
    }
}

template<typename Item>
void Fill(EGxPoolTarget target, const std::vector<Item>& data, CGxPool*& pool, CGxBuf*& buffer) {
    // As much as 16 bits can name, and the triangles of it all: the same for every scene.
    static constexpr uint32_t VERTICES = 0x10000;
    const uint32_t most = target == GxPoolTarget_Vertex ? VERTICES : 8 * VERTICES;

    if (!buffer) {
        pool = g_theGxDevicePtr->PoolCreate(target, GxPoolUsage_Dynamic, static_cast<int32_t>(sizeof(Item) * most), GxPoolHintBit_Unk0, "RenderBench_Shadows");
        buffer = GxBufCreate(pool, sizeof(Item), most, 0);
    }

    GxBufData(buffer, data.data(), sizeof(Item) * data.size(), 0);
}

C3Vector DirectionInView(const C3Vector& direction, const C44Matrix& view) {
    return direction * view - C3Vector(0.0f, 0.0f, 0.0f) * view;
}

C3Vector SunDirection() {
    C3Vector direction(0.6f, 0.48f, -0.64f);
    direction.Normalize();
    return direction;
}

void SetVertexConstant(uint32_t index, const C3Vector& value) {
    const float values[4] = { value.x, value.y, value.z, 0.0f };
    GxShaderConstantsSet(GxSh_Vertex, index, values, 1);
}

void Clear() {
    GxRsSet(GxRs_DepthWrite, 1);
    GxSceneClear(GxBufferBit_Color | GxBufferBit_Depth, CLEAR_COLOR);
}

/** With the program of the game, given the shadow by the client as for a group of a building. */
void DrawWithGame(const Ground& ground, const C44Matrix& view, bool inside) {
    const C3Vector none(0.0f, 0.0f, 0.0f);
    GxRsSet(GxRs_BlendingMode, GxBlend_Opaque);
    GxRsSet(GxRs_DepthTest, 1);
    GxRsSet(GxRs_DepthWrite, 1);
    GxRsSet(GxRs_DepthFunc, GxCmp_LEqual);
    GxRsSet(GxRs_PolygonOffset, 0.0f);
    GxRsSet(GxRs_Culling, 0);
    GxRsSet(GxRs_Texture0, TextureGetGxTex(s_white, 1, nullptr));
    CShaderEffectManager::GetEffect("MapObjUDiffuse")->SetCurrent();
    CShaderEffect::SetAlphaRefDefault();
    CShadowCache::SetShadowMapGenericGlobal();
    CShadowCache::SetShadowMapGenericInterior(inside);
    const uint32_t shadow = CShadowCache::GetShadowValue();
    CShaderEffect::s_shadowValue = inside ? shadow != 0 : shadow;
    CShaderEffect::SetShaders(1 + 2 * 15 * std::min(CShaderEffect::s_shadowValue, 2u), CShaderEffect::SelectShadowShader());
    CShaderEffect::UpdateProjMatrix();
    CShaderEffect::SetTexMtx_Identity(0);
    CShaderEffect::SetFogEnabled(0);
    SetVertexConstant(10, AMBIENT);
    SetVertexConstant(11, SUN_COLOR);
    SetVertexConstant(12, DirectionInView(SunDirection(), view));
    CShaderEffect::SetDiffuse(C4Vector(CImVector(127, 127, 127, 255)));
    CShaderEffect::SetEmissive(C4Vector(CImVector(0, 0, 0, 0)));
    const C44Matrix worldView = C44Matrix(view).Transpose();
    GxShaderConstantsSet(GxSh_Vertex, 31, &worldView.a0, 4);
    GxPrimVertexPtr(s_vertices, GxVBF_PNCT);
    g_theGxDevicePtr->PrimIndexPtr(s_indices);
    CGxBatch batch = { GxPrim_Triangles, 0, static_cast<uint32_t>(ground.indices.size()), 0, static_cast<uint16_t>(ground.vertices.size() - 1) };
    GxDraw(&batch, 1);
}

/**
 * With ours.
 *
 * @param place  where the ground is in the space our draw is in
 * @param view  from that space to the one of the camera
 * @param shadow  a number of AddShadowRecords
 */
bool DrawWithOurs(const Ground& ground, const C44Matrix& place, const C44Matrix& view, uint32_t shadow) {
    WorldRenderer& renderer = *g_theGxDevicePtr->World();
    const auto set = [](GxVk::float3& target, const C3Vector& value) { std::copy_n(&value.x, 3, target); };

    GxVk::ViewGpu camera = {};
    const C44Matrix clip = view * g_theGxDevicePtr->m_projNative;
    std::copy_n(&clip.a0, std::size(camera.viewProjection), camera.viewProjection);
    SetRows(camera.toView, view);

    GxVk::LightGpu light = {};
    light.rule = GXVK_LIGHT_ADDED;
    light.shadow = shadow;
    set(light.sunDirection, DirectionInView(SunDirection(), place));
    set(light.sunColor, SUN_COLOR);
    set(light.ambient, AMBIENT);
    light.fogOffset = 1.0f;
    light.fogDensity = 1.0f;

    GxVk::ObjectGpu object = {};
    SetRows(object.toWorld, place);
    object.scale = 1.0f;
    object.color = UINT32_MAX;

    const MaterialNumber material = renderer.CreateMaterial({});
    const GxVk::InstanceGpu instance = { renderer.AddObjects({ &object, 1 }), renderer.AddLight(light, {}), material.value, 0 };
    WorldDraw draw;
    draw.pipeline.formula = GXVK_FORMULA_BUILDING_DIFFUSE;
    draw.pipeline.vertices = GxVBF_PNCT;
    draw.pipeline.shadow = shadow != 0;
    draw.pipeline.culling = 0;
    draw.vertices = s_vertices;
    draw.indices = s_indices;
    draw.indexCount = static_cast<uint32_t>(ground.indices.size());
    draw.view = renderer.AddView(camera);
    const uint32_t number = renderer.AddInstances({ &instance, 1 });
    renderer.DrawWorld(draw, number, 1);
    renderer.DestroyMaterial(material);
    return instance.object && instance.light && instance.material && draw.view && number;
}

/** @return the share of the pixels a shadow darkens */
double ShadowShare(const Image& shadowed, const Image& bare) {
    ImageDifference result;
    Image difference;
    return ImageCompare(shadowed, bare, LEAST_SHADOW, 1, result, difference) ? result.share : 0.0;
}

/// Over all the scenes: whether the setting has shadows, and whether one was seen outside and inside.
bool s_wanted;
bool s_shadowed[2];

} // namespace

bool ShadowsCompare(const std::string& scene, const std::string& folder) {
    if (!g_theGxDevicePtr->World() || !CShaderEffectManager::GetEffect("MapObjUDiffuse")) {
        printf("%s: the program of the game is missing\n", scene.c_str());
        return false;
    }

    const C3Vector camera = CWorldScene::s_activeWorldView;
    Ground ground;

    for (const Field& field : FIELDS) {
        AddField(field, camera, ground);
    }

    AddBalls(camera, ground);

    if (ground.indices.empty()) {
        printf("%s: no ground around the camera\n", scene.c_str());
        return false;
    }

    if (!s_white) {
        s_white = TextureCreateSolid(CImVector(255, 255, 255, 255));
    }

    Fill(GxPoolTarget_Vertex, ground.vertices, s_vertexPool, s_vertices);
    Fill(GxPoolTarget_Index, ground.indices, s_indexPool, s_indices);

    // Over the height of the viewer, where hardly anything is in a shadow, there is none inside. Both programs get this height at
    // the ground instead, whose shadows are then cut in half.
    const C4Vector cutoff = CShadowCache::s_cutoffPlane;
    float under = 0.0f;
    FindGround(camera, 0.0f, 0.0f, under);
    CShadowCache::s_cutoffPlane.w += 0.5f - under;

    C44Matrix view;
    GxXformView(view);
    // A space that is neither the camera's nor the client's: whatever the caller's is, the records follow.
    C44Matrix place;
    place.Translate(C3Vector(30.0f, -20.0f, 7.0f));
    place.RotateAroundZ(0.7f);
    place.RotateAroundX(0.3f);
    const C44Matrix placeView = C44Matrix(place).Inverse(place.Determinant()) * view;

    WorldRenderer& renderer = *g_theGxDevicePtr->World();
    // The very numbers the game's program computes with, then those of the other space.
    const ShadowNumbers same = AddShadowRecords(renderer, C44Matrix());
    const ShadowNumbers moved = AddShadowRecords(renderer, placeView);
    const bool wanted = CShadowCache::GetShadowValue() != 0;
    s_wanted |= wanted;
    bool alike = wanted ? same.outside && same.inside && moved.outside && moved.inside : !same.outside && !same.inside;
    double shares[2];

    for (const bool inside : { false, true }) {
        Clear();
        DrawWithGame(ground, view, inside);
        const Image game = ImageReadScreen();
        Clear();
        alike &= DrawWithOurs(ground, view, C44Matrix(), 0);
        shares[inside] = ShadowShare(game, ImageReadScreen());
        const bool shadowed = shares[inside] >= LEAST_SHADOW_SHARE;
        s_shadowed[inside] |= shadowed;

        for (const bool other : { false, true }) {
            const ShadowNumbers& numbers = other ? moved : same;
            Clear();
            alike &= DrawWithOurs(ground, other ? place : view, other ? placeView : C44Matrix(), inside ? numbers.inside : numbers.outside);
            const Image ours = ImageReadScreen();
            ImageDifference result;
            Image difference;
            const bool compared = ImageCompare(game, ours, LARGEST_DIFFERENCE, 64, result, difference);
            const double strays = compared ? static_cast<double>(ImageStrays(game, ours, LARGEST_DIFFERENCE)) / (static_cast<double>(game.width) * game.height) : 1.0;
            const bool right = compared && (other ? result.share <= LARGEST_EDGE_SHARE && strays <= LARGEST_STRAY_SHARE : result.largest <= LARGEST_DIFFERENCE);
            printf("%-14s %-7s %-12s shadow on %5.2f%%, largest %3u, mean %.5f, %.5f%% of the pixels over %u, %.5f%% of a color not around them%s%s\n", scene.c_str(), inside ? "inside" : "outside", other ? "other space" : "camera space",
                shares[inside] * 100.0, result.largest, result.mean, result.share * 100.0, LARGEST_DIFFERENCE, strays * 100.0, right ? "" : ": TOO DIFFERENT",
                wanted && !shadowed ? ": no shadow here, proves nothing" : "");
            alike &= right;

            if (!right) {
                const std::string path = folder + "\\shadows-" + scene + (inside ? "-inside" : "-outside") + (other ? "-other" : "");
                ImageWriteBmp((path + "-game.bmp").c_str(), game);
                ImageWriteBmp((path + "-ours.bmp").c_str(), ours);
                ImageWriteBmp((path + "-difference.bmp").c_str(), difference);
            }
        }
    }

    CShadowCache::s_cutoffPlane = cutoff;

    // While the maps wait to be made again there is no shadow. The next frame makes them.
    CShadowCache::SetShadowMode(CShadowCache::s_shadowMode);
    const ShadowNumbers waiting = AddShadowRecords(renderer, view);

    if (waiting.outside || waiting.inside) {
        printf("%s: a shadow of maps that are to be made again\n", scene.c_str());
        alike = false;
    }

    fflush(stdout);
    return alike;
}

bool ShadowsProved() {
    if (!s_wanted) {
        printf("the setting of this run has no shadow\n");
        return true;
    }

    for (const bool inside : { false, true }) {
        if (!s_shadowed[inside]) {
            printf("no scene of this run has a shadow %s: nothing is proven there\n", inside ? "inside" : "outside");
        }
    }

    return s_shadowed[0] && s_shadowed[1];
}
