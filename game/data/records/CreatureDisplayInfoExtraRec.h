#ifndef WOW_SOURCE_DB_REC_CREATUREDISPLAYINFOEXTRAREC_H
#define WOW_SOURCE_DB_REC_CREATUREDISPLAYINFOEXTRAREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

// Inferred name: NPC item displays of a CreatureDisplayInfoExtra.dbc record.
constexpr int32_t NUM_CREATURE_DISPLAY_EXTRA_ITEMS = 11;

class CreatureDisplayInfoExtraRec {
    public:
    enum EXTRA_FLAGS : int32_t {
        HAS_BAKED_TEXTURE = 0x1, // for players
    };

    int32_t m_ID;
    int32_t m_DisplayRaceID;
    int32_t m_DisplaySexID;
    int32_t m_SkinID;
    int32_t m_FaceID;
    int32_t m_HairStyleID;
    int32_t m_HairColorID;
    int32_t m_FacialHairID;
    int32_t m_NPCItemDisplay [NUM_CREATURE_DISPLAY_EXTRA_ITEMS];
    int32_t m_flags;
    const char* m_BakeName;

    CreatureDisplayInfoExtraRec();
    ~CreatureDisplayInfoExtraRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 21;
    }

    static int32_t GetRowSize() {
        return 84;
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
