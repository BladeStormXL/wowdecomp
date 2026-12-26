#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Questions of a GMSurveySurveys.dbc record.
constexpr int32_t NUM_GM_SURVEY_QUESTIONS = 10;

class GMSurveySurveysRec {
    public:
    int32_t m_id;
    int32_t m_questionIds [NUM_GM_SURVEY_QUESTIONS];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\GMSurveySurveys.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&GMSurveySurveysRec::m_id),
            &GMSurveySurveysRec::m_questionIds);
    }
};
