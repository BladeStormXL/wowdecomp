#include <cstdarg>
#include "engine/math/Color.h"
#include <cstdint>
#include <cstdio>
#include <malloc.h>
#include <new>
#include <typeinfo>
#include "game/app/console/ConsoleClient.h"
#include "engine/base/Coordinate.h"
#include "engine/base/Handle.h"
#include "engine/console/ConsoleCommand.h"
#include "engine/console/IConsole.h"
#include "engine/event/Event.h"
#include "engine/graphics/device/CGxDevice.h"
#include "engine/graphics/device/Gx.h"
#include "engine/graphics/fonts/GxuFont.h"
#include "engine/platform/OsClipboard.h"
#include "engine/platform/System.h"
#include "engine/graphics/screen/Scrn.h"
#include "engine/graphics/fonts/TextBlock.h"
#include "engine/storm/storm.h"
#include "engine/storm/SLock.h"
#include "engine/math/C3Vector.h"
#include "engine/math/CImVector.h"
#include "engine/math/geometry/CRect.h"
#include "game/app/console/ConsoleDevice.h"
#include "game/app/console/ConsoleClient.h"

static RECTF s_rect = { 0.0f, 1.0f, 1.0f, 1.0f };

static KEY s_consoleHotKey = KEY_TILDE;

static int32_t s_historyIndex = -1;

float s_fontHeight = 0.02f;

float s_consoleLines = 10.0f;

static RECTF s_hRect = { 0.0f, 0.0f, 1.0f, 1.0f };

uint32_t s_baseTextFlags = 8;

static const char* s_consoleCommandNames[] = { "fontcolor", "bgcolor", "highlightcolor", "fontsize", "font", "consolelines", "clear", "proportionaltext", "spacing", "settings", "default", "closeconsole", "repeat", "AppendLogToFile" };

static const char* s_consoleCommandHelp[] = { "[ColorClassName] [Red 0-255] [Green 0-255] [Blue 0-255]", "[alpha 0-255] [Red 0-255] [Green 0-255] [Blue 0-255]", "[alpha 0-255] [Red 0-255] [Green 0-255] [Blue 0-255]", "[15-50] arbitrary font size", "[fontname] make sure to use the .ttf file name", "[number] number of lines to show in the console", "Clears the console buffer", "Toggles fixed-width text characters", "[float] specifies inter-character spacing, in pixels", "Shows current font and console settings", "Resets all the font and console settings", "Closes the Console window", "Repeats a command", "[filename = ConsoleLogs/Log<Timestamp>.txt] [numLines = all]" };

static const COMMANDHANDLER s_consoleCommandHandlers[] = { ConsoleCommand_FontColor, ConsoleCommand_BackGroundColor, ConsoleCommand_HighLightColor, ConsoleCommand_FontSize, ConsoleCommand_Font, ConsoleCommand_BufferSize, ConsoleCommand_ClearConsole, ConsoleCommand_Proportional, ConsoleCommand_CharSpacing, ConsoleCommand_CurrentSettings, ConsoleCommand_DefaultSettings, ConsoleCommand_CloseConsole, ConsoleCommand_RepeatHandler, ConsoleCommand_AppendLogToFile };

TSList<CONSOLELINE, TSGetLink<CONSOLELINE> > s_linelist;

CImVector s_colorArray[NUM_COLORTYPES] = {
    { COLOR_WHITE_BGRA }, // DEFAULT_COLOR
    { COLOR_WHITE_BGRA }, // INPUT_COLOR
    { COLOR_GRAY_128_BGRA }, // ECHO_COLOR
    { COLOR_RED_BGRA }, // ERROR_COLOR
    { COLOR_YELLOW_BGRA }, // WARNING_COLOR
    { COLOR_WHITE_BGRA }, // GLOBAL_COLOR
    { COLOR_WHITE_BGRA }, // ADMIN_COLOR
    { COLOR_WHITE_ALPHA_128_BGRA }, // HIGHLIGHT_COLOR
    { COLOR_BLACK_ALPHA_192_BGRA }, // BACKGROUND_COLOR
};

static float s_caretpixheight;

static int32_t s_caret;

static char s_copyText[128];

static float s_caretpixwidth;

static CGxString* s_inputString;

static CONSOLELINE* s_currlineptr;

static HLAYER s_layerBackground;

char s_repeatBuffer[64];

char s_fontName[260];

uint32_t s_repeatCount;

static HLAYER s_layerText;

static CGxStringBatch* s_batch;

static char s_partial[256];

int32_t s_active;

uint32_t s_NumLines;

static int32_t s_completionMode;

static const char* s_completedCmd;

HTEXTFONT s_textFont;

enum CONSOLERESIZESTATE : int32_t {
    CS_NONE = 0,
    CS_STRETCH = 1,
    NUM_CONSOLERESIZESTATES = 2,
};

static CONSOLERESIZESTATE s_consoleResizeState;

enum HIGHLIGHTSTATE : int32_t {
    HS_NONE = 0,
    HS_HIGHLIGHTING = 1,
    HS_ENDHIGHLIGHT = 2,
    NUM_HIGHLIGHTSTATES = 3,
};

static HIGHLIGHTSTATE s_highlightState;

static float s_highlightHStart;

static float s_highlightHEnd;

static uint32_t s_highlightLeftCharIndex;

static uint32_t s_highlightRightCharIndex;

float s_charSpacing;

static const char* s_consoleMessage;

float s_consoleHeight = s_consoleLines * s_fontHeight;

static SCritSect s_critsect;

void GenerateNodeString(CONSOLELINE* node) {
    CGxFont* font = TextBlockGetFontPtr(s_textFont);

    if (!font || !node || !node->buffer || !node->buffer[0]) {
        return;
    }

    if (node->fontPointer) {
        GxuFontDestroyString(node->fontPointer);
    }

    C3Vector position(0.0f, 0.0f, 1.0f);
    GxuFontCreateString(font, reinterpret_cast<const char*>(node->buffer), s_fontHeight, position, 1.0f, s_fontHeight, 0.0f, node->fontPointer, GxVJ_Middle, GxHJ_Left, s_baseTextFlags, s_colorArray[node->colorType], s_charSpacing, 1.0f);
    STORM_ASSERT(node->fontPointer);
}

