#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Extended UI state variables of a WorldStateUI.dbc record.
constexpr int32_t NUM_WORLD_STATE_UI_EXTENDED_VARIABLES = 3;

// WorldStateUI.dbc m_type, as the client sorts the rows.
enum WORLD_STATE_UI_TYPE : int32_t {
    WORLD_STATE_UI_TYPE_DEFAULT = 0, // Always-up world state UI.
    WORLD_STATE_UI_TYPE_UNKNOWN_1 = 1, // Listed like WORLD_STATE_UI_TYPE_DEFAULT.
    WORLD_STATE_UI_TYPE_BATTLEFIELD_STAT = 2, // Battleground score column for the active map.
    WORLD_STATE_UI_TYPE_TIMER = 3, // Raises WORLD_STATE_UI_TIMER_UPDATE every second.
};

class WorldStateUIRec {
    public:
    int32_t m_id;
    int32_t m_mapID;
    int32_t m_areaID;
    int32_t m_phaseShift;
    const char* m_icon;
    const char* m_string;
    const char* m_tooltip;
    int32_t m_stateVariable;
    int32_t m_type; // WORLD_STATE_UI_TYPE
    const char* m_dynamicIcon;
    const char* m_dynamicTooltip;
    const char* m_extendedUi;
    int32_t m_extendedUistateVariable [NUM_WORLD_STATE_UI_EXTENDED_VARIABLES];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\WorldStateUI.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&WorldStateUIRec::m_id),
            &WorldStateUIRec::m_mapID,
            &WorldStateUIRec::m_areaID,
            &WorldStateUIRec::m_phaseShift,
            &WorldStateUIRec::m_icon,
            Formats::Localised(&WorldStateUIRec::m_string),
            Formats::Localised(&WorldStateUIRec::m_tooltip),
            &WorldStateUIRec::m_stateVariable,
            &WorldStateUIRec::m_type,
            &WorldStateUIRec::m_dynamicIcon,
            Formats::Localised(&WorldStateUIRec::m_dynamicTooltip),
            &WorldStateUIRec::m_extendedUi,
            &WorldStateUIRec::m_extendedUistateVariable);
    }
};
