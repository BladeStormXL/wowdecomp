#pragma once

#include <cstddef>
#include <cstdint>
#include "engine/storm/stpl.h"

class CSimpleFontString;
class CSimpleTexture;
struct GXUEMBEDDEDTEXTUREINFO;

class CSimpleEmbeddedTexture {
    public:
    CSimpleTexture* m_texture;
    TSLink<CSimpleEmbeddedTexture> m_link;

    CSimpleEmbeddedTexture();
    ~CSimpleEmbeddedTexture();
    void InitEmbeddedTexture(CSimpleFontString* string, const GXUEMBEDDEDTEXTUREINFO* info);
};
