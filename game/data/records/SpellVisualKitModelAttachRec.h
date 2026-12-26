#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class SpellVisualKitModelAttachRec {
    public:
    int32_t m_id;
    int32_t m_parentSpellVisualKitID;
    int32_t m_spellVisualEffectNameID;
    int32_t m_attachmentID;
    float m_offset [3];
    float m_yaw;
    float m_pitch;
    float m_roll;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\SpellVisualKitModelAttach.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&SpellVisualKitModelAttachRec::m_id),
            &SpellVisualKitModelAttachRec::m_parentSpellVisualKitID,
            &SpellVisualKitModelAttachRec::m_spellVisualEffectNameID,
            &SpellVisualKitModelAttachRec::m_attachmentID,
            &SpellVisualKitModelAttachRec::m_offset,
            &SpellVisualKitModelAttachRec::m_yaw,
            &SpellVisualKitModelAttachRec::m_pitch,
            &SpellVisualKitModelAttachRec::m_roll);
    }
};
