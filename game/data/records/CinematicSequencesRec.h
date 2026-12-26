#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Cameras of a CinematicSequences.dbc record.
constexpr int32_t NUM_CINEMATIC_SEQUENCE_CAMERAS = 8;

class CinematicSequencesRec {
    public:
    int32_t m_ID;
    int32_t m_soundID;
    int32_t m_camera [NUM_CINEMATIC_SEQUENCE_CAMERAS];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\CinematicSequences.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&CinematicSequencesRec::m_ID),
            &CinematicSequencesRec::m_soundID,
            &CinematicSequencesRec::m_camera);
    }
};
