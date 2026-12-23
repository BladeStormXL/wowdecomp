#ifndef WOW_SOURCE_WORLDCLIENT_MAPRENDERCHUNK_H
#define WOW_SOURCE_WORLDCLIENT_MAPRENDERCHUNK_H

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/graphics/device/Types.h"
#include "engine/math/C3Vector.h"
#include "engine/math/geometry/CAaSphere.h"
#include "engine/storm/stpl.h"
#include "engine/graphics/device/gpu-resources/CGxTex.h"
#include "engine/math/C44Matrix.h"
#include "engine/math/c4vector.h"
#include "engine/math/CImVector.h"
#include "game/world/map/MapDefs.h"
#include "engine/services/Types.h"

class CMapArea;
class CM2Lighting;
class CGxShader;
struct SMLayer;

struct CGxBuf;
struct CGxPool;
class CMapChunk;
class CMapChunkBufBlock;
class CMapRenderChunk;
class CMapChunkBuf;

class CMapChunkBuf {
    public:
    CGxBuf* m_vertexBuf;
    CGxBuf* m_indexBuf;
    CMapRenderChunk* m_renderChunk;
    CMapChunkBufBlock* m_block;
    uint32_t m_batchFlags; // BATCH_PAIR_* bits of the owning render chunk
    TSLink<CMapChunkBuf> m_link;

    CMapChunkBuf();
};

class CMapChunkBufBlock {
    public:
    uint32_t m_vertexCount;
    CMapChunkBuf m_bufs [2];
    TSLink<CMapChunkBufBlock> m_link;
    TSLink<CMapChunkBufBlock> m_bufLink;

    CMapChunkBufBlock();
    ~CMapChunkBufBlock();
};

class CMapRenderChunkLayer {
    public:
    int16_t flags;
    int16_t layerIndex;
    HTEXTURE diffuseTexture;
    int32_t textureId;
    HTEXTURE blendTexture;
    CMapRenderChunk* owner;

    CMapRenderChunkLayer();
#if defined(WOWDECOMP_ASSERTIONS)
    ~CMapRenderChunkLayer();
#endif
};

class CMapRenderChunk {
    public:
    enum RENDER_FLAGS : int32_t {
        FLAG_NONE = 0,
        FLAG_UNLIT_LAYERS = 0x1,
        FLAG_SPECULAR = 0x4,
        FLAG_BLEND_MIP1 = 0x8,
        LayerFlags_ShouldMip = 0x10,
        FLAG_LAYER_TEXTURES_DIRTY = 0x20,
        FLAG_TEXTURE_UPDATE_REQUESTS = 0x30,
    };

    enum BATCH_FLAGS : int32_t {
        BATCH_NONE = 0,
        BATCH_PAIR_VERTICAL = 0x1,
        BATCH_PAIR_HORIZONTAL = 0x2,
        BATCH_PAIR_MASK = 0x3,
        BATCH_LAYER_TEXTURES_LOADED = 0x8,
    };

    struct SLayerAlpha;
    struct SVertexShaderConstants;
    typedef void (*RenderLayersFunc)(CMapRenderChunk* renderChunk);

    static int32_t s_bPoolsDirty;
    static EGxVertexBufferFormat s_gxBufVertexFormat;
    static uint32_t s_pnEstimateVertex;
    static uint32_t s_pnEstimateIndex;
    static CGxPool* s_gxVertexPool;
    static CGxPool* s_gxIndexPool;
    static TSGrowableArray<CMapChunkBufBlock> s_chunkBlockArray;
    static TSExplicitList<CMapChunkBuf, offsetof(CMapChunkBuf, m_link)> s_renderChunkBufFreeList;
    static TSExplicitList<CMapChunkBufBlock, offsetof(CMapChunkBufBlock, m_link)> s_chunkBufBlockFreeList;
    static TSExplicitList<CMapChunkBufBlock, offsetof(CMapChunkBufBlock, m_bufLink)> s_bufList;
    static CGxBatch s_chunkBatch;
    static uint32_t s_defaultTex[8192];
    static CGxShader* s_currentShader[4];
    static CGxShader* s_currentShaderX[4];
    static CGxShader* s_pixelShader[2];
    static RenderLayersFunc s_renderLayersFunc;
    static CImVector s_fogColor;
    static SVertexShaderConstants s_vertexShaderConsts;

