#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/storm/stpl.h"

class CSimpleFont;
class CSimpleFontStringAttributes;

class CSimpleFontable {
    public:
    CSimpleFont* m_fontObject;
    uint32_t m_fontableFlags;
    TSLink<CSimpleFontable> m_fontableLink;

    virtual ~CSimpleFontable();
    virtual void FontObjectUpdated(CSimpleFontStringAttributes& attributes) = 0;

    CSimpleFontable();
    void SetFontObject(CSimpleFont* font);
};
