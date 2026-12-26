#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class CinematicCameraRec {
    public:
    int32_t m_ID;
    const char* m_model;
    int32_t m_soundID;
    float m_origin [3];
    float m_originFacing;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\CinematicCamera.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&CinematicCameraRec::m_ID),
            &CinematicCameraRec::m_model,
            &CinematicCameraRec::m_soundID,
            &CinematicCameraRec::m_origin,
            &CinematicCameraRec::m_originFacing);
    }
};
