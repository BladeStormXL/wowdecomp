#ifndef ENGINE_SOURCE_SCRN_LAYER_H
#define ENGINE_SOURCE_SCRN_LAYER_H

#include <cstdint>
#include "engine/base/Handle.h"
#include "engine/storm/Types.h"
#include "engine/storm/stpl.h"

class CILayer : public CHandleObject {
    public:
    RECTF rect;
    RECTF visible;
    float zorder;
    uint32_t flags;
    void* param;
    void (*m_paintFunc)(void* param, const RECTF* rect, const RECTF* visible, float elapsedSec);
    TSLink<CILayer> zorderlink;

    virtual ~CILayer();
};

void ILayerDestroy();
void ILayerInitialize();

#endif
