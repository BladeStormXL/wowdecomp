#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Holidays.dbc m_calendarFilterType, matching the calendarShowWeeklyHolidays,
// calendarShowDarkmoon and calendarShowBattlegrounds CVars.
enum HOLIDAY_CALENDAR_FILTER_TYPE : int32_t {
    HOLIDAY_CALENDAR_FILTER_NONE            = -1,
    HOLIDAY_CALENDAR_FILTER_WEEKLY_HOLIDAYS = 0,
    HOLIDAY_CALENDAR_FILTER_DARKMOON        = 1,
    HOLIDAY_CALENDAR_FILTER_BATTLEGROUNDS   = 2,
};

// Column counts per Holidays.dbc record.
static const uint32_t MAX_HOLIDAY_DURATIONS = 10;
static const uint32_t MAX_HOLIDAY_DATES = 26;

class HolidaysRec {
    public:
    int32_t m_id;
    int32_t m_duration [MAX_HOLIDAY_DURATIONS];
    int32_t m_date [MAX_HOLIDAY_DATES];
    int32_t m_region;
    int32_t m_looping;
    int32_t m_calendarFlags [MAX_HOLIDAY_DURATIONS];
    int32_t m_holidayNameID;
    int32_t m_holidayDescriptionID;
    const char* m_textureFileName;
    int32_t m_priority;
    int32_t m_calendarFilterType; // ENUM HOLIDAY_CALENDAR_FILTER_TYPE
    int32_t m_flags;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\Holidays.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&HolidaysRec::m_id),
            &HolidaysRec::m_duration,
            &HolidaysRec::m_date,
            &HolidaysRec::m_region,
            &HolidaysRec::m_looping,
            &HolidaysRec::m_calendarFlags,
            &HolidaysRec::m_holidayNameID,
            &HolidaysRec::m_holidayDescriptionID,
            &HolidaysRec::m_textureFileName,
            &HolidaysRec::m_priority,
            &HolidaysRec::m_calendarFilterType,
            &HolidaysRec::m_flags);
    }
};
