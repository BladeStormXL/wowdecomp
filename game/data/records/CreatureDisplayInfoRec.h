#ifndef WOW_SOURCE_DB_REC_CREATUREDISPLAYINFOREC_H
#define WOW_SOURCE_DB_REC_CREATUREDISPLAYINFOREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

// Inferred name: texture variations of a CreatureDisplayInfo.dbc record.
constexpr int32_t NUM_CREATURE_TEXTURE_VARIATIONS = 3;

class CreatureDisplayInfoRec {
    public:
    int32_t m_ID;
    int32_t m_modelID;
    int32_t m_soundID;
    int32_t m_extendedDisplayInfoID;
    float m_creatureModelScale;
    int32_t m_creatureModelAlpha;
    const char* m_textureVariation [NUM_CREATURE_TEXTURE_VARIATIONS]; // max 259 bytes with the folder of CreatureModelData ModelName: strcpy into a 260-byte path
    const char* m_portraitTextureName;
    int32_t m_sizeClass;
    int32_t m_bloodID;
    int32_t m_npcsoundID;
    int32_t m_particleColorID;
    int32_t m_creatureGeosetData;
    int32_t m_objectEffectPackageID;

    CreatureDisplayInfoRec();
    ~CreatureDisplayInfoRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 16;
    }

    static int32_t GetRowSize() {
        return 64;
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
