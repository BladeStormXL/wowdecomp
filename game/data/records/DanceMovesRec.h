#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// DanceMoves.dbc m_type, by what Players::PlayDanceMove does with m_param;
// HOLD and REPEAT follow the records' "Hold - N Sec" / "Repeat - N Sec" names.
enum DANCE_MOVE_TYPE : int32_t {
    DANCE_MOVE_ANIMATION        = 0, // m_param is an animation ID
    DANCE_MOVE_SPELL_VISUAL_KIT = 1, // m_param is a SpellVisualKit ID
    DANCE_MOVE_SOUND_KIT        = 2, // m_param is a SoundEntries ID
    DANCE_MOVE_HOLD             = 3, // m_param is a wait in seconds
    DANCE_MOVE_REPEAT           = 4, // waits, then replays the previous move
};

class DanceMovesRec {
    public:
    int32_t m_id;
    int32_t m_type; // ENUM DANCE_MOVE_TYPE
    int32_t m_param;
    int32_t m_fallback;
    int32_t m_racemask;
    const char* m_internalName;
    const char* m_name;
    int32_t m_lockID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\DanceMoves.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&DanceMovesRec::m_id),
            &DanceMovesRec::m_type,
            &DanceMovesRec::m_param,
            &DanceMovesRec::m_fallback,
            &DanceMovesRec::m_racemask,
            &DanceMovesRec::m_internalName,
            Formats::Localised(&DanceMovesRec::m_name),
            &DanceMovesRec::m_lockID);
    }
};
