#ifndef ENGINE_SOURCE_GX_CGXBUF_H
#define ENGINE_SOURCE_GX_CGXBUF_H

#include <cstdint>
#include "engine/storm/stpl.h"

struct CGxPool;

struct CGxBuf : public TSLinkedNode<CGxBuf> {
    CGxPool* m_pool;
    uint32_t m_itemSize;
    uint32_t m_itemCount;
    uint32_t m_size;
    uint32_t m_index;
    uint8_t m_hasData;
    uint8_t m_valid;
    uint8_t m_dirty;
    uint8_t unk_001F;
    /// (port) What the device keeps for this buffer.
    void* m_apiSpecific;

    CGxBuf(CGxPool* pool, uint32_t itemSize, uint32_t itemCount, uint32_t index);
};

#endif
