#include "game/world/terrain/GroundDraw.h"

#include <algorithm>
#include <array>
#include <iterator>
#include <vector>
#include "engine/console/ConsoleVar.h"
#include "engine/console/IConsole.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/GroundRenderer.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/device/WorldRenderer.h"
#include "engine/graphics/device/world-programs/Formulas.h"
#include "engine/graphics/device/world-programs/GroundRecords.h"
#include "engine/graphics/shader-effects/CShaderEffect.h"
#include "engine/graphics/shader-effects/ShadowRecords.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/c4vector.h"
#include "engine/math/geometry/CRect.h"
#include "engine/models/DetailLevels.h"
#include "engine/models/M2Light.h"
#include "engine/models/M2Scene.h"
#include "game/world/World.h"
#include "game/world/WorldParam.h"
#include "game/world/lighting/DayNight.h"
#include "game/world/lighting/DayNight__DNInfo.h"
#include "game/world/lighting/ViewFrame.h"
#include "game/world/map/CMap.h"
#include "game/world/map/Types.h"
#include "game/world/terrain/CMapChunk.h"
#include "game/world/terrain/CoarseGroundDraw.h"
#include "game/world/terrain/MapRenderChunk.h"
#include "game/world/terrain/TerrainChunkNotices.h"
#include "game/world/visibility/ScreenFogDraw.h"
#include "game/world/visibility/ScreenPassDraw.h"

static_assert(TERRAIN_NOTICE_HEIGHTS == GROUND_HEIGHTS);
static_assert(TERRAIN_NOTICE_MAX_LAYERS == GROUND_MAX_LAYERS);
static_assert(TERRAIN_SQUARE_SIDE == GROUND_SQUARE_SIDE);
static_assert(TERRAIN_CHUNKS_PER_MAP_SIDE == GROUND_CHUNKS_PER_MAP_SIDE);

bool GroundDraw::g_on;

