#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class CharacterFacialHairStylesRec {
    public:
    enum GEOSET_INDEX : int32_t {
        BEARD = 0,
        MOUSTACHE = 1,
        SIDEBURN = 2,
        FACIAL_JEWELRY = 3,
        EYE_EFFECTS = 4,
        COUNT = 5,
    };

    int32_t m_raceID;
    int32_t m_sexID;
    int32_t m_VariationID;
    int32_t m_geoset [GEOSET_INDEX::COUNT];
    int32_t m_generatedID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\CharacterFacialHairStyles.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::RowNumber(&CharacterFacialHairStylesRec::m_generatedID),
            &CharacterFacialHairStylesRec::m_raceID,
            &CharacterFacialHairStylesRec::m_sexID,
            &CharacterFacialHairStylesRec::m_VariationID,
            &CharacterFacialHairStylesRec::m_geoset);
    }
};