static void SetInputString(const char* text) {
    if (s_inputString) {
        GxuFontDestroyString(s_inputString);
    }

    s_inputString = nullptr;

    if (text && *text) {
        C3Vector position(0.0f, 0.0f, 1.0f);
        GxuFontCreateString(TextBlockGetFontPtr(s_textFont), text, s_fontHeight, position, 1.0f, s_fontHeight, 0.0f, s_inputString, GxVJ_Middle, GxHJ_Left, s_baseTextFlags, s_colorArray[INPUT_COLOR], s_charSpacing, 1.0f);
    }
}

static void ReserveInputSpace(CONSOLELINE* line, uint32_t chars) {
    if (line->chars + chars < line->charsalloc) {
        return;
    }

    do {
        line->charsalloc += 16;
    } while (line->chars + chars >= line->charsalloc);

    uint8_t* buffer = static_cast<uint8_t*>(SMemAlloc(line->charsalloc, __FILE__, __LINE__, 0));
    SStrCopy(reinterpret_cast<char*>(buffer), reinterpret_cast<const char*>(line->buffer), line->charsalloc);
    SMemFree(line->buffer, __FILE__, __LINE__, 0);
    line->buffer = buffer;
}

static void ResetHighlight() {
    s_highlightState = HS_NONE;
    s_hRect.right = 0.0f;
    s_hRect.left = 0.0f;
    s_hRect.top = 0.0f;
    s_hRect.bottom = 0.0f;
}

static void UpdateHighlight() {
    CGxFont* font = TextBlockGetFontPtr(s_textFont);
    uint32_t length = SStrLen(s_copyText);

    float left = s_highlightHStart >= s_highlightHEnd ? s_highlightHEnd : s_highlightHStart;
    float right = s_highlightHStart > s_highlightHEnd ? s_highlightHStart : s_highlightHEnd;

    if (left < 0.0f) {
        left = 0.0f;
    }

    if (right > 1.0f) {
        right = 1.0f;
    }

    s_highlightLeftCharIndex = GxuFontGetMaxCharsWithinWidth(font, s_copyText, s_fontHeight, left, length, &s_hRect.left, 0.0f, 1.0f, s_charSpacing, s_baseTextFlags);

    if (s_highlightLeftCharIndex) {
        s_highlightLeftCharIndex--;
    }

    if (s_hRect.left < 0.015) {
        s_hRect.left = 0.0f;
    }

    s_highlightRightCharIndex = GxuFontGetMaxCharsWithinWidth(font, s_copyText, s_fontHeight, right, length, &s_hRect.right, 0.0f, 1.0f, s_charSpacing, s_baseTextFlags);
}

static int32_t OnMouseUp(const void* data, void* param) {
    if (!EventIsKeyDown(s_consoleHotKey) && s_active) {
        s_highlightState = HS_ENDHIGHLIGHT;
        s_consoleResizeState = CS_NONE;
    }

    return 1;
}

static int32_t OnMouseMove(const void* data, void* param) {
    const EVENT_DATA_MOUSE* mouse = static_cast<const EVENT_DATA_MOUSE*>(data);

    if (EventIsKeyDown(s_consoleHotKey) || !s_active) {
        return 1;
    }

    if (s_consoleResizeState == CS_STRETCH) {
        s_consoleHeight = 1.0f - mouse->y;

        if (s_consoleHeight < s_fontHeight) {
            s_consoleHeight = s_fontHeight;
        }
    } else if (1.0f - s_consoleHeight > mouse->y) {
        return 1;
    }

    s_highlightHEnd = mouse->x;

    if (s_highlightState == HS_HIGHLIGHTING) {
        UpdateHighlight();
    }

    return 1;
}

static void MakeCommandCurrent(CONSOLELINE* line, const char* command) {
    line->inputpos = line->inputstart;
    line->chars = line->inputstart;
    line->buffer[line->inputstart] = 0;

    uint32_t length = SStrLen(command);
    ReserveInputSpace(line, length);
    SStrCopy(reinterpret_cast<char*>(line->buffer) + line->inputpos, command, STORM_MAX_STR);

    line->inputpos += length;
    line->chars = line->inputpos;
}

static void Backspace(CONSOLELINE* line) {
    if (line->inputpos <= line->inputstart) {
        return;
    }

    if (line->inputpos < line->chars) {
        memmove(&line->buffer[line->inputpos - 1], &line->buffer[line->inputpos], line->chars - line->inputpos + 1);
    } else {
        line->buffer[line->inputpos - 1] = 0;
    }

    line->inputpos--;
    line->chars--;
    SetInputString(reinterpret_cast<const char*>(line->buffer));
}

static void Delete(CONSOLELINE* line) {
    if (line->inputpos > line->chars) {
        return;
    }

    memmove(&line->buffer[line->inputpos], &line->buffer[line->inputpos + 1], line->chars - line->inputpos);
    line->chars--;
    SetInputString(reinterpret_cast<const char*>(line->buffer));
}

static void Up(CONSOLELINE* line) {
    if (s_historyIndex == ConsoleCommandHistoryDepth() - 1) {
        return;
    }

    int32_t index = s_historyIndex + 1;
    const char* command = ConsoleCommandHistory(index);

    if (command) {
        MakeCommandCurrent(line, command);
        s_historyIndex = index;
        SetInputString(reinterpret_cast<const char*>(line->buffer));
    }
}

static void Down(CONSOLELINE* line) {
    if (s_historyIndex == -1) {
        return;
    }

    int32_t index = s_historyIndex - 1;
    const char* command;

    if (index == -1) {
        command = "";
    } else {
        command = ConsoleCommandHistory(index);

        if (!command) {
            return;
        }
    }

    MakeCommandCurrent(line, command);
    s_historyIndex = index;
    SetInputString(reinterpret_cast<const char*>(line->buffer));
}

static int32_t OnKeyUp(const void* data, void* param) {
    if (static_cast<const EVENT_DATA_KEY*>(data)->key == s_consoleHotKey && IsConsoleEnabled()) {
        return 0;
    }

    return !s_active;
}

const char* GetConsoleMessage() {
    return s_consoleMessage;
}

void SetConsoleMessage(const char* message) {
    s_consoleMessage = message;
}

static int32_t EventCloseCallback(void* param) {
    EventPostCloseEx(EventGetCurrentContext());

    return 0;
}

CONSOLELINE::~CONSOLELINE() {
    if (this->buffer) {
        SMemFree(this->buffer, __FILE__, __LINE__, 0);
    }

    if (this->fontPointer) {
        GxuFontDestroyString(this->fontPointer);
    }
}

