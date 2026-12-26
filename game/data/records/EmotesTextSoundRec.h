#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class EmotesTextSoundRec {
    public:
    int32_t m_id;
    int32_t m_emotesTextID;
    int32_t m_raceID;
    int32_t m_sexID;
    int32_t m_soundID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\EmotesTextSound.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&EmotesTextSoundRec::m_id),
            &EmotesTextSoundRec::m_emotesTextID,
            &EmotesTextSoundRec::m_raceID,
            &EmotesTextSoundRec::m_sexID,
            &EmotesTextSoundRec::m_soundID);
    }
};
