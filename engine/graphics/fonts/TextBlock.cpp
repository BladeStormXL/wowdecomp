#include <cstddef>
#include <cstdint>
#include <new>
#include "engine/graphics/fonts/TextBlock.h"
#include "engine/base/Coordinate.h"
#include "engine/graphics/fonts/GxuFont.h"
#include "engine/graphics/fonts/GxuFontFont.h"
#include "engine/storm/storm.h"
#include "engine/math/C2Vector.h"
#include "engine/math/CImVector.h"
class TEXTBLOCK : public CHandleObject {
    public:
    CGxString* string;

    TEXTBLOCK();
    ~TEXTBLOCK() override;
};

// 12213 RTTI declares TSHashObject first; CHandleObject is still laid out at 0
// as the polymorphic base.
struct FONTHASHOBJ : public TSHashObject<FONTHASHOBJ, HASHKEY_STR>, public CHandleObject {
    CGxFont* font;

    FONTHASHOBJ();
    ~FONTHASHOBJ() override;
};

static TSHashTable<FONTHASHOBJ, HASHKEY_STR> s_fontHash;

TEXTBLOCK::TEXTBLOCK() {
    this->string = nullptr;
}

FONTHASHOBJ::FONTHASHOBJ() {
    this->font = nullptr;
}

static uint32_t ConvertStringFlags(uint32_t flags) {
    uint32_t result = (flags & TEXTBLOCK_STYLE_FLAGS::TEXTBLOCK_SHADOW) != 0;

    if (flags & TEXTBLOCK_STYLE_FLAGS::TEXTBLOCK_FIXED_SIZE) {
        result |= 0x4;
    }

    if (flags & TEXTBLOCK_STYLE_FLAGS::TEXTBLOCK_UNIFORM_COLOR) {
        result |= 0x8;
    }

    if (flags & TEXTBLOCK_STYLE_FLAGS::TEXTBLOCK_FIXED_WIDTH) {
        result |= 0x10;
    }

    if (flags & TEXTBLOCK_STYLE_FLAGS::TEXTBLOCK_NO_WORD_WRAP) {
        result |= 0x2;
    }

    if (flags & TEXTBLOCK_STYLE_FLAGS::TEXTBLOCK_NON_SPACE_WRAP) {
        result |= 0x40;
    }

    if (flags & TEXTBLOCK_STYLE_FLAGS::TEXTBLOCK_IGNORE_COLOR_CODES) {
        result |= 0x100;
    }

    if (flags & TEXTBLOCK_STYLE_FLAGS::TEXTBLOCK_IGNORE_NEWLINE_CODES) {
        result |= 0x200;
    }

    if (flags & TEXTBLOCK_STYLE_FLAGS::TEXTBLOCK_IGNORE_HYPERLINK_CODES) {
        result |= 0x400;
    }

    if (flags & TEXTBLOCK_STYLE_FLAGS::TEXTBLOCK_IGNORE_PIPE_CODES) {
        result |= 0x800;
    }

    if (flags & TEXTBLOCK_STYLE_FLAGS::TEXTBLOCK_IGNORE_TEXTURE_CODES) {
        result |= 0x1000;
    }

    if (flags & TEXTBLOCK_STYLE_FLAGS::TEXTBLOCK_INDENTED) {
        result |= 0x2000;
    }

    return result;
}

int32_t TextBlockSetGradient(HTEXTBLOCK text, int32_t start, int32_t length) {
    STORM_ASSERT(text);
    const auto* textPtr = reinterpret_cast<const TEXTBLOCK*>(text);
    STORM_ASSERT(textPtr);
    return GxuFontStringSetGradient(textPtr->string, start, length);
}

TEXTBLOCK::~TEXTBLOCK() {
    GxuFontDestroyString(this->string);
}

const char* TextBlockGetFontName(HTEXTFONT font) {
    if (!font) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return nullptr;
    }

    return GxuFontGetFontName(reinterpret_cast<FONTHASHOBJ*>(font)->font);
}