static void DrawBackground() {
    C3Vector position[4] = {
        C3Vector(s_rect.left, s_rect.bottom, 0.0f),
        C3Vector(s_rect.right, s_rect.bottom, 0.0f),
        C3Vector(s_rect.left, s_rect.top, 0.0f),
        C3Vector(s_rect.right, s_rect.top, 0.0f)
    };

    uint16_t indices[4] = { 0, 1, 2, 3 };

    g_theGxDevicePtr->RsPush();

    GxRsSet(GxRs_Lighting, 0);
    GxRsSet(GxRs_Fog, 0);
    GxRsSet(GxRs_DepthTest, 0);
    GxRsSet(GxRs_DepthWrite, 0);
    GxRsSet(GxRs_Culling, 0);
    GxRsSet(GxRs_PolygonOffset, 0.0f);
    GxRsSet(GxRs_BlendingMode, GxBlend_Alpha);
    GxRsDefault(GxRs_AlphaRef);

    GxPrimLockVertexPtrs(4, position, sizeof(C3Vector), nullptr, 0, &s_colorArray[BACKGROUND_COLOR], 0, nullptr, 0, nullptr, 0, nullptr, 0);
    GxDrawLockedElements(GxPrim_TriangleStrip, 4, indices);
    GxPrimUnlockVertexPtrs();

    g_theGxDevicePtr->RsPop();
}

static void DrawHighLight() {
    C3Vector position[4] = {
        C3Vector(s_hRect.left, s_hRect.bottom, 0.0f),
        C3Vector(s_hRect.right, s_hRect.bottom, 0.0f),
        C3Vector(s_hRect.left, s_hRect.top, 0.0f),
        C3Vector(s_hRect.right, s_hRect.top, 0.0f)
    };

    uint16_t indices[4] = { 0, 1, 2, 3 };

    g_theGxDevicePtr->RsPush();

    GxRsSet(GxRs_Lighting, 0);
    GxRsSet(GxRs_BlendingMode, GxBlend_Alpha);
    GxRsDefault(GxRs_AlphaRef);

    GxPrimLockVertexPtrs(4, position, sizeof(C3Vector), nullptr, 0, &s_colorArray[HIGHLIGHT_COLOR], 0, nullptr, 0, nullptr, 0, nullptr, 0);
    GxDrawLockedElements(GxPrim_TriangleStrip, 4, indices);
    GxPrimUnlockVertexPtrs();

    g_theGxDevicePtr->RsPop();
}

static void DrawCaret(const C3Vector& caretpos) {
    C3Vector position[4] = {
        C3Vector(caretpos.x, caretpos.y, 0.0f),
        C3Vector(caretpos.x + s_caretpixwidth * 2.0f, caretpos.y, 0.0f),
        C3Vector(caretpos.x, caretpos.y + s_fontHeight, 0.0f),
        C3Vector(caretpos.x + s_caretpixwidth * 2.0f, caretpos.y + s_fontHeight, 0.0f)
    };

    uint16_t indices[4] = { 0, 1, 2, 3 };

    g_theGxDevicePtr->RsPush();

    GxRsSet(GxRs_Lighting, 0);
    GxRsSet(GxRs_Fog, 0);
    GxRsSet(GxRs_DepthTest, 0);
    GxRsSet(GxRs_DepthWrite, 0);
    GxRsSet(GxRs_Culling, 0);
    GxRsSet(GxRs_PolygonOffset, 0.0f);
    GxRsSet(GxRs_BlendingMode, GxBlend_Alpha);
    GxRsDefault(GxRs_AlphaRef);

    GxPrimLockVertexPtrs(4, position, sizeof(C3Vector), nullptr, 0, &s_colorArray[INPUT_COLOR], 0, nullptr, 0, nullptr, 0, nullptr, 0);
    GxDrawLockedElements(GxPrim_TriangleStrip, 4, indices);
    GxPrimUnlockVertexPtrs();

    g_theGxDevicePtr->RsPop();
}

static void PaintBackground(void* param, const RECTF* rect, const RECTF* visible, float elapsedSec) {
    if (s_rect.bottom < 1.0f) {
        DrawBackground();

        if (s_highlightState) {
            DrawHighLight();
        }
    }
}

static void EnforceMaxLines() {
    if (s_NumLines <= 256) {
        return;
    }

    CONSOLELINE* node = s_linelist.Tail();

    if (node == s_currlineptr) {
        s_currlineptr = s_linelist.Prev(node);
        STORM_ASSERT(s_currlineptr);
    }

    node->~CONSOLELINE();
    SMemFree(node, typeid(CONSOLELINE).name(), SLOG_OBJECT, 0);
    s_NumLines--;
}

static CONSOLELINE* GetInputLine() {
    CONSOLELINE* head = s_linelist.Head();

    if (head && head->inputpos) {
        return head;
    }

    CONSOLELINE* line = s_linelist.NewNode(TSLIST_LINK_AFTER, 0, 0);

    line->charsalloc = 16;
    line->buffer = static_cast<uint8_t*>(SMemAlloc(line->charsalloc, __FILE__, __LINE__, 0));
    SStrCopy(reinterpret_cast<char*>(line->buffer), "> ", line->charsalloc);
    SetInputString(reinterpret_cast<const char*>(line->buffer));

    uint32_t length = SStrLen(reinterpret_cast<const char*>(line->buffer));
    s_NumLines++;
    line->chars = line->inputpos = line->inputstart = length;
    line->colorType = INPUT_COLOR;

    s_currlineptr = line;
    EnforceMaxLines();

    return line;
}

static void PaintText(void* param, const RECTF* rect, const RECTF* visible, float elapsedSec) {
    static float carettime;

    if (s_rect.bottom >= 1.0f) {
        return;
    }

    carettime += elapsedSec;

    if ((s_caret && carettime >= 0.3f) || (!s_caret && carettime >= 0.2f)) {
        carettime = 0.0f;
        s_caret = !s_caret;
    }

    CONSOLELINE* lineptr = GetInputLine();
    C3Vector position(s_rect.left, s_fontHeight * 0.75f + s_rect.bottom, 1.0f);

    GxuFontClearBatch(s_batch);

    if (s_inputString) {
        GxuFontSetStringPosition(s_inputString, position);
        GxuFontAddToBatch(s_batch, s_inputString);
    }

    if (lineptr->inputpos) {
        C3Vector caretpos = position;
        GxuFontGetTextExtent(TextBlockGetFontPtr(s_textFont), reinterpret_cast<const char*>(lineptr->buffer), lineptr->inputpos, s_fontHeight, &caretpos.x, 0.0f, 1.0f, s_charSpacing, s_baseTextFlags);
        DrawCaret(caretpos);
    }

    position.y += s_fontHeight;

    for (CONSOLELINE* ptr = s_currlineptr; !s_linelist.IsEnd(ptr) && position.y < 1.0f; ptr = ptr->RawNext()) {
        if (ptr->fontPointer && ptr != lineptr) {
            GxuFontSetStringPosition(ptr->fontPointer, position);
            GxuFontAddToBatch(s_batch, ptr->fontPointer);
            position.y += s_fontHeight;
        }
    }

    GxuFontRenderBatch(s_batch);
}

