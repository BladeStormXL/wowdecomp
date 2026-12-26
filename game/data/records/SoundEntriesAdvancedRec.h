#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

enum SI2_SOUND_USAGE : int32_t;
enum SI2_SOUND_GROUP : int32_t;

class SoundEntriesAdvancedRec {
    public:
    int32_t m_id;
    int32_t m_soundEntryID;
    float m_innerRadius2d;
    int32_t m_timeA;
    int32_t m_timeB;
    int32_t m_timeC;
    int32_t m_timeD;
    int32_t m_randomOffsetRange;
    SI2_SOUND_USAGE m_usage;
    int32_t m_timeIntervalMin;
    int32_t m_timeIntervalMax;
    SI2_SOUND_GROUP m_volumeSliderCategory;
    float m_duckToSfx;
    float m_duckToMusic;
    float m_duckToAmbience;
    float m_innerRadiusOfInfluence;
    float m_outerRadiusOfInfluence;
    int32_t m_timeToDuck;
    int32_t m_timeToUnduck;
    float m_insideAngle;
    float m_outsideAngle;
    float m_outsideVolume;
    float m_outerRadius2d;
    const char* m_name;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SoundEntriesAdvanced.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SoundEntriesAdvancedRec::m_id),
            &SoundEntriesAdvancedRec::m_soundEntryID,
            &SoundEntriesAdvancedRec::m_innerRadius2d,
            &SoundEntriesAdvancedRec::m_timeA,
            &SoundEntriesAdvancedRec::m_timeB,
            &SoundEntriesAdvancedRec::m_timeC,
            &SoundEntriesAdvancedRec::m_timeD,
            &SoundEntriesAdvancedRec::m_randomOffsetRange,
            &SoundEntriesAdvancedRec::m_usage,
            &SoundEntriesAdvancedRec::m_timeIntervalMin,
            &SoundEntriesAdvancedRec::m_timeIntervalMax,
            &SoundEntriesAdvancedRec::m_volumeSliderCategory,
            &SoundEntriesAdvancedRec::m_duckToSfx,
            &SoundEntriesAdvancedRec::m_duckToMusic,
            &SoundEntriesAdvancedRec::m_duckToAmbience,
            &SoundEntriesAdvancedRec::m_innerRadiusOfInfluence,
            &SoundEntriesAdvancedRec::m_outerRadiusOfInfluence,
            &SoundEntriesAdvancedRec::m_timeToDuck,
            &SoundEntriesAdvancedRec::m_timeToUnduck,
            &SoundEntriesAdvancedRec::m_insideAngle,
            &SoundEntriesAdvancedRec::m_outsideAngle,
            &SoundEntriesAdvancedRec::m_outsideVolume,
            &SoundEntriesAdvancedRec::m_outerRadius2d,
            &SoundEntriesAdvancedRec::m_name);
    }
};
