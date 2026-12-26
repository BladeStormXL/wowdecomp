#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class GMSurveyQuestionsRec {
    public:
    int32_t m_id;
    const char* m_question;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\GMSurveyQuestions.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&GMSurveyQuestionsRec::m_id),
            Formats::Localised(&GMSurveyQuestionsRec::m_question));
    }
};
