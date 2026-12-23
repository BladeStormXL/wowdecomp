#include <cstddef>
#include <cstdint>
#include <new>
#include "engine/base/Profile.h"
#include "engine/event/Event.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/util/Gxu.h"
#include "engine/graphics/fonts/GxuFont.h"
#include "engine/graphics/images/ImageWriter.h"
#include "engine/graphics/images/tga.h"
#include "engine/base/Handle.h"
#include "engine/platform/OsFile.h"
#include "engine/platform/System.h"
#include "engine/platform/Time.h"
#include "engine/platform/TimeManager.h"
#include "engine/graphics/screen/Layer.h"
#include "engine/graphics/screen/Scrn.h"
#include "engine/sound/SoundEngine.h"
#include "engine/storm/storm.h"
#include "engine/math/C44Matrix.h"

static const RECTF s_defaultRect = { 0.0f, 0.0f, 1.0f, 1.0f };

static char s_screenshotFormat[16] = "jpeg";

static uint32_t s_screenshotQuality = 60;

static TSExplicitList<CILayer, offsetof(CILayer, zorderlink)> s_zorderlist;

static float s_elapsedSec;

static void (*s_screenshotCallback)(int32_t success);

static int32_t s_noPresent;

static uint8_t* s_screenshotData;

static uint32_t s_screenshotDataSize;

static void* LAYER_MemAlloc(size_t bytes) {
    return SMemAlloc(bytes, __FILE__, __LINE__, 0);
}

static void LAYER_MemFree(void* ptr) {
    SMemFree(ptr, __FILE__, __LINE__, 0);
}

static int32_t OnIdle(const void* data, void* param) {
    s_elapsedSec += static_cast<const EVENT_DATA_IDLE*>(data)->elapsedSec;

    return 1;
}

void ScrnSetScreenshotFormat(const char* format) {
    SStrCopy(s_screenshotFormat, format, sizeof(s_screenshotFormat));
}

void ScrnSetScreenshotQuality(uint32_t quality) {
    if (quality > 10) {
        quality = 10;
    } else if (quality < 1) {
        quality = 1;
    }

    s_screenshotQuality = static_cast<uint32_t>(quality * 5.5f + 45.0f);
}

void ScrnLayerSetRect(HLAYER layer, const RECTF* rect) {
    reinterpret_cast<CILayer*>(layer)->rect = *rect;
}

uint32_t ScrnLayerGetFlags(HLAYER layer) {
    return reinterpret_cast<CILayer*>(layer)->flags;
}

void ScrnLayerSetFlags(HLAYER layer, uint32_t flags) {
    reinterpret_cast<CILayer*>(layer)->flags = flags;
}

void ScrnScreenshot(void (*callback)(int32_t success), uint8_t* data, uint32_t size) {
    s_screenshotCallback = callback;
    s_screenshotData = data;
    s_screenshotDataSize = size;
}

static int32_t CaptureScreen() {
    uint32_t width;
    uint32_t height;
    const CImVector* pixels;

    g_theGxDevicePtr->DeviceReadScreenShot(width, height, pixels);

    if (pixels && ImageWriterInitialize(s_screenshotDataSize, LAYER_MemAlloc, LAYER_MemFree, 0)) {
        OsCreateDirectory("Screenshots", 0);

        char timeStamp[260];
        OsGetTimeStamp(timeStamp, sizeof(timeStamp));

        if (SStrCmpI(s_screenshotFormat, "tga", STORM_MAX_STR) && SStrCmpI(s_screenshotFormat, "png", STORM_MAX_STR) && s_screenshotQuality < 100) {
            ImageWriterEmbedData(pixels, width, height, 4, s_screenshotData, s_screenshotDataSize);
        }

        char fileName[260];

        if (!SStrCmpI(s_screenshotFormat, "tga", STORM_MAX_STR)) {
            SStrPrintf(fileName, sizeof(fileName), "%s\\WoWScrnShot_%s.tga", "Screenshots", timeStamp);

            CTgaFile tga;
            tga.SetImage(pixels, width, height, 32, 0, 1, 0);
            tga.RemoveAlphaChannels();
            tga.Compress();
            tga.Write(fileName);
            tga.Close();
        } else {
            SStrPrintf(fileName, sizeof(fileName), "%s\\WoWScrnShot_%s.jpg", "Screenshots", timeStamp);
            ImageWriterWriteJpeg(fileName, pixels, width, height, 4, s_screenshotQuality);
        }

        ImageWriterShutdown();
    }

    return pixels != nullptr;
}

