#pragma once

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/storm/stpl.h"

class CAsyncObject;
class CAsyncQueue;
class SFileImpl;

class CAsyncObject {
    public:
    // 3.3.5 post callbacks take one opaque argument using the cdecl ABI.
    using POST_CALLBACK = void (__cdecl *)(void*);

    // Field names from the 12213 assertions; userArg, userPostUnloadCallback, queuedFrame, priority and link inferred.
    SFileImpl* file;
    void* buffer;
    uint32_t size;
    void* userArg;
    POST_CALLBACK userPostloadCallback;
    POST_CALLBACK userPostUnloadCallback;
    /// Set to have the bytes turned into what the owner keeps before the post-load call: it runs on a job thread,
    /// with userParseArg, and must touch nothing else. It runs even when the read is cancelled meanwhile.
    POST_CALLBACK userParseCallback;
    void* userParseArg;
    CAsyncQueue* queue;
    uint32_t queuedFrame;
    uint8_t priority;
    int8_t isProcessed;
    int8_t isRead;
    int8_t isCurrent;
    int8_t m_char24;
    int8_t m_char25;
    /// Set when the read was given up: the buffer then holds zeros, never what the memory held before.
    int8_t readFailed;
    uint8_t m_padding;
    TSLink<CAsyncObject> link;

    BOOL IsPending() const;
};

// Font flags taken by TextBlockGenerateFont; names from the FrameXML s_fontFlags strings
// (OUTLINE, MONOCHROME, THICKOUTLINE). TextBlock maps them onto CGxFont::FONT_FLAGS.
enum TEXTBLOCK_FONT_FLAGS : uint32_t {
    TEXTBLOCK_FONT_NONE = 0x0,
    TEXTBLOCK_FONT_OUTLINE = 0x1,
    TEXTBLOCK_FONT_MONOCHROME = 0x2,
    TEXTBLOCK_FONT_THICKOUTLINE = 0x4,
};

enum TEXTBLOCK_STYLE_FLAGS : uint32_t {
    TEXTBLOCK_NONE = 0,
    TEXTBLOCK_JUSTIFY_LEFT = 0x1,
    TEXTBLOCK_JUSTIFY_CENTER = 0x2,
    TEXTBLOCK_JUSTIFY_RIGHT = 0x4,
    TEXTBLOCK_JUSTIFY_TOP = 0x8,
    TEXTBLOCK_JUSTIFY_MIDDLE = 0x10,
    TEXTBLOCK_JUSTIFY_BOTTOM = 0x20,
    TEXTBLOCK_NO_WORD_WRAP = 0x40,
    TEXTBLOCK_IGNORE_PIPE_CODES = 0x80,
    TEXTBLOCK_SHADOW = 0x100,
    TEXTBLOCK_FIXED_SIZE = 0x200,
    TEXTBLOCK_UNIFORM_COLOR = 0x400,
    TEXTBLOCK_FIXED_WIDTH = 0x800,
    TEXTBLOCK_NON_SPACE_WRAP = 0x1000,
    TEXTBLOCK_IGNORE_COLOR_CODES = 0x2000,
    TEXTBLOCK_IGNORE_NEWLINE_CODES = 0x4000,
    TEXTBLOCK_IGNORE_HYPERLINK_CODES = 0x8000,
    TEXTBLOCK_IGNORE_TEXTURE_CODES = 0x10000,
    TEXTBLOCK_INDENTED = 0x20000,
    TEXTBLOCK_JUSTIFY_H_MASK = 0x7,
    TEXTBLOCK_JUSTIFY_V_MASK = 0x38,
    TEXTBLOCK_DEFAULT_STYLE = 0x212,
    TEXTBLOCK_DEFAULT_SETTABLE_STYLE = 0x2107F,
};

struct HTEXTBLOCK__ {
    int32_t unused;
};

using HTEXTBLOCK = HTEXTBLOCK__*;

struct HTEXTFONT__ {
    int32_t unused;
};

using HTEXTFONT = HTEXTFONT__*;

struct HTEXTURE__ {
    int32_t unused;
};

struct HCAMERA__ {
    int32_t unused;
};

using HCAMERA = HCAMERA__*;

struct HDATAMGR__ {
    int32_t unused;
};

using HDATAMGR = HDATAMGR__*;

using HTEXTURE = HTEXTURE__*;

enum PIXEL_FORMAT {
    PIXEL_DXT1 = 0,
    PIXEL_DXT3 = 1,
    PIXEL_ARGB8888 = 2,
    PIXEL_ARGB1555 = 3,
    PIXEL_ARGB4444 = 4,
    PIXEL_RGB565 = 5,
    PIXEL_A8 = 6,
    PIXEL_DXT5 = 7,
    PIXEL_UNSPECIFIED = 8,
    PIXEL_ARGB2565 = 9,
    // 10 is not a format. A file says 11 for the red and green of a normal map.
    PIXEL_BC5 = 11,
    NUM_PIXEL_FORMATS = 12,
};
