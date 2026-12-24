#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <iterator>
#include <memory>
#include <string>
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/device/vulkan/CGxDeviceVulkan.h"
#include "engine/graphics/util/Gxu.h"
#include "engine/math/C2Vector.h"
#include "engine/math/CImVector.h"
#include "engine/math/geometry/CRect.h"
#include "engine/math/geometry/CiRect.h"
#include "engine/models/ModelGeometry.h"
#include "tools/render-bench/Device.h"

namespace {

bool s_right = true;

void Expect(bool condition, const std::string& what) {
    printf("%s: %s\n", condition ? "ok" : "WRONG", what.c_str());
    fflush(stdout);
    s_right = s_right && condition;
}

const CImVector BEHIND = { 0x00, 0x00, 0xFF, 0xFF };
const CImVector FRONT = { 0xFF, 0x00, 0x00, 0xFF };

/** One pixel a unit from the top left, and the depth of a vertex is the one in the depth buffer. */
CiRect OpenPicture() {
    CRect window = { 0.0f, 0.0f, 0.0f, 0.0f };
    g_theGxDevicePtr->CapsWindowSize(window);
    CiRect rect;
    rect.minX = 0;
    rect.minY = 0;
    rect.maxX = static_cast<int32_t>(window.maxX - window.minX);
    rect.maxY = static_cast<int32_t>(window.maxY - window.minY);

    C44Matrix projection;
    GxuXformCreateOrtho(0.0f, static_cast<float>(rect.maxX), static_cast<float>(rect.maxY), 0.0f, 0.0f, 1.0f, projection);
    GxXformSetViewport(0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f);
    GxXformSetProjection(projection);
    GxXformSetView(C44Matrix());
    GxSceneClear(GxBufferBit_Color | GxBufferBit_Depth, { 0x40, 0x40, 0x40, 0xFF });
    g_theGxDevicePtr->RsPush();
    GxRsSet(GxRs_Lighting, 0);
    GxRsSet(GxRs_Fog, 0);
    GxRsSet(GxRs_BlendingMode, GxBlend_Opaque);
    GxRsSet(GxRs_DepthTest, 1);
    GxRsSet(GxRs_DepthWrite, 1);
    GxRsSet(GxRs_Culling, 0);
    return rect;
}

void DrawRectangle(float x, float y, float width, float height, float depth, const CImVector& color) {
    static const uint16_t INDICES[4] = { 0, 1, 2, 3 };
    const C3Vector vertices[4] = { { x, y, depth }, { x, y + height, depth }, { x + width, y, depth }, { x + width, y + height, depth } };
    GxPrimLockVertexPtrs(4, vertices, sizeof(C3Vector), nullptr, 0, &color, 0, nullptr, 0, nullptr, 0, nullptr, 0);
    GxDrawLockedElements(GxPrim_TriangleStrip, 4, INDICES);
    GxPrimUnlockVertexPtrs();
}

// ---- Depth bias

/// The bias of the footprints of the game.
constexpr float BIAS = 0.125f * 0.0039063096f;
/// The game's view of the world has 0.5 at 0.4 from the camera.
constexpr float DEPTHS[] = { 0.05f, 0.2f, 0.3f, 0.45f, 0.51f, 0.6f, 0.75f, 0.9f, 0.99f };
/// How far behind a surface another is, in biases.
constexpr float GAPS[] = { 0.0f, 0.9f, 1.1f, 2.1f };
constexpr float CELL = 32.0f;

void CheckDepthBias() {
    const GxVk::Context& context = static_cast<CGxDeviceVulkan*>(g_theGxDevicePtr)->m_vk;
    const bool exact = context.m_features.exactDepthBias;
    const bool floats = context.m_depthFormat == VK_FORMAT_D32_SFLOAT_S8_UINT;
    CiRect rect = OpenPicture();

    for (uint32_t row = 0; row < std::size(GAPS); row++) {
        for (uint32_t column = 0; column < std::size(DEPTHS); column++) {
            const float x = static_cast<float>(column) * CELL;
            const float y = static_cast<float>(row) * CELL;
            GxRsSet(GxRs_PolygonOffset, 0.0f);
            DrawRectangle(x, y, CELL, CELL, DEPTHS[column], FRONT);
            GxRsSet(GxRs_PolygonOffset, BIAS);
            DrawRectangle(x, y, CELL, CELL, DEPTHS[column] + GAPS[row] * BIAS, BEHIND);
        }
    }

    g_theGxDevicePtr->RsPop();
    TSGrowableArray<CImVector> pixels;
    GxReadPixels(rect, pixels);

    if (pixels.Count() != static_cast<uint32_t>(rect.maxX * rect.maxY)) {
        Expect(false, "the device gives a picture");
        return;
    }

    for (uint32_t row = 0; row < std::size(GAPS); row++) {
        for (uint32_t column = 0; column < std::size(DEPTHS); column++) {
            const uint32_t x = static_cast<uint32_t>((static_cast<float>(column) + 0.5f) * CELL);
            const uint32_t y = static_cast<uint32_t>((static_cast<float>(row) + 0.5f) * CELL);
            const CImVector& pixel = pixels[y * static_cast<uint32_t>(rect.maxX) + x];
            const bool shows = pixel.r > pixel.b;
            const bool should = GAPS[row] < 1.0f;
            char text[96];
            snprintf(text, sizeof(text), "at depth %.2f, a surface %.1f biases behind %s", DEPTHS[column], GAPS[row], shows ? "shows" : "is hidden");
            // What Vulkan allows without VK_EXT_depth_bias_control, and only then: steps that get shorter under 0.5 in a depth
            // buffer of floats, and are up to twice as long in the others.
            const bool shorter = floats && DEPTHS[column] < 0.5f && should && !shows && GAPS[row] > 0.0f;
            const bool longer = !floats && !should && shows && GAPS[row] < 2.0f;

            if (!exact && (shorter || longer)) {
                printf("inexact: %s\n", text);
            } else {
                Expect(shows == should, text);
            }
        }
    }
}

// ---- The buffers of a model

/// A model is two squares of this side, that far apart.
constexpr float SQUARE = 16.0f;
constexpr float APART = 64.0f;
constexpr float ROW = 24.0f;

uint32_t PoolCount() {
    uint32_t count = 0;

    for (CGxPool* pool = g_theGxDevicePtr->m_poolList.Head(); pool; pool = g_theGxDevicePtr->m_poolList.Next(pool)) {
        count++;
    }

    return count;
}

/// @param from  where the first square starts, on the left
std::unique_ptr<ModelGeometryStore> MakeSquares(float from) {
    std::unique_ptr<ModelGeometryStore> store = MakeModelGeometry("Squares.m2");
    // The first vertices belong to no triangle: the indices are read, not only counted.
    const std::span<ModelVertex> vertices = store->MakeVertices(12);
    std::ranges::fill(vertices, ModelVertex());

    for (uint32_t i = 0; i < 8; i++) {
        const float x = from + (i < 4 ? 0.0f : APART) + (i & 1 ? SQUARE : 0.0f);
        vertices[4 + i].position = C3Vector(x, i & 2 ? SQUARE : 0.0f, 0.5f);
        vertices[4 + i].normal = C3Vector(0.0f, 0.0f, 1.0f);
        vertices[4 + i].weights[0] = 255;
    }

    static const uint16_t INDICES[] = { 4, 6, 5, 5, 6, 7, 8, 10, 9, 9, 10, 11 };
    std::ranges::copy(INDICES, store->MakeIndices(std::size(INDICES)).begin());
    store->Take(ModelSkin(), ModelSkinGeometry());
    store->Finish();
    return store;
}

void DrawSquares(ModelGeometryStore& store, uint32_t row) {
    C44Matrix world;
    world.d1 = static_cast<float>(row) * ROW;
    GxXformSet(GxXform_World, world);
    GxPrimVertexPtr(store.VertexBuffer(), GxVBF_PBNT2);
    g_theGxDevicePtr->PrimIndexPtr(store.IndexBuffer());
    CGxBatch batch = { GxPrim_Triangles, 0, static_cast<uint32_t>(store.Indices().size()), 0, static_cast<uint16_t>(store.Vertices().size() - 1) };
    GxDraw(&batch, 1);
}

void CheckModelBuffers() {
    const uint32_t before = PoolCount();
    CiRect rect = OpenPicture();
    std::unique_ptr<ModelGeometryStore> store = MakeSquares(0.0f);
    Expect(!store->VertexBuffer() && !store->IndexBuffer() && PoolCount() == before, "a model that is not drawn has nothing on the card");
    Expect(store->FillBuffers() && store->VertexBuffer() && store->IndexBuffer() && PoolCount() == before + 2, "the first draw makes its buffers");
    CGxBuf* const first = store->VertexBuffer();
    Expect(store->FillBuffers() && store->VertexBuffer() == first && PoolCount() == before + 2, "and the next one finds them");
    DrawSquares(*store, 0);

    // While the first draw still has to run.
    store->ReleaseBuffers();
    Expect(!store->VertexBuffer() && !store->IndexBuffer() && PoolCount() == before && store->Vertices().size() == 12 && store->Indices().size() == 12,
        "a model no longer drawn gives them back and keeps its geometry");
    store->ReleaseBuffers();
    Expect(store->FillBuffers() && PoolCount() == before + 2, "and has them again when it is drawn");
    DrawSquares(*store, 1);

    // As the device does with every pool when it is lost.
    for (CGxBuf* buffer : { store->VertexBuffer(), store->IndexBuffer() }) {
        g_theGxDevicePtr->PoolSizeSet(GxBufPool(buffer), GxPoolSize(GxBufPool(buffer)));
        Expect(!GxBufValid(buffer), "a pool that loses its memory leaves its buffer empty");
    }

    Expect(store->FillBuffers() && GxBufValid(store->VertexBuffer()) && GxBufValid(store->IndexBuffer()), "it is filled again");
    DrawSquares(*store, 2);
    store.reset();
    Expect(PoolCount() == before, "the end of a model gives its buffers back");
    // It may take the memory of the others, if they gave it back too early.
    store = MakeSquares(2.0f * SQUARE);
    Expect(store->FillBuffers(), "another model takes its own");
    DrawSquares(*store, 3);

    const std::unique_ptr<ModelGeometryStore> empty = MakeModelGeometry("Empty.m2");
    Expect(!empty->FillBuffers() && !empty->VertexBuffer(), "a skin without a triangle has no buffer");
    // What a buffer holds at most, in vertices and in indices.
    constexpr uint32_t MOST = 32 * 1024 * 1024;
    Expect(empty->MakeVertices(MOST / sizeof(ModelVertex) + 1).empty() && empty->MakeIndices(MOST / sizeof(uint16_t) + 1).empty(), "a skin with more than a buffer holds gets no memory");
    empty->Drop();

    GxXformSet(GxXform_World, C44Matrix());
    g_theGxDevicePtr->RsPop();
    TSGrowableArray<CImVector> pixels;
    GxReadPixels(rect, pixels);

    if (pixels.Count() != static_cast<uint32_t>(rect.maxX * rect.maxY)) {
        Expect(false, "the device gives a picture");
        return;
    }

    static const char* const DRAWN[] = { "the first draw", "the one after the buffers were given back", "the one after they were emptied", "the one of another model" };

    for (uint32_t row = 0; row < std::size(DRAWN); row++) {
        const float from = row == 3 ? 2.0f * SQUARE : 0.0f;
        uint32_t wrong = 0;

        for (uint32_t y = 0; y < static_cast<uint32_t>(ROW); y++) {
            for (uint32_t x = 0; x < 160; x++) {
                const float place = static_cast<float>(x) + 0.5f - from;
                const bool inside = static_cast<float>(y) < SQUARE && ((place > 0.0f && place < SQUARE) || (place > APART && place < APART + SQUARE));
                const CImVector& pixel = pixels[(row * static_cast<uint32_t>(ROW) + y) * static_cast<uint32_t>(rect.maxX) + x];
                // The background is a gray.
                wrong += inside != (pixel.g > 0x80);
            }
        }

        Expect(!wrong, std::string(DRAWN[row]) + " shows its two squares: " + std::to_string(wrong) + " pixels are wrong");
    }
}

// ---- Occlusion queries

constexpr uint32_t QUERIES = 3000;
constexpr uint32_t QUERY_WIDTHS = 61;

CGxQuery* s_queries[QUERIES];

uint32_t QueryWidth(uint32_t query) {
    return 1 + query % QUERY_WIDTHS;
}

void BeginQueries() {
    OpenPicture();
    GxRsSet(GxRs_DepthTest, 0);
    GxRsSet(GxRs_DepthWrite, 0);

    for (uint32_t i = 0; i < QUERIES; i++) {
        GxQueryCreate(s_queries[i], GxQueryType_Occlusion);
        GxQueryBegin(s_queries[i]);
        DrawRectangle(0.0f, 0.0f, static_cast<float>(QueryWidth(i)), 4.0f, 0.5f, FRONT);
        GxQueryEnd(s_queries[i]);
    }

    g_theGxDevicePtr->RsPop();
}

bool QueriesAreDone() {
    for (CGxQuery* query : s_queries) {
        uint32_t done = 0;
        GxQueryGetParam(query, GxQueryParam_ResultAvailable, &done);

        if (!done) {
            return false;
        }
    }

    return true;
}

void ReadQueries() {
    uint32_t wrong = 0;
    uint32_t none = 0;
    uint32_t unread = 0;

    for (uint32_t i = 0; i < QUERIES; i++) {
        uint32_t pixels = 0;

        // One that was under way when the device was lost has no result.
        if (GxQueryGetData(s_queries[i], &pixels)) {
            wrong += pixels != QueryWidth(i) * 4;
            none += !pixels;
        } else {
            unread++;
        }

        GxQueryDestroy(s_queries[i]);
    }

    // Only a device lost on purpose may take results with it.
    const bool loses = getenv("WOW_VK_LOSE_DEVICE") != nullptr;
    Expect(!wrong && (!unread || loses), std::to_string(QUERIES) + " queries in a frame count their pixels: " + std::to_string(wrong) + " do not, " + std::to_string(none) + " have none, "
        + std::to_string(unread) + " give no result");
}

} // namespace

DEVICE_STATE DevicePaint() {
    static uint32_t s_frame;
    static uint32_t s_round;

    if (s_frame++ == 0) {
        if (!s_round) {
            CheckDepthBias();
            CheckModelBuffers();
        }

        BeginQueries();
        return DEVICE_RUNNING;
    }

    if (!QueriesAreDone()) {
        if (s_frame > 600) {
            Expect(false, "the queries end");
            return DEVICE_WRONG;
        }

        return DEVICE_RUNNING;
    }

    ReadQueries();
    s_frame = 0;
    // Again with what the first ones used.
    return ++s_round < 3 ? DEVICE_RUNNING : s_right ? DEVICE_RIGHT : DEVICE_WRONG;
}
