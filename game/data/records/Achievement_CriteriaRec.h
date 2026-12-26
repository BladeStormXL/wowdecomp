#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Achievement_Criteria.dbc flags tested by the client (also returned to Lua).
// PROGRESS_BAR and HIDDEN follow FrameXML ACHIEVEMENT_CRITERIA_*.
enum ACHIEVEMENT_CRITERIA_FLAGS : int32_t {
    ACHIEVEMENT_CRITERIA_FLAG_NONE         = 0x00000000,
    ACHIEVEMENT_CRITERIA_FLAG_PROGRESS_BAR = 0x00000001,
    ACHIEVEMENT_CRITERIA_FLAG_HIDDEN       = 0x00000002,
    // The quantity is a packed date.
    ACHIEVEMENT_CRITERIA_FLAG_IS_DATE      = 0x00000010,
    // The quantity is an amount of copper.
    ACHIEVEMENT_CRITERIA_FLAG_IS_MONEY     = 0x00000020,
};

class Achievement_CriteriaRec {
    public:
    int32_t m_id;
    int32_t m_achievementID;
    int32_t m_type;
    int32_t m_assetID;
    int32_t m_quantity;
    int32_t m_startEvent;
    int32_t m_startAsset;
    int32_t m_failEvent;
    int32_t m_failAsset;
    const char* m_description;
    int32_t m_flags; // ACHIEVEMENT_CRITERIA_FLAGS
    int32_t m_timerStartEvent;
    int32_t m_timerAssetID;
    int32_t m_timerTime;
    int32_t m_uiOrder;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\Achievement_Criteria.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&Achievement_CriteriaRec::m_id),
            &Achievement_CriteriaRec::m_achievementID,
            &Achievement_CriteriaRec::m_type,
            &Achievement_CriteriaRec::m_assetID,
            &Achievement_CriteriaRec::m_quantity,
            &Achievement_CriteriaRec::m_startEvent,
            &Achievement_CriteriaRec::m_startAsset,
            &Achievement_CriteriaRec::m_failEvent,
            &Achievement_CriteriaRec::m_failAsset,
            Formats::Localised(&Achievement_CriteriaRec::m_description),
            &Achievement_CriteriaRec::m_flags,
            &Achievement_CriteriaRec::m_timerStartEvent,
            &Achievement_CriteriaRec::m_timerAssetID,
            &Achievement_CriteriaRec::m_timerTime,
            &Achievement_CriteriaRec::m_uiOrder);
    }
};
