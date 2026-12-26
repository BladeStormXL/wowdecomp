#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

enum WEAPONSWING_SOUNDTYPES : int32_t;
enum WEAPONSWINGTYPES : int32_t;

class WeaponSwingSounds2Rec {
    public:
    int32_t m_ID;
    WEAPONSWING_SOUNDTYPES m_SwingType;
    WEAPONSWINGTYPES m_Crit;
    int32_t m_SoundID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\WeaponSwingSounds2.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&WeaponSwingSounds2Rec::m_ID),
            &WeaponSwingSounds2Rec::m_SwingType,
            &WeaponSwingSounds2Rec::m_Crit,
            &WeaponSwingSounds2Rec::m_SoundID);
    }
};
