#ifndef ENGINE_SOURCE_FRAME_CSIMPLEBATCHEDMESH_H
#define ENGINE_SOURCE_FRAME_CSIMPLEBATCHEDMESH_H

#include <cstddef>
#include <cstdint>
#include "engine/graphics/device/Types.h"
#include "engine/math/C2Vector.h"
#include "engine/services/Types.h"

class C3Vector;
class CGxShader;
class CGxTex;
class CImVector;

struct CSimpleBatchedMesh {
    public:
    HTEXTURE m_texture;
    CGxTex* m_texSort;
    EGxBlend m_alphaMode;
    CGxShader* m_shader;
    uint32_t m_positionCount;
    const C3Vector* m_position;
    const C2Vector* m_texCoord;
    const CImVector* m_color;
    uint32_t m_colorCount;
    const uint16_t* m_indices;
    uint32_t m_indexCount;
    int32_t m_onAtlas;
    float m_atlasScale;
    C2Vector m_atlasOffset;
};

#endif
