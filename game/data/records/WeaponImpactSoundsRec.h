#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"
#include "game/sound/Types.h"

// Impact sounds of a WeaponImpactSounds.dbc record.
constexpr int32_t NUM_WEAPON_IMPACT_SOUNDS = 10;

class WeaponImpactSoundsRec {
    public:
    int32_t m_ID;
    int32_t m_WeaponSubClassID;
    PARRYMATERIALS m_ParrySoundType;
    int32_t m_impactSoundID [NUM_WEAPON_IMPACT_SOUNDS];
    int32_t m_critImpactSoundID [NUM_WEAPON_IMPACT_SOUNDS];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\WeaponImpactSounds.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&WeaponImpactSoundsRec::m_ID),
            &WeaponImpactSoundsRec::m_WeaponSubClassID,
            &WeaponImpactSoundsRec::m_ParrySoundType,
            &WeaponImpactSoundsRec::m_impactSoundID,
            &WeaponImpactSoundsRec::m_critImpactSoundID);
    }
};