namespace {

/// The most point lights a view gives its ground: each vertex looks through them all for the nearest to its chunk. They are those of the
/// nearest chunks, so past this many a chunk far away has fewer of its own, or none.
constexpr size_t MOST_LIGHTS = 32;
/// Of the pictures of the shadows and the lamps, to the screen.
constexpr float LEAST_LIGHTING_SCALE = 0.25f;
/// In yards. Nothing that moves goes that far from one frame to the next: the camera was put elsewhere.
constexpr float CAMERA_JUMP = 100.0f;
/// In yards past where the ground is whole: some seconds of the fastest flight.
constexpr float EXPECTED_WITHIN = 150.0f;

/** Hands the notices of the world over to the device. */
class Teller final : public TerrainChunkListener {
    public:
    std::span<uint8_t> Squares(uint32_t count) override;
    void ChunkMade(const TerrainChunkValues& values) override;
    void ChunkGone(uint32_t number) override;
};

Teller s_teller;
/// GroundRenderer::Generation when the living chunks were told.
uint32_t s_generation;
/// The setting mapShadows when the living chunks were told. A change of it has all of them told again before the next picture, and is
/// seen at once, where the drawing of one chunk keeps the shadows a chunk has until its weights are made again.
bool s_bakedShadows;

/// The numbers of the view, in the order of the culling, and the chunk behind each number that is among them: null once it is drawn,
/// given back or gone.
std::vector<uint32_t> s_kept;
std::vector<CMapChunk*> s_byNumber;
std::vector<CMapChunk*> s_left;
/// The numbers of those the far ground stands in for: they stay in s_byNumber until they are gone.
std::vector<uint32_t> s_aside;
GroundDraw::Counts s_counts;

/// The colours of the last view wait for DrawWaiting.
bool s_waits;
/// The same of the far ground.
bool s_farWaits;

/// Of the last frame, when it had a view of this map.
bool s_hasLastCamera;
GroundCamera s_lastCamera;
/// CGxDevice::m_frameCount then. The world may go undrawn for a while.
int32_t s_lastCameraFrame;

#ifdef WOWDECOMP_DEBUG_FEATURES
/// By number, how many times a chunk of the view was drawn.
std::vector<uint8_t> s_timesDrawn;
uint32_t s_faults;
#endif

GroundRenderer* Renderer() {
    return g_theGxDevicePtr ? g_theGxDevicePtr->Ground() : nullptr;
}

bool ShowsBakedShadows() {
    return (CWorld::enables & Enables::Enable_Shadow) != 0;
}

GroundMix MixOf(TerrainLayerMix mix) {
    switch (mix) {
        case TerrainLayerMix::Over:
            return GroundMix::Over;

        case TerrainLayerMix::Weights:
            return GroundMix::Weights;

        default:
            return GroundMix::Heights;
    }
}

std::span<uint8_t> Teller::Squares(uint32_t count) {
    GroundRenderer* const renderer = Renderer();
    return renderer ? renderer->Squares(count) : std::span<uint8_t>();
}

void Teller::ChunkMade(const TerrainChunkValues& values) {
    GroundRenderer* const renderer = Renderer();

    if (!renderer) {
        return;
    }

    std::array<GroundLayer, GROUND_MAX_LAYERS> layers;

    for (size_t i = 0; i < values.layers.size(); i++) {
        const TerrainChunkLayerValues& from = values.layers[i];
        GroundLayer& to = layers[i];
        to.color = from.color;
        to.heights = from.heights;
        to.scale = from.scale;
        to.heightScale = from.heightScale;
        to.heightOffset = from.heightOffset;
        to.movementX = from.movementX;
        to.movementY = from.movementY;
        to.reflects = from.reflects;
        to.overbright = from.overbright;
    }

    GroundChunk chunk;
    chunk.number = values.number;
    chunk.row = values.row;
    chunk.column = values.column;
    chunk.heights = values.heights;
    chunk.normals = values.normals;
    // A file may have colours on a map that does not ask for them: the drawing of one chunk leaves them out.
    chunk.colors = CMap::s_map.flags & TerrainMap::F_VERTEX_COLORS ? values.colors : std::span<const CImVector>();
    chunk.holes = values.holes;
    chunk.layers = std::span<const GroundLayer>(layers).first(values.layers.size());
    // On a newer map such a layer is drawn as that client draws it, which is like any other.
    chunk.showsOverbright = !CMap::s_map.filesByNumber;
    chunk.mix = MixOf(values.mix);
    chunk.weights = values.weights;
    chunk.bakedShadow = s_bakedShadows ? values.bakedShadow : std::span<const uint8_t>();
    renderer->ChunkMade(chunk);
}

void Teller::ChunkGone(uint32_t number) {
    if (number < s_byNumber.size()) {
        s_byNumber[number] = nullptr;
    }

    if (GroundRenderer* const renderer = Renderer()) {
        renderer->ChunkGone(number);
    }
}

void Set(GxVk::float3& target, const C3Vector& value) {
    target[0] = value.x;
    target[1] = value.y;
    target[2] = value.z;
}

void Set(GxVk::float3& target, const ModernPrograms::GroundVector3& value) {
    target[0] = value.x;
    target[1] = value.y;
    target[2] = value.z;
}

/**
 * The torches and spells near the ground of the view: for each chunk its nearest ones, as many as the scene finds. The chunks come from the
 * culling nearest first, and so do their lights.
 */
size_t FindLights(std::span<GxVk::LocalLightGpu, MOST_LIGHTS> locals, uint32_t lightsOfChunk) {
    std::array<const CM2Light*, MOST_LIGHTS> found;
    size_t count = 0;

    if (!lightsOfChunk) {
        return 0;
    }

    for (uint32_t number : s_kept) {
        const CMapChunk* const chunk = s_byNumber[number];

        if (!chunk) {
            continue;
        }

        CM2Lighting lighting(chunk->sphere);
        World::s_m2Scene->SelectLights(&lighting);

        for (uint32_t i = 0; i < std::min(lighting.m_lightCount, lightsOfChunk); i++) {
            const CM2Light* const light = lighting.m_lights[i];
            const auto end = found.begin() + count;

            if (std::find(found.begin(), end, light) != end) {
                continue;
            }

            GxVk::LocalLightGpu& local = locals[count];
            Set(local.position, light->m_pos - CWorldScene::s_activeWorldView);
            Set(local.color, light->m_dirColor);
            Set(local.attenuation, C3Vector(light->m_constantAttenuation, light->m_linearAttenuation, light->m_quadraticAttenuation));
            found[count++] = light;

            if (count == found.size()) {
                return count;
            }
        }
    }

    return count;
}

/** The full chunks that are about to come out from behind the far ground have their pictures loaded. */
void ExpectAside(GroundRenderer& renderer) {
    static std::vector<uint32_t> s_numbers;
    s_numbers.clear();
    const float reach = DetailLevels::Read().terrainLodDist + EXPECTED_WITHIN;

    for (const uint32_t number : s_aside) {
        const CMapChunk* const chunk = s_byNumber[number];

        if (chunk && chunk->distToCamera < reach && GroundDraw::MayDraw(*chunk)) {
            s_numbers.push_back(number);
        }
    }

    renderer.Expect(s_numbers);
}

/** The camera, with the turn alone of the view. */
GroundCamera MakeCamera(const C44Matrix& toView) {
    GroundCamera camera;
    camera.place = CWorldScene::s_activeWorldView;
    std::copy_n(&toView.a0, camera.turn.m.size(), camera.turn.m.begin());
    camera.turn.m[12] = 0.0f;
    camera.turn.m[13] = 0.0f;
    camera.turn.m[14] = 0.0f;
    std::copy_n(&g_theGxDevicePtr->m_projNative.a0, camera.viewToClip.m.size(), camera.viewToClip.m.begin());
    return camera;
}

/** The light the drawing of one chunk gives its programs, with the fog, for our own programs: they have one ambient colour for all sides. */
void SetLight(GxVk::LightGpu& record, const GroundLight& light) {
    record.rule = GXVK_LIGHT_ADDED;
    Set(record.sunDirection, light.sunDirection);
    Set(record.sunColor, light.sunColour);
    Set(record.ambient, light.skyAmbient);
    record.fogOffset = 1.0f;
    record.fogDensity = 1.0f;

    if (g_theGxDevicePtr->MasterEnable(GxMasterEnable_Fog)) {
        const DNFogInfo& now = DayNight::GetInfo()->fog;
        const float scale = 1.0f / (now.end - now.start);
        record.fogScale = -(CShaderEffect::s_fogMul * scale);
        record.fogOffset = now.end * scale;
        record.fogDensity = now.density;
        Set(record.fogColor, C3Vector(now.color));
    }
}

/**
 * @param[out] view  its fogs are those of ViewFrame::OfView
 * @return           false when there is no room for what the programs read
 */
bool MakeView(GroundView& view) {
    WorldRenderer* const world = g_theGxDevicePtr->World();

    if (!world) {
        return false;
    }

    C44Matrix toView;
    GxXformView(toView);
    const C44Matrix clip = toView * g_theGxDevicePtr->m_projNative;
    GxVk::ViewGpu viewRecord = {};
    std::copy_n(&clip.a0, std::size(viewRecord.viewProjection), viewRecord.viewProjection);
    SetRows(viewRecord.toView, toView);
    GxVk::LightGpu lightRecord = {};
    // The light and the fogs of the view, as the buildings and the models have them.
    const ModernPrograms::Frame& shared = ViewFrame::OfView(toView).Frame().frame;
    view.placeLight = shared.light;
    view.fogs = shared.fogs;
    SetLight(lightRecord, view.placeLight);
    // Without room for them the ground has no shadows, for one frame.
    lightRecord.shadow = ScreenPassDraw::ShowsSunShadows() ? AddShadowRecords(*world, toView).outside : 0;
    // One is the sun.
    view.lampsOfChunk = static_cast<uint32_t>(std::clamp(CWorldParam::cvar_maxLights->m_intValue - 1, 0, GXVK_GROUND_MOST_LAMPS));
    view.lightingScale = std::clamp(CWorldParam::cvar_modernGroundLightScale->m_floatValue, LEAST_LIGHTING_SCALE, 1.0f);
    std::array<GxVk::LocalLightGpu, MOST_LIGHTS> locals = {};
    const size_t lights = FindLights(locals, view.lampsOfChunk);

    view.view = world->AddView(viewRecord);
    view.light = world->AddLight(lightRecord, std::span<const GxVk::LocalLightGpu>(locals).first(lights));
    view.hasShadow = lightRecord.shadow != 0;
    view.lamps = static_cast<uint32_t>(lights);
    view.origin = CWorldScene::s_activeWorldView;
    view.camera = MakeCamera(toView);
    const int32_t frame = g_theGxDevicePtr->m_frameCount;
    const bool goesOn = s_hasLastCamera && (frame == s_lastCameraFrame || frame == s_lastCameraFrame + 1) && (view.camera.place - s_lastCamera.place).SquaredMag() < CAMERA_JUMP * CAMERA_JUMP;
    view.lastCamera = goesOn ? s_lastCamera : view.camera;
    view.time = World::texTime;
    CRect window = { 0.0f, 0.0f, 0.0f, 0.0f };
    g_theGxDevicePtr->CapsWindowSize(window);
    view.width = static_cast<uint32_t>(window.maxX - window.minX);
    view.height = static_cast<uint32_t>(window.maxY - window.minY);
    s_lastCamera = view.camera;
    s_lastCameraFrame = frame;
    return view.view && view.light;
}

void SayUndrawn() {
    static bool s_said = false;

    if (!s_said) {
        s_said = true;
        ConsoleWriteA("The ground of a frame could not be drawn after its prepass", WARNING_COLOR);
    }
}

void SetByNumber(CMapChunk& chunk) {
    if (chunk.number >= s_byNumber.size()) {
        s_byNumber.resize(chunk.number + 1);
    }

    s_byNumber[chunk.number] = &chunk;
}

/** Gives a chunk of the view back, once. */
void Leave(uint32_t number) {
    if (number < s_byNumber.size() && s_byNumber[number]) {
        s_left.push_back(s_byNumber[number]);
        s_byNumber[number] = nullptr;
    }
}

/** Without the far ground, for this frame: what it was to stand in for is drawn as ever. */
void TakeAsideBack() {
    for (const uint32_t number : s_aside) {
        CMapChunk* const chunk = s_byNumber[number];

        if (chunk && GroundDraw::MayDraw(*chunk)) {
            GroundDraw::KeepChunk(*chunk);
        } else {
            Leave(number);
        }
    }

    s_aside.clear();
}

#ifdef WOWDECOMP_DEBUG_FEATURES
/** The far ground of the view is drawn: each chunk it stands in for, as many times as the squares that were drawn cover it. */
void CountAside() {
    for (const uint32_t number : s_aside) {
        if (const CMapChunk* const chunk = s_byNumber[number]) {
            s_timesDrawn[number] += static_cast<uint8_t>(CoarseGroundDraw::Main().TimesCovered(*chunk));
        }
    }
}
#endif

} // namespace