static CONSOLELINE* GetLineAtMousePosition(float y) {
    int32_t lineIndex = static_cast<int32_t>((s_consoleHeight - (1.0f - y)) / s_fontHeight);

    if (lineIndex == 1) {
        return s_linelist.Head();
    }

    if (s_currlineptr != s_linelist.Head()) {
        lineIndex--;
    }

    for (CONSOLELINE* line = s_currlineptr; !s_linelist.IsEnd(line); line = line->RawNext()) {
        if (lineIndex <= 1) {
            return line;
        }

        lineIndex--;
    }

    return nullptr;
}

static void PasteInInputLine(const char* text) {
    int32_t length = SStrLen(text);

    if (!length) {
        return;
    }

    CONSOLELINE* line = GetInputLine();
    ReserveInputSpace(line, length);

    if (line->inputpos >= line->chars) {
        for (int32_t i = 0; i < length; i++) {
            line->buffer[line->inputpos] = text[i];
            line->inputpos++;
        }

        line->buffer[line->inputpos] = 0;
        line->chars = line->inputpos;
    } else if (length > 1) {
        char* tail = static_cast<char*>(SMemAlloc(line->charsalloc, __FILE__, __LINE__, 0));
        SStrCopy(tail, reinterpret_cast<const char*>(line->buffer) + line->inputpos, STORM_MAX_STR);

        char* head = static_cast<char*>(SMemAlloc(line->charsalloc, __FILE__, __LINE__, 0));
        SStrCopy(head, reinterpret_cast<const char*>(line->buffer), STORM_MAX_STR);
        head[line->inputpos] = 0;

        SStrPack(head, text, line->charsalloc);
        line->inputpos = SStrLen(head);
        SStrPack(head, tail, line->charsalloc);

        SStrCopy(reinterpret_cast<char*>(line->buffer), head, STORM_MAX_STR);
        line->chars = SStrLen(reinterpret_cast<const char*>(line->buffer));

        if (tail) {
            SMemFree(tail, __FILE__, __LINE__, 0);
        }

        if (head) {
            SMemFree(head, __FILE__, __LINE__, 0);
        }
    } else {
        memmove(&line->buffer[line->inputpos + 1], &line->buffer[line->inputpos], line->chars - line->inputpos + 1);
        line->buffer[line->inputpos] = *text;
        line->inputpos++;
        line->chars++;
    }

    SetInputString(reinterpret_cast<const char*>(line->buffer));
}

static int32_t OnChar(const void* data, void* param) {
    if (EventIsKeyDown(s_consoleHotKey) && IsConsoleEnabled()) {
        return 0;
    }

    if (!s_active) {
        return 1;
    }

    char character[2];
    character[0] = static_cast<char>(static_cast<const EVENT_DATA_CHAR*>(data)->ch);
    character[1] = 0;

    PasteInInputLine(character);
    ResetHighlight();

    return 0;
}

static int32_t OnMouseDown(const void* data, void* param) {
    const EVENT_DATA_MOUSE* mouse = static_cast<const EVENT_DATA_MOUSE*>(data);

    if (EventIsKeyDown(s_consoleHotKey) || !s_active) {
        return 1;
    }

    if (1.0f - s_consoleHeight > mouse->y) {
        return 1;
    }

    float height = s_consoleHeight >= 1.0f ? 1.0f : s_consoleHeight;
    float y = 1.0f - mouse->y;

    if (y >= height - s_fontHeight * 0.75f && s_consoleHeight >= y) {
        ResetHighlight();
        s_consoleResizeState = CS_STRETCH;

        return 0;
    }

    ResetHighlight();

    CONSOLELINE* line = GetLineAtMousePosition(mouse->y);

    if (!line) {
        s_copyText[0] = 0;

        return 0;
    }

    SStrCopy(s_copyText, reinterpret_cast<const char*>(line->buffer), sizeof(s_copyText));
    s_highlightState = HS_HIGHLIGHTING;

    int32_t lineIndex = static_cast<int32_t>((s_consoleHeight - y) / s_fontHeight - 1.0f);
    s_hRect.top = 1.0f - (s_consoleHeight - s_fontHeight * 0.75f - s_fontHeight - lineIndex * s_fontHeight);
    s_hRect.bottom = s_hRect.top - s_fontHeight;

    s_highlightHStart = mouse->x;
    s_highlightHEnd = mouse->x;
    UpdateHighlight();

    return 0;
}

static int32_t OnKeyDownRepeat(const void* data, void* param) {
    const EVENT_DATA_KEY* key = static_cast<const EVENT_DATA_KEY*>(data);

    if (key->key == s_consoleHotKey && IsConsoleEnabled()) {
        s_active = !s_active;

        return 0;
    }

    if (EventIsKeyDown(s_consoleHotKey) || !s_active) {
        return 1;
    }

    CONSOLELINE* line = GetInputLine();

    switch (key->key) {
        case KEY_BACKSPACE:
            Backspace(line);
            break;

        case KEY_LEFT:
            if (line->inputpos > line->inputstart) {
                line->inputpos--;
            }

            break;

        case KEY_UP:
            Up(line);
            break;

        case KEY_RIGHT:
            if (line->inputpos < line->chars) {
                line->inputpos++;
            }

            break;

        case KEY_DOWN:
            Down(line);
            break;

        case KEY_DELETE:
            Delete(line);
            break;

        case KEY_PAGEUP:
            if (key->metaKeyState & META_KEY_SHIFT) {
                CONSOLELINE* ptr = s_currlineptr;

                for (int32_t i = 0; i < 10 && ptr; i++) {
                    CONSOLELINE* next = ptr->Next();

                    if (next) {
                        ptr = next;
                    }
                }

                if (ptr) {
                    s_currlineptr = ptr;
                }
            } else {
                if (s_currlineptr == s_linelist.Head()) {
                    s_currlineptr = s_currlineptr->Next();
                }

                if (s_currlineptr) {
                    CONSOLELINE* next = s_currlineptr->Next();

                    if (next) {
                        s_currlineptr = next;
                    }
                }
            }

            break;

        case KEY_PAGEDOWN:
            if (key->metaKeyState & META_KEY_SHIFT) {
                CONSOLELINE* ptr = s_currlineptr;

                for (int32_t i = 0; i < 10 && ptr; i++) {
                    CONSOLELINE* prev = ptr->m_link.Prev();

                    if (prev) {
                        ptr = prev;
                    }
                }

                if (ptr) {
                    s_currlineptr = ptr;
                }
            } else {
                if (s_currlineptr == s_linelist.Head()) {
                    s_currlineptr = s_currlineptr->Next();
                }

                if (s_currlineptr) {
                    CONSOLELINE* prev = s_currlineptr->m_link.Prev();

                    if (prev) {
                        s_currlineptr = prev;
                    }
                }
            }

            break;

        default:
            break;
    }

    if (key->key != KEY_TAB && key->key != KEY_LSHIFT && key->key != KEY_RSHIFT && key->key != KEY_LALT && key->key != KEY_RALT && !(key->metaKeyState & META_KEY_CONTROL)) {
        s_completionMode = 0;
        ResetHighlight();
    }

    return 0;
}

