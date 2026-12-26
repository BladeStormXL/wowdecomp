#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// Texture variations of a CreatureDisplayInfo.dbc record.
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

    static constexpr const char* STOCK_FILE = "DBFilesClient\\CreatureDisplayInfo.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&CreatureDisplayInfoRec::m_ID),
            &CreatureDisplayInfoRec::m_modelID,
            &CreatureDisplayInfoRec::m_soundID,
            &CreatureDisplayInfoRec::m_extendedDisplayInfoID,
            &CreatureDisplayInfoRec::m_creatureModelScale,
            &CreatureDisplayInfoRec::m_creatureModelAlpha,
            &CreatureDisplayInfoRec::m_textureVariation,
            &CreatureDisplayInfoRec::m_portraitTextureName,
            &CreatureDisplayInfoRec::m_sizeClass,
            &CreatureDisplayInfoRec::m_bloodID,
            &CreatureDisplayInfoRec::m_npcsoundID,
            &CreatureDisplayInfoRec::m_particleColorID,
            &CreatureDisplayInfoRec::m_creatureGeosetData,
            &CreatureDisplayInfoRec::m_objectEffectPackageID);
    }
};
