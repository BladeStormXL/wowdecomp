#ifndef WOW_SOURCE_DB_REC_HOLIDAYSREC_H
#define WOW_SOURCE_DB_REC_HOLIDAYSREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

// Holidays.dbc m_calendarFilterType, matching the calendarShowWeeklyHolidays,
// calendarShowDarkmoon and calendarShowBattlegrounds CVars (inferred names).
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

    HolidaysRec();
    ~HolidaysRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 55;
    }

    static int32_t GetRowSize() {
        return 220;
    }

    static bool NeedIDAssigned() {
        return false;
    }

    int32_t GetID() const {
        return this->m_id;
    }

    void SetID(int32_t id) {
        STORM_ASSERT(0);
    }
};

#endif
