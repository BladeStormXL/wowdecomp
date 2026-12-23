#include <cstdint>
#include "engine/graphics/screen/Layer.h"
#include "engine/graphics/screen/Perf.h"
#include "engine/graphics/screen/Scrn.h"
#include "engine/graphics/screen/Stock.h"

// STATIC: 0x00B49A24
static int32_t s_initParam;

// VERIFY: 1cb84010 manual
// OFFSET: 0x004A8D10
void ScrnDestroy() {
    ILayerDestroy();
    IStockDestroy();
}

// VERIFY: 47b62661 auto
// OFFSET: 0x004A8D20
void ScrnInitialize(int32_t param) {
    ILayerInitialize();
    s_initParam = param;
    IStockInitialize();
#ifdef WOWDECOMP_DEBUG_FEATURES
    // Debug feature: the 0.5.3 performance display (Perf.h), which 0.5.3's ScrnInitialize set up here.
    IPerfInitialize();
#endif
}
