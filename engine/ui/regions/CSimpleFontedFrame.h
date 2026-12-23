#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/ui/regions/CSimpleFont.h"

class CSimpleFontedFrameFont;

class CSimpleFontedFrame {
    public:
    virtual void FontUpdated(CSimpleFontedFrameFont* font, int32_t flags) = 0;
};

class CSimpleFontedFrameFont : public CSimpleFont {
    public:
    CSimpleFontedFrame* m_frame;

    void UpdateObjects() override;

    CSimpleFontedFrameFont(CSimpleFontedFrame* frame);
};
