#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class GMSurveyAnswersRec {
    public:
    int32_t m_id;
    int32_t m_sortIndex;
    int32_t m_gmsurveyQuestionID;
    const char* m_answer;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\GMSurveyAnswers.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&GMSurveyAnswersRec::m_id),
            &GMSurveyAnswersRec::m_sortIndex,
            &GMSurveyAnswersRec::m_gmsurveyQuestionID,
            Formats::Localised(&GMSurveyAnswersRec::m_answer));
    }
};