void GroundDraw::Load() {
    // A map may be loaded over one that was never unloaded.
    Unload();
    GroundRenderer* const renderer = Renderer();
    g_on = renderer && CMap::DrawsNewer() && CWorldParam::cvar_modernGround->m_intValue;

    if (g_on) {
        // The renderer lives as long as the device object, through a lost device too. A new device object in the middle of a map, which
        // the client never makes, would need this again.
        renderer->SetTextures([](HTEXTURE texture) { return TextureGetGxTex(texture, 0, nullptr); });
        s_generation = renderer->Generation();
        s_bakedShadows = ShowsBakedShadows();
        s_hasLastCamera = false;
        TerrainChunkNotices::Add(s_teller);
    }
}

void GroundDraw::Unload() {
    if (!g_on) {
        return;
    }

    TerrainChunkNotices::Remove(s_teller);
    g_on = false;
    s_counts = {};
    // What was kept for a large map goes with it.
    std::vector<uint32_t>().swap(s_kept);
    std::vector<CMapChunk*>().swap(s_byNumber);
    std::vector<CMapChunk*>().swap(s_left);
    std::vector<uint32_t>().swap(s_aside);

    if (GroundRenderer* const renderer = Renderer()) {
        renderer->Clear();
    }
}

bool GroundDraw::MayDraw(const CMapChunk& chunk) {
    // Two displays only the other drawing has.
    constexpr uint32_t DISPLAYS = Enables::Enable_ShowNormals | Enables::Enable_ZoneBounds;
    return !chunk.layers.empty() && !(CWorld::enables & DISPLAYS);
}

