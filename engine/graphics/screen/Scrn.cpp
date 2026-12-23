#include <cstdint>
#include "engine/graphics/screen/Layer.h"
#include "engine/graphics/screen/Perf.h"
#include "engine/graphics/screen/Scrn.h"
#include "engine/graphics/screen/Stock.h"

static int32_t s_initParam;

void ScrnDestroy() {
    ILayerDestroy();
    IStockDestroy();
}

void ScrnInitialize(int32_t param) {
    ILayerInitialize();
    s_initParam = param;
    IStockInitialize();
#ifdef WOWDECOMP_DEBUG_FEATURES
    // Debug feature: the 0.5.3 performance display (Perf.h), which 0.5.3's ScrnInitialize set up here.
    IPerfInitialize();
#endif
}
