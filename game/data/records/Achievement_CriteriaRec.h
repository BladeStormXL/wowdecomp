#ifndef WOW_SOURCE_DB_REC_ACHIEVEMENT_CRITERIAREC_H
#define WOW_SOURCE_DB_REC_ACHIEVEMENT_CRITERIAREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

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

    Achievement_CriteriaRec();
    ~Achievement_CriteriaRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 31;
    }

    static int32_t GetRowSize() {
        return 124;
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
