#ifndef ENGINE_SOURCE_GXU_GXUFONTFONT_H
#define ENGINE_SOURCE_GXU_GXUFONTFONT_H

#include <cstddef>
#include <cstdint>
#include <freetype/freetype.h>
#include "engine/graphics/fonts/GxuFontMiscClasses.h"
#include "engine/graphics/fonts/GxuFontString.h"
#include "engine/graphics/util/Types.h"
#include "engine/storm/stpl.h"

class KERNINGHASHKEY {
    public:
    uint32_t code;

    KERNINGHASHKEY& operator=(const KERNINGHASHKEY& key);
    bool operator==(const KERNINGHASHKEY& key);
};

struct KERNNODE : public TSHashObject<KERNNODE, KERNINGHASHKEY> {
    // Which cached spacing value is valid.
    enum KERN_FLAGS : uint32_t {
        KERN_FIXED_WIDTH_SPACING = 0x1,
        KERN_PROPORTIONAL_SPACING = 0x2,
    };

    uint32_t flags;
    float proporportionalSpacing;
    float fixedWidthSpacing;
};

struct CGxFont : public TSLinkedNode<CGxFont> {
    enum FONT_FLAGS : uint32_t {
        FONT_NONE = 0,
        FONT_OUTLINE = 1,
        FONT_MONOCHROME = 2,
        FONT_LINEAR_FILTER = 4,
        FONT_THICK_OUTLINE = 8,
    };

    private:
    friend struct TEXTURECACHE;
    friend struct BATCHEDRENDERFONTDESC;
    friend struct CGxString;
    friend float GxuFontGetOneToOneHeight(CGxFont* font);

    TSExplicitList<CGxString, offsetof(CGxString, m_fontStringLink)> m_strings;
    TSHashTable<CHARCODEDESC, HASHKEY_NONE> m_activeCharacters;
    TSHashTable<KERNNODE, KERNINGHASHKEY> m_kernInfo;
    TSExplicitList<CHARCODEDESC, offsetof(CHARCODEDESC, fontGlyphLink)> m_activeCharacterCache;
    HFACE m_faceHandle;
    char m_fontName[260];
    uint32_t m_cellHeight;
    uint32_t m_baseline;
    uint32_t m_fontFlags;
    float m_fontHeight;
    float m_pixelsPerUnit;
    TEXTURECACHE m_textureCache[8];
    uint32_t m_pixSize;

    static float FindNearestFixedSize(FT_Face face, float height);

    public:
    uint32_t GetFontFlags() const { return this->m_fontFlags; } // (inferred)
    CGxFont();
    ~CGxFont();
    int32_t CheckStringGlyphs(const char* string);
    void ClearGlyphs();
    float ComputeStep(uint32_t code, uint32_t nextCode);
    float ComputeStepFixedWidth(uint32_t currentCode, uint32_t nextCode);
    float GetGlyphAdvance(uint32_t code);
    float GetGlyphBearing(const CHARCODEDESC* desc, bool scaled, float height) const;
    const char* GetName() const;
    uint32_t GetPixelSize() const;
    void HandleScreenSizeChange();
    int32_t Initialize(const char* name, uint32_t newFlags, float fontHeight);
    CHARCODEDESC* NewCodeDesc(uint32_t code);
    bool GetGlyphData(GLYPHBITMAPDATA* data, uint32_t code) const;
    void RegisterEvictNotice(uint32_t pageNumber);
    int32_t UpdateDimensions();
};

#endif