    static void Destroy();
    static void DestroyBufs();
    static void Initialize();
    static void SetDirty();
    static void UpdatePools();
    static void SetVertexFormat(EGxVertexBufferFormat format);
    static void PurgeChunkBufBlocks();
    static CMapChunkBuf* AllocBuf(int32_t flags, CMapRenderChunk* renderChunk);
    static HTEXTURE AllocTexture(uint32_t width, uint32_t height, void* userArg, GxTexUserFunc userFunc, EGxTexFormat format, EGxTexFormat dataFormat);
    static void UpdateShaderGxTexture(EGxTexCommand cmd, uint32_t w, uint32_t h, uint32_t d, uint32_t mipLevel, void* userArg, uint32_t& texelStrideInBytes, const void*& texels);
    static void UpdateLayerGxTexture(EGxTexCommand cmd, uint32_t w, uint32_t h, uint32_t d, uint32_t mipLevel, void* userArg, uint32_t& texelStrideInBytes, const void*& texels);
    static void UpdateShadowGxTexture(EGxTexCommand cmd, uint32_t w, uint32_t h, uint32_t d, uint32_t mipLevel, void* userArg, uint32_t& texelStrideInBytes, const void*& texels);
    static void RenderMultiPassAlpha(CMapRenderChunk* renderChunk);
    static void RenderMultiPassAdditive(CMapRenderChunk* renderChunk);
    static void SetShaders(int32_t specular, int32_t unlitLayers);
    static void InitializeVertexShaderConstants(const C44Matrix& world, const C44Matrix& view);
    private:
    static CGxShader* GetVertexShader(int32_t pointLights, int32_t layers, int32_t specular, int32_t vertexColor, int32_t chunkSpecular, int32_t shadow);

    public:
    static void ComputeTexMatrices(C44Matrix& layerMatrix, C44Matrix& alphaMatrix, const C3Vector& offset, float scale);
    static void RenderMultiPassPixelShaderBigAlpha(CMapRenderChunk* renderChunk);
    static void RenderMultiPassPixelShader(CMapRenderChunk* renderChunk);
    static void RenderMultiPassVertexPixelShaderBigAlpha(CMapRenderChunk* renderChunk);
    static void RenderMultiPassVertexPixelShader(CMapRenderChunk* renderChunk);
    static void SetVertexShader(CMapRenderChunk* renderChunk, int32_t nTextures, BOOL chunkSpecular);
    static uint8_t* DecodeAlphaRLE(uint8_t* src, uint8_t* dst, int32_t count);
    static void SetupAlphaRows(uint8_t** shadowCursor, uint8_t** shadowRow, SLayerAlpha* layers, uint32_t size, uint8_t** alphaRows);
    static void SetupAlphaRows4444(uint32_t size, uint8_t** shadowRow, uint8_t** alphaRows, SLayerAlpha* layers, uint8_t** shadowCursor);
    static void __stdcall UnpackAlphaBitsFixed4444Mip0(uint16_t* dst, uint32_t size, SLayerAlpha* layer);
    static void __stdcall UnpackAlphaBitsFixed4444Mip1(uint16_t* dst, uint32_t size, SLayerAlpha* layer);
    static void __stdcall UnpackAlphaBitsUnfixed4444Mip0(uint16_t* dst, uint32_t size, SLayerAlpha* layer);
    static void __stdcall UnpackAlphaBitsUnfixed4444Mip1(uint16_t* dst, uint32_t size, SLayerAlpha* layer);
    static void __stdcall ExpandShadowBitsToTexels(uint16_t* dst, uint32_t size, uint8_t* shadowMap);
    static void __stdcall ExpandShadowBitsToTexelsMip(uint16_t* dst, uint32_t size, uint8_t* shadowMap);
    static void __stdcall UnpackAlphaShadowBitsFixed8888Mip0(CImVector* dstBase, int32_t dstOffset, int32_t dstPitch, uint32_t size, SLayerAlpha* cursors, int32_t alphaSlot, uint8_t* shadowMap);
    static void __stdcall UnpackAlphaShadowBitsFixed8888Mip1(CImVector* dstBase, int32_t dstOffset, int32_t dstPitch, uint32_t size, SLayerAlpha* cursors, int32_t alphaSlot, uint8_t* shadowMap);
    static void __stdcall UnpackAlphaShadowBitsFixed4444Mip0(uint16_t* dstBase, int32_t dstOffset, int32_t dstPitch, uint32_t size, SLayerAlpha* cursors, uint8_t* shadowMap);
    static void __stdcall UnpackAlphaShadowBitsFixed4444Mip1(uint16_t* dstBase, int32_t dstOffset, int32_t dstPitch, uint32_t size, SLayerAlpha* cursors, uint8_t* shadowMap);
    static void PackAlphaShadow4444(uint16_t* dst, uint8_t** alphaRows, uint8_t* shadowRow, uint32_t size);
    static void __stdcall UnpackAlphaShadowBitsUnfixed4444Mip0(uint16_t* dstBase, int32_t dstOffset, int32_t dstPitch, uint32_t size, SLayerAlpha* cursors, uint8_t* shadowMap);
    static void __stdcall UnpackAlphaShadowBitsUnfixed4444Mip1(uint16_t* dstBase, int32_t dstOffset, int32_t dstPitch, uint32_t size, SLayerAlpha* cursors, uint8_t* shadowMap);
    static void __stdcall RecreateAlphaBitsFixed8888Mip0(CImVector* dst, uint32_t size, SLayerAlpha* layer, uint8_t* shadowMap);
    static void __stdcall RecreateAlphaBitsFixed8888Mip1(CImVector* dst, uint32_t size, SLayerAlpha* layer, uint8_t* shadowMap);

