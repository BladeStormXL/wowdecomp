#ifndef ENGINE_SOURCE_FRAME_CSIMPLEFONTSTRINGATTRIBUTES_H
#define ENGINE_SOURCE_FRAME_CSIMPLEFONTSTRINGATTRIBUTES_H

#include <cstddef>
#include <cstdint>
#include "engine/base/RCString.h"
#include "engine/ui/frames/Types.h"
#include "engine/math/C2Vector.h"
#include "engine/math/CImVector.h"

class CSimpleFontString;

enum FONT_ATTRIBUTE_UPDATE_FLAGS : uint32_t {
    FLAG_FONT_UPDATE = 1,
    FLAG_STYLE_UPDATE = 2,
    FLAG_COLOR_UPDATE = 4,
    FLAG_SHADOW_UPDATE = 8,
    FLAG_SPACING_UPDATE = 16,
    FLAG_COMPLETE_UPDATE = 31,
};

enum FONT_ATTRIBUTE_PRESENT_FLAGS : uint32_t {
    FLAG_FONT_PRESENT = 0x100,
    FLAG_STYLE_PRESENT = 0x200,
    FLAG_COLOR_PRESENT = 0x400,
    FLAG_SHADOW_PRESENT = 0x800,
    FLAG_SPACING_PRESENT = 0x1000,
};

class CSimpleFontStringAttributes {
    public:
    uint32_t m_flags;
    RCString m_font;
    float m_fontHeight;
    uint32_t m_fontFlags;
    float m_spacing;
    uint32_t m_styleFlags;
    CImVector m_color;
    CImVector m_shadowColor;
    C2Vector m_shadowOffset;

    CSimpleFontStringAttributes();
    CSimpleFontStringAttributes& operator=(const CSimpleFontStringAttributes& source);
    int32_t SetFont(const char* fontName, float fontHeight, uint32_t fontFlags);
    void SetJustifyH(uint8_t justify);
    void SetJustifyV(uint8_t justify);
    void SetShadow(const CImVector& color, const C2Vector& offset);
    void SetShadowOffset(const C2Vector& offset);
    void Update(CSimpleFontString* string, int32_t flags);
    void Update(CSimpleFontStringAttributes& attributes, int32_t flags);
};

#endif