uint32_t TextBlockGetFontFlags(HTEXTFONT font) {
    if (!font) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return 0;
    }

    uint32_t fontFlags = GxuFontGetFontFlags(reinterpret_cast<FONTHASHOBJ*>(font)->font);
    uint32_t flags = (fontFlags & CGxFont::FONT_FLAGS::FONT_OUTLINE) != 0;

    if (fontFlags & CGxFont::FONT_FLAGS::FONT_THICK_OUTLINE) {
        flags |= TEXTBLOCK_FONT_THICKOUTLINE;
    }

    if (fontFlags & CGxFont::FONT_FLAGS::FONT_MONOCHROME) {
        flags |= TEXTBLOCK_FONT_MONOCHROME;
    }

    return flags;
}

CGxFont* TextBlockGetFontPtr(HTEXTFONT font) {
    if (!font) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return nullptr;
    }

    return reinterpret_cast<FONTHASHOBJ*>(font)->font;
}

CGxString* TextBlockGetStringPtr(HTEXTBLOCK string) {
    if (!string) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return nullptr;
    }

    return reinterpret_cast<TEXTBLOCK*>(string)->string;
}

void TextBlockAddShadow(HTEXTBLOCK string, CImVector color, const C2Vector& offset) {
    if (!string) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return;
    }

    C2Vector ndcOffset = offset;
    DDCToNDC(offset.x, offset.y, &ndcOffset.x, &ndcOffset.y);
    GxuFontAddShadow(reinterpret_cast<TEXTBLOCK*>(string)->string, color, ndcOffset);
}

void TextBlockRemoveShadow(HTEXTBLOCK string) {
    if (!string) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return;
    }

    GxuFontRemoveShadow(reinterpret_cast<TEXTBLOCK*>(string)->string);
}

HTEXTBLOCK TextBlockCreate(HTEXTFONT font, const char* text, const CImVector& color, const C3Vector& position, float fontHeight, float blockWidth, float blockHeight, uint32_t flags, float charSpacing, float lineSpacing, float scale) {
    if (!font || !text) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return nullptr;
    }

    void* mem = SMemAlloc(sizeof(TEXTBLOCK), "HTEXTBLOCK", SLOG_OBJECT, 0);
    TEXTBLOCK* ptb = mem ? new (mem) TEXTBLOCK : nullptr;

    C3Vector ndcPosition(0.0f, 0.0f, position.z);
    DDCToNDC(position.x, position.y, &ndcPosition.x, &ndcPosition.y);

    EGxFontHJusts horzJust = GxHJ_Center;

    if (flags & TEXTBLOCK_STYLE_FLAGS::TEXTBLOCK_JUSTIFY_RIGHT) {
        horzJust = GxHJ_Right;
    } else if (!(flags & TEXTBLOCK_STYLE_FLAGS::TEXTBLOCK_JUSTIFY_CENTER) && (flags & TEXTBLOCK_STYLE_FLAGS::TEXTBLOCK_JUSTIFY_LEFT)) {
        horzJust = GxHJ_Left;
    }

    EGxFontVJusts vertJust = GxVJ_Middle;

    if (flags & TEXTBLOCK_STYLE_FLAGS::TEXTBLOCK_JUSTIFY_TOP) {
        vertJust = GxVJ_Top;
    } else if (flags & TEXTBLOCK_STYLE_FLAGS::TEXTBLOCK_JUSTIFY_BOTTOM) {
        vertJust = GxVJ_Bottom;
    }

    GxuFontCreateString(reinterpret_cast<FONTHASHOBJ*>(font)->font, text, DDCToNDCHeight(fontHeight), ndcPosition, DDCToNDCWidth(blockWidth), DDCToNDCHeight(blockHeight), DDCToNDCHeight(lineSpacing), ptb->string, vertJust, horzJust, ConvertStringFlags(flags), color, DDCToNDCWidth(charSpacing), scale);

    STORM_ASSERT(ptb->string);
    return reinterpret_cast<HTEXTBLOCK>(HandleCreate(ptb, "HTEXTBLOCK"));
}

