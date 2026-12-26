#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class SoundSamplePreferencesRec {
    public:
    int32_t m_ID;
    int32_t m_field0603592001;
    int32_t m_field0603592002;
    int32_t m_EAX2SampleRoom;
    int32_t m_field0603592004;
    int32_t m_field0603592005;
    float m_field0603592006;
    int32_t m_field0603592007;
    float m_EAX2SampleOcclusionLFRatio;
    float m_EAX2SampleOcclusionRoomRatio;
    int32_t m_field0603592010;
    float m_EAX1EffectLevel;
    int32_t m_field0603592012;
    float m_field0603592013;
    float m_EAX3SampleExclusion;
    float m_field0603592015;
    int32_t m_field0603592016;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SoundSamplePreferences.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SoundSamplePreferencesRec::m_ID),
            &SoundSamplePreferencesRec::m_field0603592001,
            &SoundSamplePreferencesRec::m_field0603592002,
            &SoundSamplePreferencesRec::m_EAX2SampleRoom,
            &SoundSamplePreferencesRec::m_field0603592004,
            &SoundSamplePreferencesRec::m_field0603592005,
            &SoundSamplePreferencesRec::m_field0603592006,
            &SoundSamplePreferencesRec::m_field0603592007,
            &SoundSamplePreferencesRec::m_EAX2SampleOcclusionLFRatio,
            &SoundSamplePreferencesRec::m_EAX2SampleOcclusionRoomRatio,
            &SoundSamplePreferencesRec::m_field0603592010,
            &SoundSamplePreferencesRec::m_EAX1EffectLevel,
            &SoundSamplePreferencesRec::m_field0603592012,
            &SoundSamplePreferencesRec::m_field0603592013,
            &SoundSamplePreferencesRec::m_EAX3SampleExclusion,
            &SoundSamplePreferencesRec::m_field0603592015,
            &SoundSamplePreferencesRec::m_field0603592016);
    }
};