void ConsoleWrite(const char* str, COLOR_T color) {
    if (!str || !*str || !ConsoleDeviceExists() || !s_textFont) {
        return;
    }

    s_critsect.Enter();

    CONSOLELINE* node = s_linelist.NewNode(TSLIST_NEWNODE_UNLINKED, 0, 0);
    CONSOLELINE* head = s_linelist.Head();

    if (head && head->inputpos) {
        s_linelist.LinkNode(node, TSLIST_LINK_AFTER, head);
    } else {
        s_linelist.LinkToHead(node);
    }

    size_t length = SStrLen(str) + 1;
    node->chars = length;
    node->charsalloc = length;
    node->buffer = static_cast<uint8_t*>(SMemAlloc(length, __FILE__, __LINE__, 0));
    SStrCopy(reinterpret_cast<char*>(node->buffer), str, STORM_MAX_STR);
    node->colorType = color;

    GenerateNodeString(node);
    s_NumLines++;
    EnforceMaxLines();

    s_critsect.Leave();
}

void ConsoleWriteA(const char* format, COLOR_T color, ...) {
    if (!format || !*format || !ConsoleDeviceExists()) {
        return;
    }

    char buffer[1024];
    va_list args;
    va_start(args, color);
    SStrVPrintf(buffer, sizeof(buffer), format, args);
    ConsoleWrite(buffer, color);
    va_end(args);
}

void ConsolePrintf(const char* format, ...) {
    if (!format || !*format || !ConsoleDeviceExists()) {
        return;
    }

    char buffer[4096];
    va_list args;
    va_start(args, format);
    SStrVPrintf(buffer, sizeof(buffer), format, args);
    ConsoleWrite(buffer, DEFAULT_COLOR);
    va_end(args);
}

void ConsoleCommandExecute(const char* commandLine, int32_t addToHistory) {
    if (s_execState == EXECMODE::EM_RECORDING || s_execState == EXECMODE::EM_PROMPTOVERWRITE || s_execState == EXECMODE::EM_APPEND) {
        if (!AddLineToExecFile(commandLine)) {
            return;
        }
    }

    while (*commandLine == ' ') {
        commandLine++;
    }

    if (addToHistory) {
        const char* last = ConsoleCommandHistory(0);

        if (!last || SStrCmp(commandLine, last, STORM_MAX_STR)) {
            AddToHistory(commandLine);
        }
    }

    char* arguments = static_cast<char*>(SMemAlloc(1024, __FILE__, __LINE__, 0));
    const char* command;
    CONSOLECOMMAND* entry = ParseCommand(commandLine, &command, arguments, 1024);

    if (!entry) {
        if (g_defaultCommand) {
            if (g_defaultCommand(command, arguments)) {
                goto done;
            }
        } else {
            entry = g_consoleCommandHash.Ptr("run");

            if (!entry) {
                ConsoleWrite("Unknown command", DEFAULT_COLOR);
                goto done;
            }

            command = "";
            SStrCopy(arguments, commandLine, STORM_MAX_STR);
        }
    }

    OsValidateFunctionPointer(reinterpret_cast<const void*>(entry->m_handler));
    entry->m_handler(command, arguments);

done:
    if (arguments) {
        delete[] arguments;
    }
}

static int32_t OnIdle(const void* data, void* param) {
    float finalPos = s_active ? 1.0f - s_consoleHeight : 1.0f;

    if (finalPos > 1.0f) {
        finalPos = 1.0f;
    } else if (!(finalPos > 0.0f)) {
        finalPos = 0.0f;
    }

    if (s_repeatCount && s_repeatBuffer[0]) {
        ConsoleCommandExecute(s_repeatBuffer, 0);
        s_repeatCount--;
    }

    if (s_rect.bottom == finalPos) {
        return 1;
    }

    if (s_consoleResizeState) {
        s_rect.bottom = finalPos;
    } else {
        float direction = s_rect.bottom > finalPos ? -1.0f : 1.0f;
        float elapsedSec = static_cast<const EVENT_DATA_IDLE*>(data)->elapsedSec;

        if (s_active) {
            float bottom = s_rect.bottom + direction * elapsedSec * 5.0f;
            s_rect.bottom = finalPos > bottom ? finalPos : bottom;
        } else {
            float bottom = s_rect.bottom + direction * elapsedSec * 5.0f;
            s_rect.bottom = finalPos < bottom ? finalPos : bottom;
        }
    }

    ScrnLayerSetRect(s_layerBackground, &s_rect);
    ScrnLayerSetRect(s_layerText, &s_rect);

    return 1;
}

