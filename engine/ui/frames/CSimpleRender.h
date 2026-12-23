#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/memory/CDataAllocator.h"
#include "engine/ui/regions/CSimpleEmbeddedTexture.h"
#include "engine/ui/regions/CSimpleFontable.h"
#include "engine/ui/regions/CSimpleRegion.h"
#include "engine/ui/frames/Types.h"
#include "engine/services/Types.h"
#include "engine/math/C2Vector.h"
#include "engine/math/C3Vector.h"
#include "engine/math/CImVector.h"
#include "engine/storm/stpl.h"

class CGxShader;
class CRect;
class CRenderBatch;
class CSimpleFontStringAttributes;
class CSimpleFrame;
class CSimpleTexture;
class CStatus;
struct FONTHASHOBJ;
class TEXTBLOCK;
class XMLNode;

class CSimpleRender {
    public:
    static CGxShader* s_vertexShader[2];
    static int32_t s_mergeEnable;

    static int32_t CalcBatchCounts(CRenderBatch* batch, uint32_t* batchVertices, uint32_t* batchIndices);
    static void Destroy();
    static void DrawBatch(CRenderBatch* batch);
    static void Init();
};

class CSimpleFontString : public CSimpleRegion, public CSimpleFontable {
    public:
    // m_maxLines packing: the XML maxLines count in the low 24 bits, plus a bit the
    // constructor sets that lets LoadXML apply the inherits/font attributes (inferred name).
    enum MAX_LINES_BITS : uint32_t {
        MAX_LINES_MASK = 0xFFFFFF,
        MAX_LINES_LOAD_XML_FONT = 0x1000000,
    };

    static CDataAllocator s_allocator;
    static int32_t s_metatable;
    static int32_t s_objectType;
    static const char* s_objectTypeName;

    static void* Allocate(std::size_t bytes) { // (inferred)
        STORM_ASSERT(bytes <= s_allocator.BytesPerData());
        return s_allocator.GetData(0, typeid(CSimpleFontString).name(), SLOG_OBJECT);
    }
    static void operator delete(void* ptr);
    static void CreateScriptMetaTable();
    static void DestroyScriptMetaTable();
    static void FreeEmbededTextureStorage();
    static CSimpleEmbeddedTexture* GetEmbeddedTextureFromStorage();
    static int32_t GetObjectType();
    static void RegisterScriptMethods(lua_State* L);

    HTEXTFONT m_fontHandle;
    float m_fontHeight;
    uint16_t m_textMaxSize;
    uint16_t m_textCurSize;
    char* m_text;
    float m_spacing;
    HTEXTBLOCK m_string;
    float m_cachedWidth; // Scaled text width; GetStringWidth divides by layout scale. Zero invalidates the cache.
    float m_cachedHeight; // Scaled text height; GetStringHeight divides by layout scale. Zero invalidates the cache.
    CImVector m_shadowColor;
    C2Vector m_shadowOffset;
    C2Vector m_justificationOffset;
    int16_t m_alphaGradientStart;
    int16_t m_alphaGradientLength;
    uint32_t m_styleFlags;
    uint32_t m_settableStyleFlags;
    uint32_t m_maxLines; // MAX_LINES_BITS
    C3Vector m_animPosition;
    TSExplicitList<CSimpleEmbeddedTexture, offsetof(CSimpleEmbeddedTexture, m_link)> m_textures;

    ~CSimpleFontString() override;
    int32_t GetScriptMetaTable() override;
    bool IsA(int32_t type) override;
    bool IsA(const char* typeName) override;
    const char* GetObjectTypeName() override;
    void PreOnAnimUpdate() override;
    void AddAnimTranslation(const C2Vector& translation) override;
    void OnColorChanged(bool changed) override;
    void OnScreenSizeChanged() override;
    void Draw(CRenderBatch* batch) override;
    void StoreAnimPosition() override;
    void ResetAnimPosition() override;
    void LoadXML(XMLNode* node, CStatus* status) override;
    bool SetLayoutScale(float scale, bool force) override;
    bool SetLayoutDepth(float depth, bool force) override;
    void SetWidth(float radius) override;
    void SetHeight(float radius) override;
    float GetWidth() override;
    float GetHeight() override;
    void OnFrameSizeChanged(const CRect& rect) override;
    void FontObjectUpdated(CSimpleFontStringAttributes& attributes) override;

    CSimpleFontString(CSimpleFrame* frame, uint32_t drawLayer, bool show);
    void AddShadow(const CImVector& color, const C2Vector& offset);
    void ClearString();
    void FreeEmbeddedTextures();
    const char* GetDisplayText(float width, float height);
    uint32_t GetFontFlags();
    float GetFontHeight(bool recalculate);
    const char* GetFontName();
    uint32_t GetNumCharsWithinWidth(const char* text, uint32_t textBytes, float maxWidth);
    uint32_t GetNumCharsWithinWidthFromEnd(const char* text, uint32_t textBytes, float maxWidth);
    float GetStringHeight();
    float GetStringWidth();
    float GetTextWidth(const char* text, uint32_t textBytes);
    void PostLoadXML(XMLNode* node, CStatus* status);
    void QueueTextures(CRenderBatch* batch);
    void RefreshEmbeddedTextures();
    void RemoveShadow();
    bool SetAlphaGradient(int32_t startChar, int32_t length);
    int32_t SetFont(const char* fontName, float fontHeight, uint32_t fontFlags, bool force);
    void SetIndented(int32_t indented);
    void SetJustificationOffset(float x, float y);
    void SetJustifyH(uint8_t justify);
    void SetJustifyV(uint8_t justify);
    void SetNonSpaceWrap(int32_t wrap);
    void SetNonWordWrap(int32_t noWrap);
    void SetShadowColor(const CImVector& color);
    void SetShadowOffset(const C2Vector& offset);
    void SetSpacing(float spacing);
    void SetStyleFlags(uint32_t styleFlags);
    void SetText(const char* text, int32_t process);
    void SetTextHeight(float height);
    void SetTextLength(uint32_t size);
    void UpdateString();
    uint32_t WrapText(const char* text, float maxWidth, uint32_t* lineOffsets, uint32_t maxLines);
};

int32_t GetDeclinedWord(const char* word, int32_t declension, char* buffer, uint32_t bufferSize);
const char* LanguageProcess(const char* text);