    TSLink<CMapRenderChunk> m_renderChunkLink;
    uint8_t m_batchFlags; // BATCH_FLAGS
    uint8_t m_nLayers;
    int16_t m_layerFlags;
    float m_lastUpdateTime;
    CMapChunk* m_chunks [MAP_CHUNKS_PER_RENDER_BATCH];
    C3Vector m_vec1;
    CAaSphere m_sphere;
    CMapRenderChunkLayer m_layers [4];
    HTEXTURE m_shaderTexture;
    HTEXTURE m_shadowTexture;
    CMapChunkBuf* m_buf;
    CGxBatch m_batch;

    ~CMapRenderChunk();
    CMapRenderChunk();
    void AddBatch(CMapChunk* chunk1, CMapChunk* chunk2, C3Vector* position, uint8_t flags);
    void RenderPrep();
    void CreateLayers();
    void CreateLayer(CMapArea* area, SMLayer* layer, int32_t checkDuplicate);
    void AllocLayerTextures();
    void AllocShaderTexture();
    void AllocLayerTexture(CMapRenderChunkLayer* layer);
    void AllocShadowTexture();
    void UpdateLoaded();
    void UseStreamingBufs();
    void RenderPrepBufs(CGxBuf* vertexBuf, CGxBuf* indexBuf);
    void CreateShaderTexture();
    void CreateChunkLayerTex(CMapRenderChunkLayer* layer);
    void CreateShadowTex();
    void CollectLayerAlphaPtrs(CMapChunk* chunk, SLayerAlpha* layers);
    void UnpackAlphaShadowBits(void* dstBase, int32_t dstOffset, int32_t dstPitch, uint32_t size, SLayerAlpha* cursors, int32_t alphaSlot, uint8_t* shadowMap, int32_t genFormat, int32_t doNotFixAlphaMap);
    void UnpackAlphaBitsFixed8888Mip0(CImVector* dst, uint32_t size, uint8_t* shadowMap);
    void UnpackAlphaBitsFixed8888Mip1(CImVector* dst, uint32_t size, uint8_t* shadowMap);
    void UnpackAlphaBits(void* pixels, uint32_t size, SLayerAlpha* layerAlpha, uint8_t* shadowMap, int32_t layerMode, int32_t bigAlpha);
    void RenderSetup(BOOL useVertexShader);
    void RenderSolid();
    void RenderSolidVertexPixelShader();
    void FreeBuf();
    void FreeLayers();
    void SelectLights(CM2Lighting* lighting);
    void RenderSolidPixelShader();
    void RenderSinglePassPixelShader();
    void RenderSinglePassVertexPixelShader();
    void RenderSinglePass();
    void RenderZoneDebug();
};

struct CMapRenderChunk::SVertexShaderConstants {
    struct SPointLight {
        C3Vector m_position;
        float m_positionW;
        C3Vector m_color;
        float m_colorW;
        C3Vector m_attenuation;
        float m_attenuationW;
    };

    C44Matrix m_worldView;
    C44Matrix m_projection;
    C44Matrix m_viewTranspose;
    C4Vector m_fog;
    C4Vector m_texOffset [4];
    C4Vector m_texScale [6];
    C4Vector m_position;
    C4Vector m_sunDir;
    C3Vector m_sunAmbient;
    float m_sunAmbientW;
    C3Vector m_sunDiffuse;
    float m_sunDiffuseW;
    C3Vector m_sunSpecular;
    float m_sunSpecularW;
    SPointLight m_pointLights [3];
};

struct SMMapHeader {
    enum MAP_FLAGS : int32_t {
        HAS_GLOBAL_WMO = 1,
        VERTEX_COLORS = 2,
        BIG_ALPHA = 0x4,
        UNKNOWN_8 = 0x8,
    };

    enum MAP_BITS : int32_t {
        BIG_ALPHA_BIT_INDEX = 2,
    };

    uint32_t flags;
    uint32_t something;
    uint32_t unused [6];
};

struct CMapRenderChunk::SLayerAlpha {
    uint32_t m_flags;
    uint8_t* m_alpha;
};

#endif
