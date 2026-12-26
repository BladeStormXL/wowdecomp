#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class TransportPhysicsRec {
    public:
    int32_t m_id;
    float m_waveAmp;
    float m_waveTimeScale;
    float m_rollAmp;
    float m_rollTimeScale;
    float m_pitchAmp;
    float m_pitchTimeScale;
    float m_maxBank;
    float m_maxBankTurnSpeed;
    float m_speedDampThresh;
    float m_speedDamp;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\TransportPhysics.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&TransportPhysicsRec::m_id),
            &TransportPhysicsRec::m_waveAmp,
            &TransportPhysicsRec::m_waveTimeScale,
            &TransportPhysicsRec::m_rollAmp,
            &TransportPhysicsRec::m_rollTimeScale,
            &TransportPhysicsRec::m_pitchAmp,
            &TransportPhysicsRec::m_pitchTimeScale,
            &TransportPhysicsRec::m_maxBank,
            &TransportPhysicsRec::m_maxBankTurnSpeed,
            &TransportPhysicsRec::m_speedDampThresh,
            &TransportPhysicsRec::m_speedDamp);
    }
};
