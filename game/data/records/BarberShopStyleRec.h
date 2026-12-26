#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// BarberShopStyle.dbc m_type, also the CGBarberShop selector index (GetBarberShopInfo
// type - 1). Hair color has no style records.
enum BARBER_SHOP_STYLE_TYPE : int32_t {
    BARBER_SHOP_HAIR_STYLE  = 0,
    BARBER_SHOP_HAIR_COLOR  = 1,
    BARBER_SHOP_FACIAL_HAIR = 2,
    BARBER_SHOP_SKIN_COLOR  = 3,
    NUM_BARBER_SHOP_STYLE_TYPES = 4,
};

class BarberShopStyleRec {
    public:
    int32_t m_id;
    int32_t m_type; // ENUM BARBER_SHOP_STYLE_TYPE
    const char* m_displayName;
    const char* m_description;
    float m_costModifier;
    int32_t m_race;
    int32_t m_sex;
    int32_t m_data;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\BarberShopStyle.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&BarberShopStyleRec::m_id),
            &BarberShopStyleRec::m_type,
            Formats::Localised(&BarberShopStyleRec::m_displayName),
            Formats::Localised(&BarberShopStyleRec::m_description),
            &BarberShopStyleRec::m_costModifier,
            &BarberShopStyleRec::m_race,
            &BarberShopStyleRec::m_sex,
            &BarberShopStyleRec::m_data);
    }
};
