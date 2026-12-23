#ifndef ENGINE_SOURCE_FRAME_CFRAMESTRATANODE_H
#define ENGINE_SOURCE_FRAME_CFRAMESTRATANODE_H

#include <cstddef>
#include <cstdint>
#include "engine/ui/frames/CRenderBatch.h"
#include "engine/ui/frames/CSimpleFrame.h"
#include "engine/storm/stpl.h"

class CFrameStrataNode {
    private:
    friend class CFrameStrata; // Access inferred from frame insertion and batch construction.
    friend class CSimpleTop; // Access inferred from batch invalidation.

    TSExplicitList<CSimpleFrame, offsetof(CSimpleFrame, m_strataLink)> m_pendingFrames;
    public:
    TSExplicitList<CSimpleFrame, offsetof(CSimpleFrame, m_strataLink)> frames;
    private:
    CSimpleFrame* pendingFrame;
    CRenderBatch batches [NUM_SIMPLEFRAME_DRAWLAYERS];
    int32_t batchDirty;
    public:
    TSExplicitList<CRenderBatch, offsetof(CRenderBatch, m_renderLink)> renderList;

    CFrameStrataNode();
    ~CFrameStrataNode();
    int32_t BuildBatches();
    void OnLayerUpdate(float elapsedSec);
    int32_t RemoveFrame(CSimpleFrame* frame);
};

#endif