static int32_t OnPaint(const void* data, void* param) {
    PROFILE_ZONE_N("Scrn paint");
    if (GxHasContext() && GxIsWindowVisible()) {
        HSRGN rgn;
        SRgnCreate(&rgn, 0);

        RECTF screen = { 0.0f, 0.0f, 1.0f, 1.0f };
        SRgnCombineRectf(rgn, &screen, nullptr, 2);

        for (CILayer* layer = s_zorderlist.Tail(); layer; layer = s_zorderlist.Prev(layer)) {
            SRgnGetBoundingRectf(rgn, &layer->visible);

            layer->visible.left = layer->rect.left >= layer->visible.left ? layer->rect.left : layer->visible.left;
            layer->visible.bottom = layer->rect.bottom >= layer->visible.bottom ? layer->rect.bottom : layer->visible.bottom;
            layer->visible.right = layer->rect.right <= layer->visible.right ? layer->rect.right : layer->visible.right;
            layer->visible.top = layer->rect.top <= layer->visible.top ? layer->rect.top : layer->visible.top;

            if (!(layer->flags & SCRN_LAYER_TRANSPARENT)) {
                SRgnCombineRectf(rgn, &layer->rect, nullptr, 4);
            }
        }

        SRgnDelete(rgn);

        float minX;
        float maxX;
        float minY;
        float maxY;
        float minZ;
        float maxZ;
        GxXformViewport(minX, maxX, minY, maxY, minZ, maxZ);

        CILayer* next;

        for (CILayer* layer = s_zorderlist.Head(); !s_zorderlist.IsEnd(layer); layer = next) {
            next = s_zorderlist.RawNext(layer);

            if (layer->visible.left < layer->visible.right && layer->visible.bottom < layer->visible.top) {
                if (layer->flags & SCRN_LAYER_FULLSCREEN_VIEWPORT) {
                    GxXformSetViewport(0.0f, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f);
                } else {
                    GxXformSetViewport(layer->visible.left, layer->visible.right, layer->visible.bottom, layer->visible.top, 0.0f, 1.0f);
                }

                if (layer->flags & SCRN_LAYER_ORTHO) {
                    C44Matrix view;
                    C44Matrix proj;
                    GxuXformCreateOrtho(layer->visible.left, layer->visible.right, layer->visible.bottom, layer->visible.top, 0.0f, 500.0f, proj);
                    GxXformSetView(view);
                    GxXformSetProjection(proj);
                }

                {
                    PROFILE_ZONE_N("Layer paint");
                    layer->m_paintFunc(layer->param, &layer->rect, &layer->visible, s_elapsedSec);
                }
            }
        }

        GxXformSetViewport(minX, maxX, minY, maxY, minZ, maxZ);
        {
            PROFILE_ZONE_N("Font update");
            GxuFontUpdate();
        }

        if (!s_noPresent) {
            if (s_screenshotCallback) {
                g_theGxDevicePtr->DeviceTakeScreenShot();
                {
                    PROFILE_ZONE_N("Present");
                    GxScenePresent();
                }
                s_screenshotCallback(CaptureScreen());
                g_theGxDevicePtr->DeviceClearScreenShot();
                s_elapsedSec = 0.0f;
                s_screenshotCallback = nullptr;

                return 1;
            }

            {
                PROFILE_ZONE_N("Present");
                GxScenePresent();
            }
        }

        s_elapsedSec = 0.0f;
    } else {
        {
            PROFILE_ZONE_N("Present");
            GxScenePresent();
        }

        if (OsSleepInBackground()) {
            uint32_t count = OsGetBackgroundSleepMs() / 25;

            for (uint32_t i = 0; i < count; i++) {
                OsSleep(25);
                SE2::HeartBeat(nullptr, nullptr);
            }

            uint32_t remainder = OsGetBackgroundSleepMs() - count * 25;

            if (remainder) {
                OsSleep(remainder);
            }
        }
    }

    return 1;
}

void ILayerInitialize() {
    EventRegister(EVENT_ID_IDLE, OnIdle);
    EventRegister(EVENT_ID_PAINT, OnPaint);
}

static void ILayerPaint() {
    OnPaint(nullptr, nullptr);
}

void ScrnLayerCreate(const RECTF* rect, float zorder, uint32_t flags, void* param, void (*paintFunc)(void* param, const RECTF* rect, const RECTF* visible, float elapsedSec), HLAYER* layer) {
    const RECTF* layerRect = rect ? rect : &s_defaultRect;

    void* mem = SMemAlloc(sizeof(CILayer), "HLAYER", SLOG_OBJECT, 0);
    CILayer* ilayer = mem ? new (mem) CILayer : nullptr;

    ilayer->rect = *layerRect;
    ilayer->zorder = zorder;
    ilayer->flags = flags;
    ilayer->param = param;
    ilayer->m_paintFunc = paintFunc;

    CILayer* existing;

    for (existing = s_zorderlist.Tail(); existing && zorder < existing->zorder; existing = s_zorderlist.Prev(existing)) {
    }

    s_zorderlist.LinkNode(ilayer, TSLIST_LINK_AFTER, existing);

    *layer = reinterpret_cast<HLAYER>(HandleCreate(ilayer, "HLAYER"));
}

CILayer::~CILayer() = default;

void ILayerDestroy() {
    EventUnregister(EVENT_ID_IDLE, OnIdle);
    EventUnregister(EVENT_ID_PAINT, OnPaint);
}

void ScrnLayerPaint() {
    ILayerPaint();
}
