#ifndef ENGINE_SOURCE_FRAME_CBACKDROPGENERATOR_H
#define ENGINE_SOURCE_FRAME_CBACKDROPGENERATOR_H

#include <cstddef>
#include <cstdint>
#include "engine/base/RCString.h"
#include "engine/ui/frames/Types.h"
#include "engine/graphics/device/Types.h"
#include "engine/math/CImVector.h"

class CRect;
class CSimpleFrame;
class CStatus;
class XMLNode;
class CSimpleTexture;

class CBackdropGenerator {
    public:
    enum BACKDROPPIECES : uint32_t {
        LEFTSIDE = 0x01,
        RIGHTSIDE = 0x02,
        TOPSIDE = 0x04,
        BOTTOMSIDE = 0x08,
        TOPLEFTCORNER = 0x10,
        TOPRIGHTCORNER = 0x20,
        BOTTOMLEFTCORNER = 0x40,
        BOTTOMRIGHTCORNER = 0x80,
        BACKDROPONLY = 0,
        CORNERSONLY = TOPLEFTCORNER | TOPRIGHTCORNER | BOTTOMLEFTCORNER | BOTTOMRIGHTCORNER,
        SIDESONLY = LEFTSIDE | RIGHTSIDE | TOPSIDE | BOTTOMSIDE,
        THEWORKS = SIDESONLY | CORNERSONLY,
    };

    CSimpleTexture* m_backgroundTexture;
    CSimpleTexture* m_leftTexture;
    CSimpleTexture* m_rightTexture;
    CSimpleTexture* m_topTexture;
    CSimpleTexture* m_bottomTexture;
    CSimpleTexture* m_topLeftTexture;
    CSimpleTexture* m_topRightTexture;
    CSimpleTexture* m_bottomLeftTexture;
    CSimpleTexture* m_bottomRightTexture;
    RCString m_background; // Background texture file path.
    RCString m_border; // Border texture file path.
    uint32_t m_pieces;
    uint32_t m_tileBackground;
    uint32_t unused_0044;
    float m_cornerSize; // Border thickness and square corner size.
    float m_backgroundSize; // Background tile size; zero falls back to m_cornerSize.
    float m_topInset;
    float m_bottomInset;
    float m_leftInset;
    float m_rightInset;
    CImVector m_color; // Background vertex tint.
    CImVector m_borderColor;
    EGxBlend m_alphaMode;

    CBackdropGenerator();
    void DestroyTextures();
    void Generate(const CRect* rect);
    void LoadXML(XMLNode* node, CStatus* status);
    void SetBorderVertexColor(const CImVector& color);
    void SetOutput(CSimpleFrame* output);
    void SetVertexColor(const CImVector& color);
};

#endif
