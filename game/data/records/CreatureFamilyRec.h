#ifndef WOW_SOURCE_DB_REC_CREATUREFAMILYREC_H
#define WOW_SOURCE_DB_REC_CREATUREFAMILYREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

// Inferred name: skill lines of a CreatureFamily.dbc record.
constexpr int32_t NUM_CREATURE_FAMILY_SKILL_LINES = 2;

class CreatureFamilyRec {
    public:
    int32_t m_ID;
    float m_minScale;
    int32_t m_minScaleLevel;
    float m_maxScale;
    int32_t m_maxScaleLevel;
    int32_t m_skillLine [NUM_CREATURE_FAMILY_SKILL_LINES];
    int32_t m_petFoodMask;
    int32_t m_petTalentType;
    int32_t m_categoryEnumID;
    const char* m_name;
    const char* m_iconFile;

    CreatureFamilyRec();
    ~CreatureFamilyRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 28;
    }

    static int32_t GetRowSize() {
        return 112;
    }

    static bool NeedIDAssigned() {
        return false;
    }

    int32_t GetID() const {
        return this->m_ID;
    }

    void SetID(int32_t id) {
        STORM_ASSERT(0);
    }
};

#endif
