#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class ItemDisplayInfoRec {
    public:
    enum GEOSET_GROUP : int32_t {
        PRIMARY = 0,
        SECONDARY = 1,
        ROBE = 2,
        COUNT = 3,
    };

    enum DISPLAY_FLAGS : int32_t {
        GUILD_TABARD = 0x1, // Emblazoned Tabard (Common)
        // 0x2: meaning unverified; external labels include hide-underwear and no-sheathed-kit.
        HIDE_PANTS_AND_BELT = 0x4, // HidePantsAndBelt
    };

    enum DISPLAY_BITS : int32_t {
        HIDE_PANTS_AND_BELT_BIT_INDEX = 2,
    };

    int32_t m_ID;
    const char* m_modelName [2]; // max 227 bytes: strcat after Item\ObjectComponents\<folder>\ into a 260-byte path (head models add _<ChrRaces ClientPrefix><M/F>.mdx)
    const char* m_modelTexture [2]; // max 224 bytes: strcat as Item\ObjectComponents\<folder>\<name>.blp into a 260-byte path
    const char* m_inventoryIcon [2];
    int32_t m_geosetGroup [GEOSET_GROUP::COUNT];
    int32_t m_flags;
    int32_t m_spellVisualID;
    int32_t m_groupSoundIndex;
    int32_t m_helmetGeosetVisID [2];
    const char* m_texture [8]; // max 126 bytes as Item\TextureComponents\<section>\<name>_U.blp (TextureCacheCreateTexture asserts): name max 79 in the Torso sections, 81 in Arm and Leg, 85 in Hand and Foot
    int32_t m_itemVisual;
    int32_t m_particleColorID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\ItemDisplayInfo.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&ItemDisplayInfoRec::m_ID),
            &ItemDisplayInfoRec::m_modelName,
            &ItemDisplayInfoRec::m_modelTexture,
            &ItemDisplayInfoRec::m_inventoryIcon,
            &ItemDisplayInfoRec::m_geosetGroup,
            &ItemDisplayInfoRec::m_flags,
            &ItemDisplayInfoRec::m_spellVisualID,
            &ItemDisplayInfoRec::m_groupSoundIndex,
            &ItemDisplayInfoRec::m_helmetGeosetVisID,
            &ItemDisplayInfoRec::m_texture,
            &ItemDisplayInfoRec::m_itemVisual,
            &ItemDisplayInfoRec::m_particleColorID);
    }
};
