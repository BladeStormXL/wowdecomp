#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Bits of the EmotesText m_emoteText slot index chosen when an emote is shown.
enum EMOTES_TEXT_SLOT : uint32_t {
    EMOTES_TEXT_SLOT_TARGET_IS_PLAYER = 0x1, // The target is the active player.
    EMOTES_TEXT_SLOT_SENDER_IS_PLAYER = 0x2, // The active player sent it.
    EMOTES_TEXT_SLOT_NO_TARGET = 0x4,
    EMOTES_TEXT_SLOT_FEMALE = 0x8, // Female sender; falls back to the slot without this bit.
    NUM_EMOTES_TEXT_SLOTS = 16,
};

class EmotesTextRec {
    public:
    int32_t m_ID;
    const char* m_name;
    int32_t m_emoteID;
    int32_t m_emoteText [NUM_EMOTES_TEXT_SLOTS];

    static constexpr const char* STOCK_FILE = "DBFilesClient\\EmotesText.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&EmotesTextRec::m_ID),
            &EmotesTextRec::m_name,
            &EmotesTextRec::m_emoteID,
            &EmotesTextRec::m_emoteText);
    }
};
