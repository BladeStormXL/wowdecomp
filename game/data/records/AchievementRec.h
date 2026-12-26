#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// 3.3.5 Achievement.dbc flags. Names describe verified client behavior.
// Keep the signed32 file field and formatting APIs raw, including unknown bits.
enum ACHIEVEMENT_FLAGS : int32_t {
    ACHIEVEMENT_FLAG_NONE                         = 0x00000000,
    ACHIEVEMENT_FLAG_STATISTIC                    = 0x00000001,
    ACHIEVEMENT_FLAG_HIDDEN                       = 0x00000002,
    ACHIEVEMENT_FLAG_NO_COMPLETION_VISUAL         = 0x00000004,
    ACHIEVEMENT_FLAG_SUM                          = 0x00000008,
    ACHIEVEMENT_FLAG_MAXIMUM                      = 0x00000010,
    ACHIEVEMENT_FLAG_COMPLETED_CRITERIA_COUNT     = 0x00000020,
    ACHIEVEMENT_FLAG_AVERAGE_PER_DAY              = 0x00000040,
    ACHIEVEMENT_FLAG_PROGRESS_BAR                 = 0x00000080,
    // Realm-first DBC classifications; the client forwards these bits to Lua.
    ACHIEVEMENT_FLAG_REALM_FIRST_REACH            = 0x00000100,
    ACHIEVEMENT_FLAG_REALM_FIRST_KILL             = 0x00000200,
    ACHIEVEMENT_FLAG_HIDE_NAME_ON_TIE             = 0x00000400,
    ACHIEVEMENT_FLAG_HIDE_UNTIL_COMPLETED         = 0x00000800,
};

class AchievementRec {
    public:
    int32_t m_id;
    int32_t m_faction;
    int32_t m_instanceID;
    int32_t m_supercedes;
    const char* m_title;
    const char* m_description;
    int32_t m_category;
    int32_t m_points;
    int32_t m_uiOrder;
    int32_t m_flags;
    int32_t m_iconID;
    const char* m_reward;
    int32_t m_minimumCriteria;
    int32_t m_sharesCriteria;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\Achievement.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&AchievementRec::m_id),
            &AchievementRec::m_faction,
            &AchievementRec::m_instanceID,
            &AchievementRec::m_supercedes,
            Formats::Localised(&AchievementRec::m_title),
            Formats::Localised(&AchievementRec::m_description),
            &AchievementRec::m_category,
            &AchievementRec::m_points,
            &AchievementRec::m_uiOrder,
            &AchievementRec::m_flags,
            &AchievementRec::m_iconID,
            Formats::Localised(&AchievementRec::m_reward),
            &AchievementRec::m_minimumCriteria,
            &AchievementRec::m_sharesCriteria);
    }
};
