#include <cstdint>
#include "engine/graphics/device/gpu-resources/CGxPool.h"

CGxPool::CGxPool(EGxPoolTarget target, EGxPoolUsage usage, int32_t size, EGxPoolHintBits hint, const char* name) : m_target(target), m_usage(usage), m_size(size), m_apiSpecific(nullptr), m_offset(0), m_hint(hint), m_name(name) {
}

CGxPool::~CGxPool() = default;

void CGxPool::Invalidate() {
    for (CGxBuf* buf = this->m_bufList.Head(); buf; buf = this->m_bufList.Next(buf)) {
        buf->m_hasData = 0;
    }
}

void CGxPool::Discard() {
    for (CGxBuf* buf = this->m_bufList.Head(); buf; buf = this->m_bufList.Next(buf)) {
        buf->m_hasData = 0;
    }

    this->m_offset = 0;
}

void CGxPool::UnlinkBuf(CGxBuf* buf) {
    this->m_bufList.UnlinkNode(buf);
    buf->m_pool = nullptr;
}
