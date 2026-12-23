#ifndef ENGINE_SOURCE_GX_CGXPOOL_H
#define ENGINE_SOURCE_GX_CGXPOOL_H

#include <cstddef>
#include <cstdint>
#include "engine/graphics/device/gpu-resources/CGxBuf.h"
#include "engine/graphics/device/gpu-resources/Types.h"
#include "engine/graphics/device/Types.h"
#include "engine/storm/stpl.h"

struct CGxBuf;
struct CGxPool;

struct CGxPool : public TSLinkedNode<CGxPool> {
    EGxPoolTarget m_target;
    EGxPoolUsage m_usage;
    int32_t m_size;
    void* m_apiSpecific;
    void* m_mem;
    int32_t m_offset;
    TSList<CGxBuf> m_bufList;
    EGxPoolHintBits m_hint;
    const char* m_name;

    CGxPool(EGxPoolTarget target, EGxPoolUsage usage, int32_t size, EGxPoolHintBits hint, const char* name);
    ~CGxPool();
    void Discard();
    void Invalidate();
    void UnlinkBuf(CGxBuf* buf);
};

#endif
