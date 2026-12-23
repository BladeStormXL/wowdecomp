#ifndef ENGINE_SOURCE_GX_CGXFORMAT_H
#define ENGINE_SOURCE_GX_CGXFORMAT_H

#include <cstddef>
#include <cstdint>
#include "engine/math/C2iVector.h"

struct CGxFormat {
    enum Format {
        Fmt_Rgb565 = 0,
        Fmt_ArgbX888 = 1,
        Fmt_Argb8888 = 2,
        Fmt_Argb2101010 = 3,
        Fmt_Ds160 = 4,
        Fmt_Ds24X = 5,
        Fmt_Ds248 = 6,
        Fmt_Ds320 = 7,
        Formats_Last = 8,
    };

    // m_maximize; named from the window style ICreateWindow picks (inferred).
    // The gxMaximize CVar only sets NONE or SCREEN.
    enum Maximize : int32_t {
        Maximize_None = 0, // overlapped window
        Maximize_Screen = 1, // visible popup sized to the screen
        Maximize_Unknown_2 = 2, // hidden popup
    };

    uint32_t apiSpecificModeID;
    bool hwCursor;
    int8_t fixLag;
    int8_t window;
    bool aspect;
    uint8_t unused_0009[3];
    int32_t maximize; // Maximize
    CGxFormat::Format depthFormat;
    C2iVector size;
    uint32_t backBufferCount;
    uint32_t multisampleCount;
    float multisampleQuality;
    CGxFormat::Format colorFormat;
    uint32_t refreshRate;
    uint32_t vsync;
    int32_t fixedFunction [6];
    C2iVector pos;

    CGxFormat();
    CGxFormat(bool window, const C2iVector& size, CGxFormat::Format colorFormat, CGxFormat::Format depthFormat, uint32_t refreshRate, uint32_t vsync, bool fixLag, bool hwCursor, bool aspect, int32_t maximize);
};

#endif
