#ifndef WOW_SOURCE_DB_REC_SPELLVISUALKITMODELATTACHREC_H
#define WOW_SOURCE_DB_REC_SPELLVISUALKITMODELATTACHREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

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

    SpellVisualKitModelAttachRec();
    ~SpellVisualKitModelAttachRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 10;
    }

    static int32_t GetRowSize() {
        return 40;
    }

    static bool NeedIDAssigned() {
        return false;
    }

    int32_t GetID() const {
        return this->m_id;
    }

    void SetID(int32_t id) {
        STORM_ASSERT(0);
    }
};

#endif
