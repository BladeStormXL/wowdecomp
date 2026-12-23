#ifndef WOW_SOURCE_WORLDCLIENT_MAPCHUNKLIQUID_H
#define WOW_SOURCE_WORLDCLIENT_MAPCHUNKLIQUID_H

#include <cstddef>
#include <cstdint>
#include "engine/graphics/device/Types.h"
#include "engine/storm/stpl.h"

struct CGxBuf;
struct CGxPool;
class CMap;
class CMapChunkLiquidBuf;
class CMapChunkLiquid;

class CMapChunkLiquidBuf {
    public:
    enum FLAGS : uint32_t {
        NONE = 0x0,
        // Free buffers with this bit are never released by Update's idle flush; no caller sets it.
        UNKNOWN_1 = 0x1,
    };

    static CMapChunkLiquidBuf* Alloc(uint32_t vertexCount, uint32_t indexCount, int32_t flags, EGxVertexBufferFormat format);
    static void Free(CMapChunkLiquidBuf* buf);
    static void Update(float elapsed);

    CMapChunkLiquidBuf();
    ~CMapChunkLiquidBuf();
    bool Valid() const;
    CGxBuf* GetVertexBuffer() const { return this->m_vertexBuf; } // (inferred)
    CGxBuf* GetIndexBuffer() const { return this->m_indexBuf; } // (inferred)

    private:
    friend class CMap; // (inferred)
    friend class CMapChunkLiquid; // (inferred)

    static TSList<CMapChunkLiquid, TSGetExplicitLink<CMapChunkLiquid> > s_bufEntryList;

    static CMapChunkLiquidBuf* CreateBuf(uint32_t vertexCount, uint32_t indexCount, int32_t flags, uint32_t vertexSize);
#if defined(WOWDECOMP_ASSERTIONS)
    static void AssertCacheEmpty();
#endif

    uint32_t m_flags;
    float m_flushTimer;
    uint32_t m_vertexDataSize;
    uint32_t m_indexDataSize;
    CGxBuf* m_vertexBuf;
    CGxBuf* m_indexBuf;
    CGxPool* m_vertexPool;
    CGxPool* m_indexPool;
    TSLink<CMapChunkLiquidBuf> m_link;
};

class CMapChunkLiquid {
    public:
    uint32_t m_vertexDataSize;
    uint32_t m_indexDataSize;
    TSExplicitList<CMapChunkLiquidBuf, offsetof(CMapChunkLiquidBuf, m_link)> m_liquids;
    TSLink<CMapChunkLiquid> m_link;

    CMapChunkLiquid();
    ~CMapChunkLiquid();
};

#endif