static int32_t OnKeyDown(const void* data, void* param) {
    const EVENT_DATA_KEY* key = static_cast<const EVENT_DATA_KEY*>(data);

    if (key->key == s_consoleHotKey && IsConsoleEnabled()) {
        s_active = !s_active;

        if (!s_active) {
            ResetHighlight();
        }

        return 0;
    }

    if (EventIsKeyDown(s_consoleHotKey) || !s_active) {
        return 1;
    }

    CONSOLELINE* line = GetInputLine();

    switch (key->key) {
        case KEY_ESCAPE:
            if (line->inputpos > line->inputstart) {
                line->inputpos = line->inputstart;
                line->chars = line->inputstart;
                line->buffer[line->inputstart] = 0;
                SetInputString(reinterpret_cast<const char*>(line->buffer));
            } else {
                s_active = 0;
            }

            break;

        case KEY_ENTER:
            if (line->inputpos > line->inputstart) {
                line->inputpos = 0;
                GenerateNodeString(line);
                ConsoleCommandExecute(reinterpret_cast<const char*>(line->buffer) + line->inputstart, 1);
                s_historyIndex = -1;
            }

            break;

        case KEY_BACKSPACE:
            Backspace(line);
            break;

        case KEY_TAB:
            if (!s_completionMode) {
                s_completedCmd = nullptr;
                s_completionMode = 1;
                SStrCopy(s_partial, reinterpret_cast<const char*>(line->buffer) + line->inputstart, STORM_MAX_STR);
            }

            if (ConsoleCommandComplete(s_partial, &s_completedCmd, (key->metaKeyState & META_KEY_SHIFT) != 0)) {
                MakeCommandCurrent(line, s_completedCmd);
            }

            SetInputString(reinterpret_cast<const char*>(line->buffer));
            break;

        case KEY_LEFT:
            if (line->inputpos > line->inputstart) {
                line->inputpos--;
            }

            break;

        case KEY_UP:
            Up(line);
            break;

        case KEY_RIGHT:
            if (line->inputpos < line->chars) {
                line->inputpos++;
            }

            break;

        case KEY_DOWN:
            Down(line);
            break;

        case KEY_DELETE:
            Delete(line);
            break;

        case KEY_HOME:
            if (key->metaKeyState & META_KEY_CONTROL) {
                s_currlineptr = s_linelist.Tail();
            } else if (line->inputpos > line->inputstart) {
                line->inputpos = line->inputstart;
            }

            break;

        case KEY_END:
            if (key->metaKeyState & META_KEY_CONTROL) {
                s_currlineptr = s_linelist.Head();
            } else if (line->inputpos < line->chars) {
                line->inputpos = line->chars;
            }

            break;

        case KEY_PAGEUP:
            if (key->metaKeyState & META_KEY_SHIFT) {
                CONSOLELINE* ptr = s_currlineptr;

                for (int32_t i = 0; i < 10 && ptr; i++) {
                    CONSOLELINE* next = ptr->Next();

                    if (next) {
                        ptr = next;
                    }
                }

                if (ptr) {
                    s_currlineptr = ptr;
                }
            } else {
                if (s_currlineptr == s_linelist.Head()) {
                    s_currlineptr = s_currlineptr->Next();
                }

                if (s_currlineptr) {
                    CONSOLELINE* next = s_currlineptr->Next();

                    if (next) {
                        s_currlineptr = next;
                    }
                }
            }

            break;

        case KEY_PAGEDOWN:
            if (key->metaKeyState & META_KEY_SHIFT) {
                CONSOLELINE* ptr = s_currlineptr;

                for (int32_t i = 0; i < 10 && ptr; i++) {
                    CONSOLELINE* prev = ptr->m_link.Prev();

                    if (prev) {
                        ptr = prev;
                    }
                }

                if (ptr) {
                    s_currlineptr = ptr;
                }
            } else {
                if (s_currlineptr == s_linelist.Head()) {
                    s_currlineptr = s_currlineptr->Next();
                }

                if (s_currlineptr) {
                    CONSOLELINE* prev = s_currlineptr->m_link.Prev();

                    if (prev) {
                        s_currlineptr = prev;
                    }
                }
            }

            break;

        case 'C':
            if (key->metaKeyState & META_KEY_CONTROL) {
                if (s_copyText[0]) {
                    char buffer[128];
                    uint32_t length = s_highlightRightCharIndex - s_highlightLeftCharIndex;

                    if (length >= sizeof(buffer) - 1) {
                        length = sizeof(buffer) - 1;
                    }

                    memcpy(buffer, &s_copyText[s_highlightLeftCharIndex], length);
                    buffer[length] = 0;
                    OsClipboardPutString(buffer);
                }

                ResetHighlight();
            }

            break;

        case 'V':
            if (key->metaKeyState & META_KEY_CONTROL) {
                char* text = OsClipboardGetString();

                if (text) {
                    PasteInInputLine(text);
                    SMemFree(text, __FILE__, __LINE__, 0);
                    ResetHighlight();
                }
            }

            break;

        default:
            break;
    }

    if (key->key != KEY_TAB && key->key != KEY_LSHIFT && key->key != KEY_RSHIFT && key->key != KEY_LALT && key->key != KEY_RALT && !(key->metaKeyState & META_KEY_CONTROL)) {
        s_completionMode = 0;
        ResetHighlight();
    }

    return 0;
}

static void RegisterHandlers() {
    EventRegisterEx(EVENT_ID_CHAR, OnChar, nullptr, 7.0f);
    EventRegisterEx(EVENT_ID_IDLE, OnIdle, nullptr, 7.0f);
    EventRegisterEx(EVENT_ID_KEYDOWN, OnKeyDown, nullptr, 7.0f);
    EventRegisterEx(EVENT_ID_KEYUP, OnKeyUp, nullptr, 7.0f);
    EventRegisterEx(EVENT_ID_KEYDOWN_REPEATING, OnKeyDownRepeat, nullptr, 7.0f);
    EventRegisterEx(EVENT_ID_MOUSEDOWN, OnMouseDown, nullptr, 7.0f);
    EventRegisterEx(EVENT_ID_MOUSEUP, OnMouseUp, nullptr, 7.0f);
    EventRegisterEx(EVENT_ID_MOUSEMOVE, OnMouseMove, nullptr, 7.0f);
}

static void UnregisterHandlers() {
    EventUnregister(EVENT_ID_CHAR, OnChar);
    EventUnregister(EVENT_ID_IDLE, OnIdle);
    EventUnregister(EVENT_ID_KEYDOWN, OnKeyDown);
    EventUnregister(EVENT_ID_KEYDOWN_REPEATING, OnKeyDownRepeat);
    EventUnregister(EVENT_ID_KEYUP, OnKeyUp);
    EventUnregister(EVENT_ID_MOUSEDOWN, OnMouseDown);
    EventUnregister(EVENT_ID_MOUSEUP, OnMouseUp);
    EventUnregister(EVENT_ID_MOUSEMOVE, OnMouseMove);
}