void GroundDraw::StartView() {
    s_kept.clear();
    s_aside.clear();
}

bool GroundDraw::KeepAside(CMapChunk& chunk) {
    if (!CoarseGroundDraw::Main().Replaces(chunk)) {
        return false;
    }

    SetByNumber(chunk);
    s_aside.push_back(chunk.number);
    return true;
}

void GroundDraw::KeepChunk(CMapChunk& chunk) {
    SetByNumber(chunk);
    s_kept.push_back(chunk.number);
}

std::span<CMapChunk* const> GroundDraw::Draw() {
    s_left.clear();

    if (!g_on) {
        return s_left;
    }

    s_counts = {};
    s_counts.visible = static_cast<uint32_t>(TerrainChunkNotices::Visible().size());
    s_counts.others = s_counts.visible - static_cast<uint32_t>(s_kept.size() + s_aside.size());
    GroundRenderer* const renderer = Renderer();

    // Without the programs of the newer client, or where the card refuses them, a stock map has the drawing that was made for it, not the one
    // that stands in for theirs. The chunks of this view are given back a last time, and those of the next ones are not kept.
    if (!CMap::s_map.filesByNumber && renderer && !renderer->HasProgramsForStock()) {
        TakeAsideBack();
        std::ranges::for_each(s_kept, Leave);
        s_kept.clear();
        TerrainChunkNotices::Remove(s_teller);
        g_on = false;
        renderer->Clear();
        return s_left;
    }

    if (renderer && (renderer->Generation() != s_generation || ShowsBakedShadows() != s_bakedShadows)) {
        s_generation = renderer->Generation();
        s_bakedShadows = ShowsBakedShadows();
        TerrainChunkNotices::TellAll(s_teller);
    }

    // With the ground not shown there is nothing to draw, by anyone.
    if (!(CWorld::enables & Enables::Enable_Chunks)) {
        s_kept.clear();
        s_aside.clear();
    }

    GroundView view;
    // Before the view: the device may make pictures, and the ground is told which ones it reads.
    const bool passes = renderer && ScreenPassDraw::Open();

    if (passes) {
        ScreenFogDraw::Open();
    }

    CoarseGroundDraw::View& farView = CoarseGroundDraw::Main();
    const bool hasView = (!s_kept.empty() || farView.HasPieces()) && renderer && MakeView(view);
    view.screenPasses = passes;
    // It says no before anything of the view is drawn, or not at all.
    const bool drawsFar = hasView && farView.Prepare(view);
    bool drawn = false;
    bool isFarDrawn = false;
    s_waits = false;
    s_farWaits = drawsFar && passes;

    if (drawsFar) {
        s_counts.farTiles = farView.Tiles();
        s_counts.farSquares = farView.Pieces();
    } else {
        TakeAsideBack();
    }

    if (hasView) {
        ExpectAside(*renderer);

        // What Prepare makes ready is for the submission of now: nothing may come between the two.
        const std::span<const uint32_t> left = renderer->Prepare(view, s_kept);

        if (passes) {
            // The colours come after the prepass of the whole view and the passes, which the buildings start once they are gathered.
            drawn = s_waits = renderer->CanDraw();
        } else {
            drawn = renderer->Draw();

            isFarDrawn = drawsFar && farView.Draw(false);

            if (drawsFar && !isFarDrawn) {
                SayUndrawn();
            }
        }

        std::ranges::for_each(left, Leave);
    }

    if (!drawn) {
        std::ranges::for_each(s_kept, Leave);
    }

    // Without a view there is no picture for the next one to follow.
    s_hasLastCamera = hasView;

    s_counts.left = static_cast<uint32_t>(s_left.size());

#ifdef WOWDECOMP_DEBUG_FEATURES
    s_timesDrawn.assign(TerrainChunkNotices::NumberEnd(), 0);

    // The colours that wait are counted once they are drawn.
    if (isFarDrawn) {
        CountAside();
    }
#endif
    s_counts.replaced = static_cast<uint32_t>(s_aside.size());

    for (uint32_t number : s_kept) {
        if (CMapChunk* const chunk = s_byNumber[number]) {
            // What it had for the other drawing, while its pictures were on their way: it is made again if the chunk is given back.
            if (chunk->m_renderChunk && chunk->m_renderChunk->m_nLayers) {
                chunk->m_renderChunk->FreeLayers();
            }

            s_byNumber[number] = nullptr;
            s_counts.drawn++;
#ifdef WOWDECOMP_DEBUG_FEATURES
            s_timesDrawn[number]++;
#endif
        }
    }

    return s_left;
}

