#pragma once

#include <cstdint>
#include "game/entities/units/Unit.h"

struct ATTACKROUNDINFO;

/** What the debug features show of a unit. */
namespace Units {
#ifdef WOWDECOMP_DEBUG_FEATURES
    // Debug features (UnitDebug.cpp), in no release build.
    int32_t GetDebugStateInfo(Unit unit, ATTACKROUNDINFO* info);
    void DebugPathingPreAnimate(Unit unit);
    void RenderDebugPathing(Unit unit);
    void SetDebugHitRolls(Unit unit, const ATTACKROUNDINFO& info);
#endif
}

/** What the debug features show of players. */
namespace Players {
#ifdef WOWDECOMP_DEBUG_FEATURES
    // Debug feature (UnitDebug.cpp), stripped from the 3.3.5 release build.
    void TogglePlayerBounds();
#endif
}