void TextBlockSetStringPos(HTEXTBLOCK string, const C3Vector& position) {
    if (!string) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return;
    }

    C3Vector ndcPosition(0.0f, 0.0f, position.z);
    DDCToNDC(position.x, position.y, &ndcPosition.x, &ndcPosition.y);
    const auto* ptb = reinterpret_cast<const TEXTBLOCK*>(string);
    STORM_ASSERT(ptb->string);
    GxuFontSetStringPosition(ptb->string, ndcPosition);
}

C3Vector TextBlockGetStringPos(HTEXTBLOCK string) {
    const auto* ptb = reinterpret_cast<const TEXTBLOCK*>(string);
    STORM_ASSERT(ptb->string);
    C3Vector ndcPosition = GxuFontGetStringPosition(ptb->string);
    C3Vector position(0.0f, 0.0f, ndcPosition.z);
    NDCToDDC(ndcPosition.x, ndcPosition.y, &position.x, &position.y);

    return position;
}

void TextBlockUpdateColor(HTEXTBLOCK string, const CImVector& color) {
    if (!string) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return;
    }

    GxuFontSetStringColor(reinterpret_cast<TEXTBLOCK*>(string)->string, color);
}

void TextBlockGetTextExtent(HTEXTFONT font, const char* text, uint32_t numBytes, float fontHeight, float* extent, float shadowWidth, float scale, float unused, uint32_t flags) {
    if (!font || !text || !extent) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return;
    }

    *extent = 0.0f;

    CGxFont* face = reinterpret_cast<FONTHASHOBJ*>(font)->font;

    if (!face) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return;
    }

    GxuFontGetTextExtent(face, text, numBytes, DDCToNDCHeight(fontHeight), extent, DDCToNDCWidth(shadowWidth), scale, DDCToNDCWidth(unused), ConvertStringFlags(flags));
    NDCToDDC(*extent, 0.0f, extent, nullptr);
}

float TextBlockGetWrappedTextHeight(HTEXTFONT font, const char* text, float fontHeight, float blockWidth, const C2Vector& shadowOffset, float scale, float spacing, uint32_t flags) {
    if (!font || !text || !reinterpret_cast<FONTHASHOBJ*>(font)->font) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return 0.0f;
    }

    C2Vector ndcShadow = shadowOffset;
    DDCToNDC(ndcShadow.x, ndcShadow.y, &ndcShadow.x, &ndcShadow.y);

    float height = GxuFontGetWrappedTextHeight(reinterpret_cast<FONTHASHOBJ*>(font)->font, text, DDCToNDCHeight(fontHeight), DDCToNDCWidth(blockWidth), ndcShadow, scale, DDCToNDCHeight(spacing), ConvertStringFlags(flags));

    return NDCToDDCHeight(height);
}

uint32_t TextBlockGetMaxCharsWithinWidth(HTEXTFONT font, const char* text, float fontHeight, float maxWidth, uint32_t numBytes, float* extent, float shadowWidth, float scale, float unused, uint32_t flags) {
    if (!font || !text || !reinterpret_cast<FONTHASHOBJ*>(font)->font) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return 0;
    }

    uint32_t numChars = GxuFontGetMaxCharsWithinWidth(reinterpret_cast<FONTHASHOBJ*>(font)->font, text, DDCToNDCHeight(fontHeight), DDCToNDCWidth(maxWidth), numBytes, extent, DDCToNDCWidth(shadowWidth), scale, DDCToNDCWidth(unused), ConvertStringFlags(flags));
    NDCToDDC(*extent, 0.0f, extent, nullptr);

    return numChars;
}

