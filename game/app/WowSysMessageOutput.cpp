#include <cstdint>
#include "engine/base/Handle.h"
#include "engine/console/IConsole.h"
#include "engine/graphics/fonts/GxuFont.h"
#include "engine/platform/TimeManager.h"
#include "engine/graphics/screen/Scrn.h"
#include "engine/services/SysMessage.h"
#include "engine/graphics/fonts/TextBlock.h"
#include "engine/storm/storm.h"
#include "engine/math/C3Vector.h"
#include "game/app/WowSysMessageOutput.h"

static bool s_initialized;

static bool s_enabled;

static bool s_hidden;

static bool s_moved;

static HLAYER s_layer;

static CGxStringBatch* s_batch;

static CGxFont* s_font;

static float s_fontHeight;

static uint32_t s_first;

static SYSMESSAGE s_messages[10];

void WowSysMessageOutput::Enable() {
    if (!s_enabled && s_initialized && s_layer) {
        s_enabled = true;
    }
}

void WowSysMessageOutput::Disable() {
    if (s_enabled) {
        s_enabled = false;
    }
}

void WowSysMessageOutput::Show() {
    if (s_hidden) {
        s_hidden = false;
    }
}

void WowSysMessageOutput::Hide() {
    if (!s_hidden) {
        s_hidden = true;
    }
}

void WowSysMessageOutput::Output(const char* text, SYSMSG_TYPE severity) {
    if (!s_enabled) {
        return;
    }

    SYSMESSAGE& message = s_messages[s_first];
    message.m_time = OsGetAsyncTimeMs();
    SStrCopy(message.m_text, text, sizeof(message.m_text));

    float red;
    float green;
    float blue;
    SysMsgGetSeverityColor(severity, red, green, blue);

    message.m_color.a = 0xFF;
    s_moved = true;
    message.m_color.r = static_cast<uint8_t>(red * 255.0f);
    message.m_color.g = static_cast<uint8_t>(green * 255.0f);
    message.m_color.b = static_cast<uint8_t>(blue * 255.0f);

    s_first = (s_first + 1) % (sizeof(s_messages) / sizeof(s_messages[0]));

    ConsoleWrite(text, severity < SYSMSG_ERROR ? WARNING_COLOR : ERROR_COLOR);
}

void WowSysMessageOutput::Paint(void* param, const RECTF* rect, const RECTF* visible, float elapsedSec) {
    if (s_hidden) {
        return;
    }

    uint32_t now = OsGetAsyncTimeMs();

    for (uint32_t i = 0; i < sizeof(s_messages) / sizeof(s_messages[0]); i++) {
        SYSMESSAGE& message = s_messages[(s_first + i) % (sizeof(s_messages) / sizeof(s_messages[0]))];
        float offset = (i + 12) * 0.025f;
        C3Vector position(rect->left, rect->top - offset, 1.0f);
        bool created = false;

        if (message.m_text[0]) {
            if (message.m_string) {
                GxuFontDestroyString(message.m_string);
            }

            GxuFontCreateString(s_font, message.m_text, 0.0f, position, 1.0f, s_fontHeight, 0.0f, message.m_string, GxVJ_Middle, GxHJ_Left, 0x1F44, message.m_color, -0.45f, 1.0f);
            created = true;
            message.m_text[0] = 0;
        }

        if (!message.m_string) {
            continue;
        }

        uint32_t age = now - message.m_time;

        if (age > 13000) {
            GxuFontDestroyString(message.m_string);
            message.m_string = nullptr;

            continue;
        }

        if (age > 10000) {
            message.m_color.a = (13000 - age) / 12;
            GxuFontSetStringColor(message.m_string, message.m_color);
        }

        if (s_moved && !created) {
            C3Vector moved(rect->left, rect->top - offset, 0.0f);
            GxuFontSetStringPosition(message.m_string, moved);
        }

        GxuFontAddToBatch(s_batch, message.m_string);
    }

    GxuFontRenderBatch(s_batch);
    GxuFontClearBatch(s_batch);
    s_moved = false;
}

void WowSysMessageOutput::Initialize() {
    if (s_initialized) {
        return;
    }

    s_batch = GxuFontCreateBatch(false, false);

    if (!s_batch) {
        return;
    }

    s_font = TextBlockGetFontPtr(ScrnGetStockFont(STOCK_PERFFONT));

    if (!s_font) {
        return;
    }

    s_fontHeight = ScrnGetStockFontHeight(STOCK_PERFFONT);

    if (s_fontHeight == 0.0f) {
        return;
    }

    RECTF rect = { 0.0f, 0.0f, 1.0f, 1.0f };
    ScrnLayerCreate(&rect, 10.0f, SCRN_LAYER_TRANSPARENT | SCRN_LAYER_ORTHO | SCRN_LAYER_FULLSCREEN_VIEWPORT, nullptr, WowSysMessageOutput::Paint, &s_layer);

    if (!s_layer) {
        return;
    }

    SysMsgSetCallback(WowSysMessageOutput::Output);
    s_initialized = true;
}

void WowSysMessageOutput::Shutdown() {
    if (!s_initialized) {
        return;
    }

    s_initialized = false;
    SysMsgSetCallback(nullptr);

    if (s_batch) {
        GxuFontDestroyBatch(s_batch);
        s_batch = nullptr;
    }

    for (uint32_t i = 0; i < sizeof(s_messages) / sizeof(s_messages[0]); i++) {
        if (s_messages[i].m_string) {
            GxuFontDestroyString(s_messages[i].m_string);
        }
    }

    HandleClose(reinterpret_cast<HOBJECT>(s_layer));
}
