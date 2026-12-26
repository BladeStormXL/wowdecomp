#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

enum CGCameraShakeType : int32_t;
enum CGCameraDir : int32_t;

class CameraShakesRec {
    public:
    int32_t m_ID;
    CGCameraShakeType m_shakeType;
    CGCameraDir m_direction;
    float m_amplitude;
    float m_frequency;
    float m_duration;
    float m_phase;
    float m_coefficient;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\CameraShakes.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&CameraShakesRec::m_ID),
            &CameraShakesRec::m_shakeType,
            &CameraShakesRec::m_direction,
            &CameraShakesRec::m_amplitude,
            &CameraShakesRec::m_frequency,
            &CameraShakesRec::m_duration,
            &CameraShakesRec::m_phase,
            &CameraShakesRec::m_coefficient);
    }
};
