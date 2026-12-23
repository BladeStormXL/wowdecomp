#pragma once

#include <cstdint>
#include "game/data/db/DBClient.h"
#include "game/data/records/LiquidTypeRec.h"

/**
 * The liquid a file names, as the client can use it: itself when LiquidType has a row for it, else water. No liquid
 * (0) stays no liquid. What takes a liquid type from a file passes it through here once, so that what reads the row
 * later always finds one.
 */
inline uint32_t KnownLiquidType(uint32_t type) {
    return !type || g_liquidTypeDB.GetRecord(static_cast<int32_t>(type)) ? type : static_cast<uint32_t>(LIQUID_TYPE_WATER);
}
