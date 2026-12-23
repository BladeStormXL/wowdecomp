#ifndef ENGINE_SOURCE_GX_BUFFER_H
#define ENGINE_SOURCE_GX_BUFFER_H

#include <cstddef>
#include <cstdint>
#include "engine/graphics/device/gpu-resources/Types.h"
#include "engine/graphics/device/Types.h"

class VertexBufDesc {
    public:
    CGxVertexAttrib* attribs;
    uint32_t attribCount;
    uint32_t size;
    uint32_t mask;
};

namespace Buffer {
    extern const VertexBufDesc s_vertexBufDesc[GxVertexBufferFormats_Last];
}

#endif
