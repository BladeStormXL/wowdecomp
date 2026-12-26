#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Maps of a BattlemasterList.dbc record.
constexpr int32_t NUM_BATTLEMASTER_LIST_MAPS = 8;

// BattlemasterList.dbc IDs the client special-cases.
enum BATTLEMASTER_LIST_ID : int32_t {
    // Random battleground queue: the joined map comes from the queue data (NPC_PVPQUEUE_ANYWHERE).
    BATTLEMASTER_LIST_RANDOM_BATTLEGROUND = 32,
};

class BattlemasterListRec {
    public:
    int32_t m_id;
    int32_t m_mapID [NUM_BATTLEMASTER_LIST_MAPS];
    int32_t m_instanceType;
    int32_t m_groupsAllowed;
    const char* m_name;
    int32_t m_maxGroupSize;
    int32_t m_holidayWorldState;
    int32_t m_minLevel;
    int32_t m_maxLevel;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\BattlemasterList.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&BattlemasterListRec::m_id),
            &BattlemasterListRec::m_mapID,
            &BattlemasterListRec::m_instanceType,
            &BattlemasterListRec::m_groupsAllowed,
            Formats::Localised(&BattlemasterListRec::m_name),
            &BattlemasterListRec::m_maxGroupSize,
            &BattlemasterListRec::m_holidayWorldState,
            &BattlemasterListRec::m_minLevel,
            &BattlemasterListRec::m_maxLevel);
    }
};
