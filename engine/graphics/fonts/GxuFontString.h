#ifndef ENGINE_SOURCE_GXU_GXUFONTSTRING_H
#define ENGINE_SOURCE_GXU_GXUFONTSTRING_H

#include <cstddef>
#include <cstdint>
#include "engine/graphics/util/Types.h"
#include "engine/storm/stpl.h"
#include "engine/math/C2Vector.h"
#include "engine/math/C3Vector.h"
#include "engine/math/CImVector.h"
#include "engine/math/geometry/CRect.h"

struct CGxVertexPCT0;
struct CGxFont;
struct CGxString;
struct TEXTLINETEXTURE;

struct GXUEMBEDDEDTEXTUREINFO {
    float m_lineHeight;
    float m_left;
    float m_baseLineHeight;
    float m_right;
    const char* m_path;
    uint32_t m_pathLength;
    float m_height;
    float m_width;
    float m_offsetX;
    float m_offsetY;
    CRect m_texCoords;
    uint8_t m_hasTexCoords;

    GXUEMBEDDEDTEXTUREINFO();
};

enum HYPERLINKPARSEMODE : int32_t {
    HYPERLINKNONE = 0,
    HYPERLINKDISPLAY = 1,
    HYPERLINKTEXTURE = 2,
};

struct EMBEDDEDPARSEINFO {
    HYPERLINKPARSEMODE m_state;
    GXUFONTHYPERLINKINFO m_hyperlink;
    GXUEMBEDDEDTEXTUREINFO m_texture;

    EMBEDDEDPARSEINFO();
};

struct CGxString : public TSLinkedNode<CGxString> {
    static CGxString* GetNewString(int32_t linkOnTop);

    TSLink<CGxString> m_fontStringLink;
    TSLink<CGxString> m_batchedStringLink;
    float m_requestedFontHeight;
    float m_currentFontHeight;
    C3Vector m_position;
    CImVector m_fontColor;
    CImVector m_shadowColor;
    C2Vector m_shadowOffset;
    float m_blockWidth;
    float m_blockHeight;
    CGxFont* m_currentFace;
    char* m_text;
    uint32_t m_textLen;
    EGxFontVJusts m_vertJust;
    EGxFontHJusts m_horzJust;
    float m_spacing;
    uint32_t m_flags;
    uint32_t m_texturePagesUsed;
    int32_t m_textureEvicted;
    int32_t m_lastGradientStart;
    int32_t m_lastGradientLength;
    C3Vector m_viewTranslation;
    float m_scale;
    TSGrowableArray<GXUFONTHYPERLINKINFO> m_hyperlinkInfo;
    TSGrowableArray<GXUEMBEDDEDTEXTUREINFO> m_embeddedTextureInfo;
    TSGrowableArray<GRADIENTINFO> m_gradientInfo;
    int32_t m_numLines;
    TEXTLINETEXTURE* m_textLines[8];
    int32_t m_idleTicks;

    CGxString();
    ~CGxString();
    void AddShadow(const C2Vector& offset, const CImVector& color);
    int32_t CalculateVertsNeeded(int32_t texturePage);
    int32_t CheckGeometry();
    uint32_t GetEmbeddedTextureInfo(const GXUEMBEDDEDTEXTUREINFO*& info);
    uint32_t GetHyperLinkInfo(const GXUFONTHYPERLINKINFO*& info);
    void HandleScreenSizeChange();
    int32_t Initialize(float fontHeight, const C3Vector& position, float blockWidth, float blockHeight, CGxFont* face, const char* text, EGxFontVJusts vertJust, EGxFontHJusts horzJust, float spacing, uint32_t flags, const CImVector& color, float scale);
    void Recycle();
    void RemoveShadow();
    void SetColor(const CImVector& color);
    int32_t SetGradient(int32_t startCharacter, int32_t length);
    void SetStringPosition(const C3Vector& position);
    void TexturePageEvicted(uint32_t pageNumber);
    void Tick();
    void WriteGeometry(CGxVertexPCT0* buf, int32_t texturePage, int32_t vertIndex, int32_t numVerts) const;

    private:
    void AddEmbeddedTextureParseInfo(GXUEMBEDDEDTEXTUREINFO info);
    void AddHyperlinkParseInfo(GXUFONTHYPERLINKINFO info);
    uint8_t GetGradientAlpha(const GRADIENTINFO& info);
    void InitializeViewTranslation();
    void SetGradientAlpha(const GRADIENTINFO& info, uint8_t alpha);

    public:
    void ClearInstanceData();
    void CreateGeometry();
    void InitializeTextLine(const char* currentText, uint32_t numBytes, CImVector& color, const C3Vector& position, uint32_t* texturePagesUsedFlag, EMBEDDEDPARSEINFO& parseInfo);
};

struct VERT {
    C3Vector vc;
    C2Vector tc;
};

#endif
