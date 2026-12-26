#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// ObjectEffect.dbc m_effectRecType: what m_effectRecID refers to.
enum OBJECT_EFFECT_REC_TYPE : int32_t {
    OBJECT_EFFECT_REC_TYPE_SOUND_KIT = 1, // m_effectRecID is a sound kit (SoundEntries) ID.
    OBJECT_EFFECT_REC_TYPE_UNKNOWN_2 = 2, // Skipped by the one-shot update; no other client reader.
};

// ObjectEffect.dbc m_triggerType: which CObjectEffectGroupDef list the effect joins.
enum OBJECT_EFFECT_TRIGGER_TYPE : int32_t {
    OBJECT_EFFECT_TRIGGER_ENTER = 1,
    OBJECT_EFFECT_TRIGGER_LOOP = 2,
    OBJECT_EFFECT_TRIGGER_EXIT = 3,
    OBJECT_EFFECT_TRIGGER_EVENT = 4, // Grouped by m_eventType.
};

class ObjectEffectRec {
    public:
    int32_t m_id;
    const char* m_name;
    int32_t m_objectEffectGroupID;
    int32_t m_triggerType; // OBJECT_EFFECT_TRIGGER_TYPE
    int32_t m_eventType;
    int32_t m_effectRecType; // OBJECT_EFFECT_REC_TYPE
    int32_t m_effectRecID;
    int32_t m_attachment;
    float m_offset [3];
    int32_t m_objectEffectModifierID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\ObjectEffect.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&ObjectEffectRec::m_id),
            &ObjectEffectRec::m_name,
            &ObjectEffectRec::m_objectEffectGroupID,
            &ObjectEffectRec::m_triggerType,
            &ObjectEffectRec::m_eventType,
            &ObjectEffectRec::m_effectRecType,
            &ObjectEffectRec::m_effectRecID,
            &ObjectEffectRec::m_attachment,
            &ObjectEffectRec::m_offset,
            &ObjectEffectRec::m_objectEffectModifierID);
    }
};
