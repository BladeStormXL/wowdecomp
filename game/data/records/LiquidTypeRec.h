#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// LiquidType.dbc flags; names follow the EnumeratedString LiquidType flags.
enum LIQUID_TYPE_FLAGS : int32_t {
    LIQUID_TYPE_FLAG_NONE                    = 0x00000000,
    LIQUID_TYPE_FLAG_RIPPLE                  = 0x00000001,
    LIQUID_TYPE_FLAG_SPLASH                  = 0x00000002,
    // Walkable surface: kept by walk-on-liquid queries; entities ripple even above it.
    LIQUID_TYPE_FLAG_WATER_WALKING           = 0x00000004,
    LIQUID_TYPE_FLAG_PARTICLES               = 0x00000008,
    LIQUID_TYPE_FLAG_PARTICLE_FOG            = 0x00000010,
    // Underwater fog only applies when the WMO fog has SMOFog::F_ALLOW_UNDERWATER_FOG.
    LIQUID_TYPE_FLAG_WMO_FOG_CONTROL         = 0x00000020,
    // Underwater fog copies the group fog instead of blending.
    LIQUID_TYPE_FLAG_NO_INTERIOR_FOG_BLEND   = 0x00000040,
    // No water sound while the listener is inside.
    LIQUID_TYPE_FLAG_OUTDOOR_AMBIENCE_ONLY   = 0x00000080,
    // Fog is only applied when the WMO fog has SMOFog::F_ALLOW_SLIME_FOG.
    LIQUID_TYPE_FLAG_WMO_FOG_CONTROL_SLIME   = 0x00000100,
    LIQUID_TYPE_FLAG_FORCE_EXTERIOR_LIGHTING = 0x00000200,
};

// LiquidTypeRec::m_basicType, the basic kind of a liquid.
// Basic IDs below NUM_BASIC_LIQUID_TYPES cycle through these, so (id - 1) & 3
// gives the type; AreaTable m_liquidTypeID is indexed by it. Names follow the
// DBC records (Water, Ocean, Magma, Slime).
enum LIQUID_BASIC_TYPE : int32_t {
    LIQUID_BASIC_TYPE_WATER = 0,
    LIQUID_BASIC_TYPE_OCEAN = 1,
    LIQUID_BASIC_TYPE_MAGMA = 2,
    LIQUID_BASIC_TYPE_SLIME = 3,
    NUM_LIQUID_BASIC_TYPES  = 4,
};

// LiquidType.dbc rows the client uses directly, named after m_name.
enum LIQUID_TYPE_ID : int32_t {
    LIQUID_TYPE_WATER              = 1,
    LIQUID_TYPE_OCEAN              = 2,
    LIQUID_TYPE_MAGMA              = 3,
    LIQUID_TYPE_SLIME              = 4,
    LIQUID_TYPE_WMO_WATER          = 13,
    LIQUID_TYPE_WMO_OCEAN          = 14,
    LIQUID_TYPE_GREEN_LAVA         = 15,
    LIQUID_TYPE_WMO_WATER_INTERIOR = 17,
    LIQUID_TYPE_WMO_MAGMA          = 19,
    LIQUID_TYPE_WMO_SLIME          = 20,
    NUM_BASIC_LIQUID_TYPES         = 21,
};

// LiquidTypeRec::m_particleMovement. As the particles of a liquid move:
// 0 drifts on the particle's own wave, 1 moves by s_sinkSpeed, 2 by s_riseSpeed and any
// other value holds still. The 3.3.5 DBC only uses 0 (water/slime) and 1 (magma).
enum LIQUID_PARTICLE_MOVEMENT : int32_t {
    LIQUID_PARTICLE_MOVEMENT_DEFAULT = 0,
    LIQUID_PARTICLE_MOVEMENT_SINK = 1,
    LIQUID_PARTICLE_MOVEMENT_RISE = 2,
};

class LiquidTypeRec {
    public:
    int32_t m_id;
    const char* m_name;
    int32_t m_flags; // LIQUID_TYPE_FLAGS
    int32_t m_basicType; // ENUM LIQUID_BASIC_TYPE
    int32_t m_soundID;
    int32_t m_spellID;
    float m_maxDarkenDepth;
    float m_fogDarkenIntensity;
    float m_ambDarkenIntensity;
    float m_dirDarkenIntensity;
    int32_t m_lightID;
    float m_particleScale;
    int32_t m_particleMovement; // ENUM LIQUID_PARTICLE_MOVEMENT
    int32_t m_particleTexSlots;
    int32_t m_materialID;
    const char* m_texture [6];
    int32_t m_color [2];
    float m_float [18];
    int32_t m_int [4];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\LiquidType.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&LiquidTypeRec::m_id),
            &LiquidTypeRec::m_name,
            &LiquidTypeRec::m_flags,
            &LiquidTypeRec::m_basicType,
            &LiquidTypeRec::m_soundID,
            &LiquidTypeRec::m_spellID,
            &LiquidTypeRec::m_maxDarkenDepth,
            &LiquidTypeRec::m_fogDarkenIntensity,
            &LiquidTypeRec::m_ambDarkenIntensity,
            &LiquidTypeRec::m_dirDarkenIntensity,
            &LiquidTypeRec::m_lightID,
            &LiquidTypeRec::m_particleScale,
            &LiquidTypeRec::m_particleMovement,
            &LiquidTypeRec::m_particleTexSlots,
            &LiquidTypeRec::m_materialID,
            &LiquidTypeRec::m_texture,
            &LiquidTypeRec::m_color,
            &LiquidTypeRec::m_float,
            &LiquidTypeRec::m_int);
    }
};
