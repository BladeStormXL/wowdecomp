#ifndef ENGINE_SOURCE_FRAME_CRENDERBATCH_H
#define ENGINE_SOURCE_FRAME_CRENDERBATCH_H

#include <cstddef>
#include <cstdint>
#include "engine/ui/frames/CSimpleBatchedMesh.h"
#include "engine/graphics/device/Types.h"
#include "engine/storm/stpl.h"
#include "engine/services/Types.h"

class C2Vector;
class C3Vector;
class CGxShader;
struct CGxStringBatch;
class CImVector;
class CSimpleFontString;
class CSimpleTexture;

struct RENDERCALLBACKNODE : public TSLinkedNode<RENDERCALLBACKNODE> {
    void (*m_callback)(void* param);
    void* param;
};

class CRenderBatch {
    public:
    uint32_t m_count;
    TSGrowableArray<CSimpleBatchedMesh> m_texturelist;
    CGxStringBatch* m_stringbatch;
    TSList<RENDERCALLBACKNODE, TSGetLink<RENDERCALLBACKNODE> > m_callbacks;
    TSLink<CRenderBatch> m_renderLink;

    virtual ~CRenderBatch();

    CRenderBatch();
    void Clear();
    void Finish();
    void Queue(HTEXTURE texture, EGxBlend alphaMode, int32_t posCount, const C3Vector* position, const C2Vector* texCoord, int32_t colorCount, const CImVector* color, int32_t idxCount, const uint16_t* indices, CGxShader* shader);
    void QueueCallback(void (*callback)(void*), void* param);
    void QueueFontString(CSimpleFontString* string);
    void QueueTexture(CSimpleTexture* texture);
};

#endif