uint32_t TextBlockGetMaxCharsWithinWidthAndHeight(HTEXTFONT font, const char* text, float fontHeight, float blockWidth, float blockHeight, uint32_t numBytes, float shadowWidth, float scale, float spacing, uint32_t flags) {
    if (!font || !text || !reinterpret_cast<FONTHASHOBJ*>(font)->font) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return 0;
    }

    return GxuFontGetMaxCharsWithinWidthAndHeight(reinterpret_cast<FONTHASHOBJ*>(font)->font, text, DDCToNDCHeight(fontHeight), DDCToNDCWidth(blockWidth), DDCToNDCHeight(blockHeight), numBytes, DDCToNDCWidth(shadowWidth), scale, DDCToNDCHeight(spacing), ConvertStringFlags(flags));
}

uint32_t TextBlockGetMaxCharsWithinWidthFromEnd(HTEXTFONT font, const char* text, float fontHeight, float maxWidth, uint32_t numBytes, float* extent, float shadowWidth, float scale, float unused, uint32_t flags) {
    if (!font || !text || !reinterpret_cast<FONTHASHOBJ*>(font)->font) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return 0;
    }

    uint32_t numChars = GxuFontGetMaxCharsWithinWidthFromEnd(reinterpret_cast<FONTHASHOBJ*>(font)->font, text, DDCToNDCHeight(fontHeight), DDCToNDCWidth(maxWidth), numBytes, extent, DDCToNDCWidth(shadowWidth), scale, DDCToNDCWidth(unused), ConvertStringFlags(flags));
    NDCToDDC(*extent, 0.0f, extent, nullptr);

    return numChars;
}

uint32_t TextBlockWrapText(HTEXTFONT font, const char* text, float fontHeight, float blockWidth, uint32_t* lineStarts, uint32_t maxLines, float shadowWidth, float scale, float unused, uint32_t flags) {
    if (!font || !text || !reinterpret_cast<FONTHASHOBJ*>(font)->font) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return 0;
    }

    return GxuFontWrapText(reinterpret_cast<FONTHASHOBJ*>(font)->font, text, SStrLen(text), DDCToNDCHeight(fontHeight), DDCToNDCWidth(blockWidth), lineStarts, maxLines, DDCToNDCWidth(shadowWidth), scale, DDCToNDCWidth(unused), ConvertStringFlags(flags));
}

FONTHASHOBJ::~FONTHASHOBJ() {
    if (this->font) {
        GxuFontDestroyFont(this->font);
    }
}

HTEXTFONT TextBlockGenerateFont(const char* fontName, uint32_t fontFlags, float fontHeight) {
    if (!fontName) {
        DebugValidate("fontName");
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return nullptr;
    }

    if (!*fontName) {
        DebugValidate("*fontName");
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
        return nullptr;
    }

    float height = DDCToNDCHeight(fontHeight);

    if (height >= 1.0f) {
        height = 1.0f;
    }

    char key[276];
    SStrPrintf(key, sizeof(key), "%s-%d-%f", fontName, fontFlags, height);

    FONTHASHOBJ* fontObj = s_fontHash.Ptr(key);

    if (fontObj) {
        STORM_ASSERT(fontObj->font);
        return reinterpret_cast<HTEXTFONT>(HandleCreate(fontObj, "HTEXTFONT"));
    }

    fontObj = s_fontHash.New(SStrHashHT(key), key, 0, 0);

    uint32_t gxFlags = (fontFlags & TEXTBLOCK_FONT_OUTLINE) != 0;

    if (fontFlags & TEXTBLOCK_FONT_THICKOUTLINE) {
        gxFlags |= CGxFont::FONT_FLAGS::FONT_THICK_OUTLINE;
    }

    if (fontFlags & TEXTBLOCK_FONT_MONOCHROME) {
        gxFlags |= CGxFont::FONT_FLAGS::FONT_MONOCHROME;
    }

    if (GxuFontCreateFont(fontName, height, fontObj->font, gxFlags)) {
        return reinterpret_cast<HTEXTFONT>(HandleCreate(fontObj, "HTEXTFONT"));
    }

    s_fontHash.Delete(fontObj);

    return nullptr;
}
