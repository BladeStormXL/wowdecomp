#include <cstdint>
#include "engine/base/Coordinate.h"
#include "engine/base/Handle.h"
#include "engine/graphics/util/GxuDebugDraw.h"
#include "engine/graphics/fonts/GxuFont.h"
#include "engine/platform/Path.h"
#include "engine/graphics/screen/Scrn.h"
#include "engine/graphics/screen/Stock.h"
#include "engine/graphics/fonts/TextBlock.h"
#include "engine/storm/storm.h"

static const float s_stockObjectHeights[SCRNSTOCKOBJECTS] = { 0.01953125f, 0.01953125f };

static HTEXTFONT s_stockObjects[SCRNSTOCKOBJECTS];

void ScrnSetStockFont(SCRNSTOCK stockID, const char* fontTexturePath) {
    if (s_stockObjects[stockID]) {
        HandleClose(reinterpret_cast<HOBJECT>(s_stockObjects[stockID]));
    }

    s_stockObjects[stockID] = TextBlockGenerateFont(fontTexturePath, 0, NDCToDDCHeight(s_stockObjectHeights[stockID]));
    STORM_ASSERT(s_stockObjects[stockID]);
}

HTEXTFONT ScrnGetStockFont(SCRNSTOCK stockID) {
    if (stockID >= SCRNSTOCKOBJECTS) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);

        return nullptr;
    }

    return s_stockObjects[stockID];
}

float ScrnGetStockFontHeight(SCRNSTOCK stockID) {
    if (stockID >= SCRNSTOCKOBJECTS) {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);

        return 0.0f;
    }

    return s_stockObjectHeights[stockID];
}

void IStockInitialize() {
    GxuFontInitialize();

    char fontTexturePath[260];
    OsBuildFontFilePath("FRIZQT__.TTF", fontTexturePath, sizeof(fontTexturePath));

    if (fontTexturePath[0]) {
        ScrnSetStockFont(STOCK_SYSFONT, fontTexturePath);
    } else {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
    }

    if (fontTexturePath[0]) {
        ScrnSetStockFont(STOCK_PERFFONT, fontTexturePath);
    } else {
        SErrSetLastError(STORM_ERROR_INVALID_PARAMETER);
    }
}

void IStockDestroy() {
    for (uint32_t i = 0; i < SCRNSTOCKOBJECTS; i++) {
        if (s_stockObjects[i]) {
            HandleClose(reinterpret_cast<HOBJECT>(s_stockObjects[i]));
        }

        s_stockObjects[i] = nullptr;
    }

#ifdef WOWDECOMP_GXU_DEBUG_DRAW
    // Debug features: the debug-draw text drawer holds a font and strings, so it goes before GxuFontShutdown.
    GxuShutdownDebugDraw();
#endif

    GxuFontShutdown();
}
