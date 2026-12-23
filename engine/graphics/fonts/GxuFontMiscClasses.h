#ifndef ENGINE_SOURCE_GXU_GXUFONTMISCCLASSES_H
#define ENGINE_SOURCE_GXU_GXUFONTMISCCLASSES_H

#include <cstddef>
#include <cstdint>
#include "engine/graphics/device/Types.h"
#include "engine/graphics/fonts/GxuFontString.h"
#include "engine/graphics/textures/Texture.h"
#include "engine/storm/stpl.h"
#include "engine/math/C2Vector.h"
#include "engine/math/C3Vector.h"
#include "engine/math/CImVector.h"
#include "engine/math/geometry/CRect.h"
#include "engine/services/Types.h"

struct CGxVertexPCT0;
struct CGxBuf;
struct CGxFont;
struct CGxPool;

struct GLYPHBITMAPDATA {
    void* m_data;
    uint32_t m_dataSize;
    uint32_t m_glyphWidth;
    uint32_t m_glyphHeight;
    uint32_t m_glyphCellWidth;
    float m_glyphAdvance;
    float m_glyphBearing;
    uint32_t m_glyphPitch;
    int32_t m_yOffset;
    uint32_t m_yStart;
    CRect m_textureCoords;

    GLYPHBITMAPDATA();
    ~GLYPHBITMAPDATA();
    void CopyFrom(GLYPHBITMAPDATA* source);
};

struct CHARCODEDESC : public TSHashObject<CHARCODEDESC, HASHKEY_NONE> {
    TSLink<CHARCODEDESC> textureRowLink;
    TSLink<CHARCODEDESC> fontGlyphLink;
    uint32_t textureNumber;
    uint32_t rowNumber;
    uint32_t glyphStartPixel;
    uint32_t glyphEndPixel;
    GLYPHBITMAPDATA bitmapData;

    CHARCODEDESC();
    void GenerateTextureCoords(uint32_t rowNumber, uint32_t glyphSide);
    bool ValidBlockEndPoints() const {
        return this->glyphStartPixel <= this->glyphEndPixel;
    }

    uint32_t GapToPrevious();
    inline uint32_t GapToNext(); // (inferred)
};

struct TEXTLINETEXTURE : public TSLinkedNode<TEXTLINETEXTURE> {
    static int32_t s_recycledBytes;
    static TSList<TEXTLINETEXTURE, TSGetLink<TEXTLINETEXTURE> > s_freeTextLineTextures;

    static TEXTLINETEXTURE* NewTextLineTexture();
    static void Recycle(TEXTLINETEXTURE* ptr);
    static void Shutdown();

    TSGrowableArray<VERT> m_verts;
    TSGrowableArray<CImVector> m_colors;

    TEXTLINETEXTURE();
    ~TEXTLINETEXTURE();
    void WriteGeometry(CGxVertexPCT0* buf, const CImVector& fontColor, const C2Vector& shadowOffset, const CImVector& shadowColor, const C3Vector& viewTranslation, bool hasShadow, bool hasGradient, int32_t vertIndex, int32_t numVerts) const;
};

struct BATCHEDRENDERFONTDESC : public TSHashObject<BATCHEDRENDERFONTDESC, HASHKEY_PTR> {
    static CGxPool* s_indexPool;
    static CGxBuf* s_indexBuf;
    static uint8_t s_billboarded;

    static void Initialize();
    static void InitializeIndexBuff();
    static void Shutdown();
    static CGxVertexPCT0* UnlockVertexPtrAndRender(CGxBuf*& buf, int32_t numVerts);

    CGxFont* face;
    TSExplicitList<CGxString, offsetof(CGxString, m_batchedStringLink)> m_strings;

    ~BATCHEDRENDERFONTDESC();
    void RenderBatch();
};

struct CGxStringBatch : public TSLinkedNode<CGxStringBatch> {
    // Rendering and link-retention behavior; raw factory API remains unchanged.
    enum STRING_BATCH_FLAGS : int32_t {
        BATCH_NONE = 0,
        BATCH_BILLBOARDED = 1,
        BATCH_CLEAR_STRINGS_AFTER_RENDER = 2,
    };

    uint32_t m_flags;
    TSHashTable<BATCHEDRENDERFONTDESC, HASHKEY_PTR> m_fontBatch;

    CGxStringBatch();
    void AddString(CGxString* string);
    void RenderBatch();
};

struct TEXTURECACHEROW {
    uint32_t widestFreeSlot;
    TSExplicitList<CHARCODEDESC, offsetof(CHARCODEDESC, textureRowLink)> m_glyphlist;

    TEXTURECACHEROW();
    CHARCODEDESC* CreateNewDesc(GLYPHBITMAPDATA* data, uint32_t rowNumber, uint32_t glyphCellHeight);
    void EvictGlyph(CHARCODEDESC* desc);
};

struct TEXTURECACHE {
    private:
    friend struct CGxFont;

    HTEXTURE m_texture;
    CGxFont* m_theFace;
    uint8_t m_anyDirtyGlyphs;
    TSFixedArray<TEXTURECACHEROW> m_textureRows;

    void WriteGlyphToTexture(CHARCODEDESC* glyph);

    public:
    TEXTURECACHE();
    ~TEXTURECACHE();
    CHARCODEDESC* AllocateNewGlyph(GLYPHBITMAPDATA* data);
    void CreateTexture(int32_t filter);
    void Destroy();
    void Initialize(CGxFont* face, uint32_t pixelSize);
    CGxTex* GetTexturePtr() const {
        return this->m_texture ? TextureGetGxTex(this->m_texture, 1, nullptr) : nullptr;
    }
    void UpdateDirty();
    static void TextureCallback(EGxTexCommand command, uint32_t w, uint32_t h, uint32_t d, uint32_t mipLevel, void* userArg, uint32_t& texelStrideInBytes, const void*& texels);
    void PasteGlyphNonOutlinedAA(const GLYPHBITMAPDATA& data, uint16_t* dest);
    void PasteGlyphNonOutlinedMonochrome(const GLYPHBITMAPDATA& data, uint16_t* dest);
    void PasteGlyphOutlinedAA(const GLYPHBITMAPDATA& data, uint16_t* dest);
    void PasteGlyphOutlinedMonochrome(const GLYPHBITMAPDATA& data, uint16_t* dest);
    void PasteGlyph(const GLYPHBITMAPDATA& bitmapData, uint16_t* dest);
};

#endif