void GroundDraw::DrawWaiting(bool afterPrepass) {
    GroundRenderer* const renderer = Renderer();

    if ((!s_waits && !s_farWaits) || !renderer) {
        return;
    }

    // Something between the two may have ended what the view was made ready in.
    const bool isNearDrawn = !s_waits || (renderer->CanDraw() && renderer->Draw(afterPrepass));
    // After it: it is behind.
    const bool isFarDrawn = !s_farWaits || CoarseGroundDraw::Main().Draw(afterPrepass);
    s_waits = false;
    if (!isNearDrawn || !isFarDrawn) {
        SayUndrawn();
    }

#ifdef WOWDECOMP_DEBUG_FEATURES
    if (s_farWaits) {
        s_farWaits = false;

        if (isFarDrawn) {
            CountAside();
        }

        CheckView();
    }
#endif
    s_farWaits = false;
}

const GroundDraw::Counts& GroundDraw::LastView() {
    return s_counts;
}

#ifdef WOWDECOMP_DEBUG_FEATURES
void GroundDraw::CheckDrawnAsBefore(const CMapRenderChunk& renderChunk) {
    for (const CMapChunk* chunk : renderChunk.m_chunks) {
        if (g_on && chunk && chunk->number < s_timesDrawn.size()) {
            s_timesDrawn[chunk->number]++;
        }
    }
}

void GroundDraw::CheckView() {
    // DrawWaiting checks a view whose far ground waits.
    if (!g_on || s_farWaits || !(CWorld::enables & Enables::Enable_Chunks)) {
        return;
    }

    for (uint32_t number : TerrainChunkNotices::Visible()) {
        // One past the end is gone since the culling: there is nothing to draw.
        const uint32_t times = number < s_timesDrawn.size() ? s_timesDrawn[number] : 1;

        if (times != 1 && !s_faults++) {
            ConsoleWriteA("Chunk of ground %u was drawn %u times in a frame", ERROR_COLOR, number, times);
        }
    }
}

uint32_t GroundDraw::Faults() {
    return s_faults;
}
#endif
