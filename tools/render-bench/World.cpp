#include "tools/render-bench/World.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include "engine/blizzard-core/files/SFile2-Core.h"
#include "engine/console/ConsoleVar.h"
#include "engine/console/IConsole.h"
#include "engine/graphics/post-effects/FFX.h"
#include "engine/ui/frames/CSimpleTop.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/Gx.h"
#include "engine/models/M2Scene.h"
#include "engine/graphics/shader-effects/CShaderEffect.h"
#include "engine/storm/storm.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/geometry/CRect.h"
#include "game/entities/appearance/TextureCache.h"
#include "game/data/db/DBClient.h"
#include "game/data/records/MapRec.h"
#include "game/world/camera/Camera.h"
#include "game/ui/framework/GameUI.h"
#include "game/ui/framework/WorldFrame.h"
#include "game/world/Barrier.h"
#include "game/world/lighting/DayNight.h"
#include "game/world/lighting/DayNight__DNInfo.h"
#include "game/world/time/FrameTime.h"
#include "game/world/weather/MapWeather.h"
#include "game/world/map/Types.h"
#include "game/world/World.h"
#include "tools/render-bench/Clock.h"
#include "tools/render-bench/Entities.h"

// See World.h.

static CSimpleTop* s_top;
static CGWorldFrame* s_frame;
static const MapRec* s_map;
static int32_t s_timeOfDay;
static WorldLook s_look;

void WorldInitialize() {
    CameraRegisterCVars();
    // The game registers this one with its interface (CGGameUI); the camera reads it.
    g_cvAutoInteract = CVar::Register("autoInteract", nullptr, CVAR_FLAGS::CVAR_NONE, "0", nullptr, CATEGORY_DEFAULT, false, nullptr, false);
    s_top = new (__FILE__, __LINE__) CSimpleTop();
    s_frame = static_cast<CGWorldFrame*>(CGWorldFrame::Create(nullptr));
    // Hidden, it gets no mouse nor key: its handlers expect the game's input control.
    s_frame->Hide();
}

void WorldShutdown() {
    WorldClose();
    delete s_frame;
    s_frame = nullptr;
    delete s_top;
    s_top = nullptr;
}

int32_t WorldFindMap(const char* name) {
    char* end;
    const long id = strtol(name, &end, 10);

    for (int32_t i = 0; i < g_mapDB.GetNumRecords(); i++) {
        const MapRec* map = g_mapDB.GetRecordByIndex(i);

        if (*end ? map->m_Directory && !SStrCmpI(map->m_Directory, name, STORM_MAX_STR) : map->m_ID == id) {
            return map->m_ID;
        }
    }

    return -1;
}

void WorldMoveCamera(const C3Vector& position, float yaw, float pitch) {
    const float level = cosf(pitch);
    CGCamera* camera = s_frame->m_camera;
    camera->m_position = position;
    camera->SetFacing(C3Vector(level * cosf(yaw), level * sinf(yaw), sinf(pitch)), C3Vector(0.0f, 0.0f, 1.0f));
}

bool WorldOpen(int32_t mapId, const C3Vector& position, float yaw, float pitch, int32_t timeOfDay, const WorldLook& look) {
    WorldClose();
    const MapRec* map = g_mapDB.GetRecord(mapId);

    if (!map || !map->m_Directory) {
        return false;
    }

    char path[260];
    SStrPrintf(path, sizeof(path), "World\\Maps\\%s\\%s.wdt", map->m_Directory, map->m_Directory);

    if (!SFile::FileExists(path)) {
        return false;
    }

    WorldMoveCamera(position, yaw, pitch);

    // As ClientInitializeGame.
    g_theGxDevicePtr->MasterEnableSet(GxMasterEnable_Fog, Gx_Enable);
    C3Vector start = position;
    CWorld::LoadMap(map->m_Directory, &start, map->m_ID, 1);
    s_map = map;
    s_timeOfDay = timeOfDay;
    s_look = look;
    CGWorldFrame::SetScreenEffect(look.screenEffect);

    if (look.weather) {
        World::s_weather->SetType(look.weather, 1.0f, nullptr, false, 1.0f);
    }

    return true;
}

void WorldClose() {
    if (!s_map) {
        return;
    }

    EntitiesDestroy();
    s_map = nullptr;
    World::UnloadMap();

    if (World::s_weather) {
        World::s_weather->Reset();
    }
}

