#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class GMSurveyCurrentSurveyRec {
    public:
    int32_t m_id;
    int32_t m_gmsurveyID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\GMSurveyCurrentSurvey.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&GMSurveyCurrentSurveyRec::m_id),
            &GMSurveyCurrentSurveyRec::m_gmsurveyID);
    }
};