void ConsoleScreenInitialize(const char* title) {
    CRect windowSize;
    g_theGxDevicePtr->CapsWindowSize(windowSize);

    float width = windowSize.maxX - windowSize.minX;
    s_caretpixwidth = width == 0.0f ? 1.0f : 1.0f / width;

    float height = windowSize.maxY - windowSize.minY;
    s_caretpixheight = height == 0.0f ? 1.0f : 1.0f / height;

    SStrCopy(s_fontName, "Fonts\\ARIALN.ttf", sizeof(s_fontName));
    s_textFont = TextBlockGenerateFont(s_fontName, 0, NDCToDDCHeight(s_fontHeight));

    ScrnLayerCreate(&s_rect, 6.0f, SCRN_LAYER_TRANSPARENT | SCRN_LAYER_ORTHO, nullptr, PaintBackground, &s_layerBackground);
    ScrnLayerCreate(&s_rect, 7.0f, SCRN_LAYER_TRANSPARENT | SCRN_LAYER_ORTHO, nullptr, PaintText, &s_layerText);

    RegisterHandlers();

    for (uint32_t i = 0; i < sizeof(s_consoleCommandNames) / sizeof(s_consoleCommandNames[0]); i++) {
        ConsoleCommandRegister(s_consoleCommandNames[i], s_consoleCommandHandlers[i], CATEGORY_CONSOLE, s_consoleCommandHelp[i]);
    }

    EventSetConfirmCloseCallback(EventCloseCallback, nullptr);
    ConsoleCommandExecute("ver", 1);
    s_batch = GxuFontCreateBatch(false, false);
}

void ConsoleScreenDestroy() {
    EventSetConfirmCloseCallback(nullptr, nullptr);
    UnregisterHandlers();
    HandleClose(reinterpret_cast<HOBJECT>(s_textFont));
    HandleClose(reinterpret_cast<HOBJECT>(s_layerBackground));
    HandleClose(reinterpret_cast<HOBJECT>(s_layerText));
    s_linelist.Clear();

    if (s_batch) {
        GxuFontDestroyBatch(s_batch);
    }

    s_batch = nullptr;

    if (s_inputString) {
        GxuFontDestroyString(s_inputString);
    }

    s_inputString = nullptr;
}

void SetConsoleKey(KEY key) {
    s_consoleHotKey = key;
}

void ConsolePostClose() {
    EventPostCloseEx(EventGetCurrentContext());
}

int32_t ConsoleGetActive() {
    return s_active;
}

int32_t ConsoleCommand_CloseConsole(const char* command, const char* arguments) {
    s_active = 0;

    return 0;
}

int32_t ConsoleCommand_RepeatHandler(const char* command, const char* arguments) {
    if (!arguments || !*arguments) {
        s_repeatCount = 0;

        return 1;
    }

    char* buffer = static_cast<char*>(alloca(SStrLen(arguments) + 1));
    SStrCopy(buffer, arguments, SStrLen(arguments) + 1);

    char* repeatCommand = buffer;

    while (*repeatCommand && *repeatCommand != '\t' && *repeatCommand != ' ') {
        repeatCommand++;
    }

    if (*repeatCommand) {
        *repeatCommand++ = 0;
    }

    uint32_t count = SStrToUnsigned(buffer);

    if (count && repeatCommand && *repeatCommand) {
        SStrPrintf(s_repeatBuffer, sizeof(s_repeatBuffer), "%s", repeatCommand);
        s_repeatCount = count;
    }

    return 1;
}

int32_t ConsoleCommand_ClearConsole(const char* command, const char* arguments) {
    s_NumLines = 0;
    s_linelist.Clear();

    return 1;
}

int32_t ConsoleCommand_Proportional(const char* command, const char* arguments) {
    s_baseTextFlags ^= 0x10;

    for (CONSOLELINE* line = s_linelist.Head(); line; line = s_linelist.Next(line)) {
        GenerateNodeString(line);
    }

    return 1;
}

int32_t ConsoleCommand_CharSpacing(const char* command, const char* arguments) {
    s_charSpacing = arguments && *arguments ? SStrToFloat(arguments) : 0.0f;

    for (CONSOLELINE* line = s_linelist.Head(); line; line = s_linelist.Next(line)) {
        GenerateNodeString(line);
    }

    return 1;
}

int32_t ConsoleCommand_DefaultSettings(const char* command, const char* arguments) {
    s_fontHeight = 0.02f;

    s_colorArray[INPUT_COLOR] = { COLOR_WHITE_BGRA };
    s_colorArray[DEFAULT_COLOR] = { COLOR_WHITE_BGRA };
    s_colorArray[ECHO_COLOR] = { COLOR_GRAY_128_BGRA };
    s_colorArray[ERROR_COLOR] = { COLOR_RED_BGRA };
    s_colorArray[WARNING_COLOR] = { COLOR_YELLOW_BGRA };
    s_colorArray[GLOBAL_COLOR] = { COLOR_WHITE_BGRA };
    s_colorArray[ADMIN_COLOR] = { COLOR_WHITE_BGRA };
    s_colorArray[BACKGROUND_COLOR] = { COLOR_BLACK_ALPHA_192_BGRA };
    s_colorArray[HIGHLIGHT_COLOR] = { COLOR_WHITE_ALPHA_128_BGRA };

    SStrCopy(s_fontName, "Fonts\\ARIALN.ttf", sizeof(s_fontName));

    if (s_textFont) {
        HandleClose(reinterpret_cast<HOBJECT>(s_textFont));
    }

    s_textFont = TextBlockGenerateFont(s_fontName, 0, NDCToDDCHeight(s_fontHeight));

    for (CONSOLELINE* line = s_linelist.Head(); line; line = s_linelist.Next(line)) {
        GenerateNodeString(line);
    }

    s_consoleLines = 10.0f;
    s_consoleHeight = s_consoleLines * s_fontHeight;

    return 1;
}

int32_t ConsoleCommand_FontSize(const char* command, const char* arguments) {
    float height = SStrToFloat(arguments) * 0.001f;

    if (height < 0.01f) {
        height = 0.01f;
    } else if (height > 0.05f) {
        height = 0.05f;
    }

    s_fontHeight = height;

    if (s_textFont) {
        HandleClose(reinterpret_cast<HOBJECT>(s_textFont));
    }

    s_textFont = TextBlockGenerateFont(s_fontName, 0, NDCToDDCHeight(s_fontHeight));

    s_consoleLines = s_consoleHeight / s_fontHeight;
    s_consoleHeight = s_fontHeight * s_consoleLines;

    for (CONSOLELINE* line = s_linelist.Head(); line; line = s_linelist.Next(line)) {
        GenerateNodeString(line);
    }

    return 1;
}