/** CGWorldFrame::UpdateDayNight with the scene's time of day, the world's clock and no player. */
static void UpdateDayNight(const CGCamera* camera, float elapsedSec) {
    DayNight::DNInfo* info = DayNight::GetInfo();
    info->farClip = camera->m_clipRange.h;
    info->deltaSec = elapsedSec;
    info->timeSec = static_cast<float>(ClockGet()) * 0.001f;
    info->cameraPos = camera->m_position;
    info->cameraDir = camera->Forward();
    info->lightRefPos = camera->m_position;
    info->playerPos = camera->m_position;
    info->timeOfDay = s_timeOfDay;
    info->dayProgression = static_cast<float>(s_timeOfDay) * (1.0f / 1440.0f);
    info->day = 0.0f;

    if (s_map->m_timeOfDayOverride >= 0 && s_map->m_timeOfDayOverride <= 1440) {
        info->timeOfDay = 0;
        info->dayProgression = static_cast<float>(s_map->m_timeOfDayOverride) * (1.0f / 1440.0f);
    }

    info->weatherIntensity = World::s_weather->m_densityBlend * World::s_weather->m_fogIntensity;
}

/** CGWorldFrame::OnWorldUpdate without the objects. */
static void UpdateWorld(CGCamera* camera, const CRect& window, float elapsedSec) {
    C3Vector position = camera->m_position;
    C3Vector target = position + camera->Forward();

    CBarrier::SetViewerPos(position);
    camera->m_clipRange.l = World::s_nearClip;
    camera->m_clipRange.h = World::farClip;
    camera->SetupWorldProjection(window);
    UpdateDayNight(camera, elapsedSec);
    CWorld::Update(&position, &target, &position);
}

/** CGWorldFrame::OnWorldRender without the objects, in the same order. */
static void RenderWorld(CGCamera* camera, float elapsedSec) {
    g_theGxDevicePtr->RsPush();
    GxRsSet(GxRs_Multisample, 1);
    CGWorldFrame::UpdateScreenEffectParams();
    FFX::Start();
    GxXformSetViewport(s_look.left, s_look.right, s_look.bottom, s_look.top, 0.0f, 1.0f);

    float minX;
    float maxX;
    float minY;
    float maxY;
    float minZ;
    float maxZ;
    GxXformViewport(minX, maxX, minY, maxY, minZ, maxZ);
    GxXformSetViewport(minX, maxX, minY, maxY, minZ, CWorld::s_unk_ADEEE4);
    TextureCacheResetLoadCount();
    CShaderEffect::UpdateProjMatrix();

    CWorld::Render(camera->m_position, elapsedSec);

    CM2Scene* scene = World::s_m2Scene;
    scene->SetFloat18(-CWorld::s_unk_CD7758);
    scene->m_passMask = CWorld::m_M2PassMask;
    scene->Draw(M2PASS_0);

    GxuSortDrawList(GxuCat_0, GxuSort_VtxStream, *World::GetCamPos());
    GxuFlushDrawList(GxuCat_0, *World::GetCamPos());
    CWorldScene::RenderDetailDoodads();

    if (World::SceneCamLiquidStatus(nullptr)) {
        CWorldScene::RenderBarriers(elapsedSec);
        scene->Draw(M2PASS_1);
        CWorldScene::RenderWeather();
        CWorldScene::RenderLiquidPass();
        scene->Draw(M2PASS_2);
    } else {
        scene->Draw(M2PASS_2);
        CWorldScene::RenderLiquidPass();
        CWorldScene::RenderWeather();
        CWorldScene::RenderBarriers(elapsedSec);
        scene->Draw(M2PASS_1);
    }

    CWorldScene::RenderParticulate();
    GxuSortDrawList(GxuCat_1, GxuSort_B2F, *World::GetCamPos());
    GxuFlushDrawList(GxuCat_1, *World::GetCamPos());
    DayNight::RenderGlares();

    g_theGxDevicePtr->RsPop();
    GxXformSetViewport(minX, maxX, minY, maxY, minZ, maxZ);
    FFX::Finish();
}

void WorldDraw(float elapsedSec) {
    CImVector black;
    black.b = 0x00;
    black.g = 0x00;
    black.r = 0x00;
    black.a = 0xFF;
    GxSceneClear(GxBufferBit_Color | GxBufferBit_Depth, black);

    CRect window = { 0.0f, 0.0f, 0.0f, 0.0f };
    g_theGxDevicePtr->CapsWindowSize(window);

    if (!s_map || window.maxX - window.minX <= 0.0f || window.maxY - window.minY <= 0.0f) {
        return;
    }

    FrameTime::Update(elapsedSec, ClockGet());

    EntitiesUpdate();

    C44Matrix projection = g_theGxDevicePtr->m_projection;
    C44Matrix view;
    GxXformView(view);

    CRect area = window;
    area.minX = window.minX + s_look.left * (window.maxX - window.minX);
    area.maxX = window.minX + s_look.right * (window.maxX - window.minX);
    area.minY = window.minY + s_look.bottom * (window.maxY - window.minY);
    area.maxY = window.minY + s_look.top * (window.maxY - window.minY);
    UpdateWorld(s_frame->m_camera, area, elapsedSec);
    RenderWorld(s_frame->m_camera, elapsedSec);

    g_theGxDevicePtr->XformSetProjection(projection);
    g_theGxDevicePtr->XformSetView(view);
    CShaderEffect::UpdateProjMatrix();
}