int32_t ConsoleCommand_Font(const char* command, const char* arguments) {
    char fontName[260] = "Fonts\\";
    SStrPack(fontName, arguments, sizeof(fontName));
    SStrPack(fontName, ".ttf", sizeof(fontName));

    HTEXTFONT font = TextBlockGenerateFont(fontName, 0, NDCToDDCHeight(s_fontHeight));

    if (font) {
        if (s_textFont) {
            HandleClose(reinterpret_cast<HOBJECT>(s_textFont));
        }

        s_textFont = font;
        SStrCopy(s_fontName, fontName, STORM_MAX_STR);
    }

    for (CONSOLELINE* line = s_linelist.Head(); line; line = s_linelist.Next(line)) {
        GenerateNodeString(line);
    }

    return 1;
}

int32_t ConsoleCommand_CurrentSettings(const char* command, const char* arguments) {
    char buffer[260];

    SStrPrintf(buffer, sizeof(buffer), "Font Height is %f", s_fontHeight);
    ConsoleWrite(buffer, DEFAULT_COLOR);

    SStrPrintf(buffer, sizeof(buffer), "Font Name is %s", s_fontName);
    ConsoleWrite(buffer, DEFAULT_COLOR);

    SStrPrintf(buffer, sizeof(buffer), "Number of Console Lines %f", s_consoleLines);
    ConsoleWrite(buffer, DEFAULT_COLOR);

    return 1;
}

int32_t ConsoleCommand_FontColor(const char* command, const char* arguments) {
    char colorClass[64];
    uint32_t red;
    uint32_t green;
    uint32_t blue;

    if (sscanf(arguments, "%s %d %d %d", colorClass, &red, &green, &blue) != 4) {
        ConsoleWrite("Invalid number of parameters", ERROR_COLOR);
        ConsoleCommandWriteHelp(command);

        return 0;
    }

    int32_t colorType;

    if (!SStrCmpI(colorClass, "input", STORM_MAX_STR)) {
        colorType = INPUT_COLOR;
    } else if (!SStrCmpI(colorClass, "default", STORM_MAX_STR)) {
        colorType = DEFAULT_COLOR;
    } else if (!SStrCmpI(colorClass, "echo", STORM_MAX_STR)) {
        colorType = ECHO_COLOR;
    } else if (!SStrCmpI(colorClass, "error", STORM_MAX_STR)) {
        colorType = ERROR_COLOR;
    } else if (!SStrCmpI(colorClass, "warning", STORM_MAX_STR)) {
        colorType = WARNING_COLOR;
    } else if (!SStrCmpI(colorClass, "admin", STORM_MAX_STR)) {
        colorType = ADMIN_COLOR;
    } else if (!SStrCmpI(colorClass, "global", STORM_MAX_STR)) {
        colorType = GLOBAL_COLOR;
    } else {
        ConsoleWrite("Unknown color class. Choose 'input','echo','warning','admin',or 'global' as the first parameter", ERROR_COLOR);

        return 0;
    }

    if (red > 0xFF || green > 0xFF || blue > 0xFF) {
        ConsoleWrite("One or more colors are not in the 0 to 255 range or missing.", ERROR_COLOR);
        ConsoleWrite("Make sure to specify the red, green and blue colors.", ERROR_COLOR);

        return 0;
    }

    CImVector color;
    color.b = blue;
    color.g = green;
    color.r = red;
    color.a = 0xFF;

    if (colorType < NUM_COLORTYPES) {
        s_colorArray[colorType] = color;
    }

    for (CONSOLELINE* line = s_linelist.Head(); line; line = s_linelist.Next(line)) {
        if (line->colorType == colorType && line->fontPointer) {
            GxuFontSetStringColor(line->fontPointer, color);
        }
    }

    return 1;
}

int32_t ConsoleCommand_BufferSize(const char* command, const char* arguments) {
    if (!arguments || !*arguments) {
        ConsoleWrite("Please specify how many lines to display", ERROR_COLOR);

        return 1;
    }

    float lines;

    if (sscanf(arguments, "%f", &lines) != 1) {
        ConsoleWrite("Invalid number of parameters", ERROR_COLOR);
        ConsoleCommandWriteHelp(command);

        return 0;
    }

    if (lines == 0.0f) {
        return 0;
    }

    s_consoleLines = lines;
    s_consoleHeight = lines * s_fontHeight;

    return 1;
}

int32_t ConsoleCommand_BackGroundColor(const char* command, const char* arguments) {
    uint32_t alpha;
    uint32_t red;
    uint32_t green;
    uint32_t blue;

    if (sscanf(arguments, "%d %d %d %d", &alpha, &red, &green, &blue) != 4) {
        ConsoleWrite("Invalid number of parameters", ERROR_COLOR);
        ConsoleCommandWriteHelp(command);

        return 0;
    }

    if (alpha > 0xFF || red > 0xFF || green > 0xFF || blue > 0xFF) {
        ConsoleWrite("One or more colors are not in the 0 to 255 range or missing.", ERROR_COLOR);
        ConsoleWrite("Make sure to specify the red, green and blue colors.", ERROR_COLOR);

        return 0;
    }

    CImVector color;
    color.b = blue;
    color.a = alpha;
    color.g = green;
    color.r = red;
    s_colorArray[BACKGROUND_COLOR] = color;

    return 1;
}

int32_t ConsoleCommand_HighLightColor(const char* command, const char* arguments) {
    uint32_t alpha;
    uint32_t red;
    uint32_t green;
    uint32_t blue;

    if (sscanf(arguments, "%d %d %d %d", &alpha, &red, &green, &blue) != 4) {
        ConsoleWrite("Invalid number of parameters", ERROR_COLOR);
        ConsoleCommandWriteHelp(command);

        return 0;
    }

    if (alpha > 0xFF || red > 0xFF || green > 0xFF || blue > 0xFF) {
        ConsoleWrite("One or more colors are not in the 0 to 255 range or missing.", ERROR_COLOR);
        ConsoleWrite("Make sure to specify the red, green and blue colors.", ERROR_COLOR);

        return 0;
    }

    CImVector color;
    color.b = blue;
    color.a = alpha;
    color.g = green;
    color.r = red;
    s_colorArray[HIGHLIGHT_COLOR] = color;

    return 1;
}

int32_t ConsoleCommand_AppendLogToFile(const char* command, const char* arguments) {
    ConsoleWrite("Access Denied", ERROR_COLOR);

    return 0;
}
