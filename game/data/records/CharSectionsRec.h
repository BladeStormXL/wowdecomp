#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

enum COMPONENT_VARIATIONS : int32_t;

class CharSectionsRec {
    public:
    enum SECTION_FLAGS : int32_t {
        PLAYER = 0x1,
        BARBERSHOP = 0x2,
        DEATH_KNIGHT = 0x4,
        NPC_SKIN = 0x8,
        DEATH_KNIGHT_COMPATIBLE = 0x10,
        PLAYER_OR_BARBERSHOP = 0x3,
        DEATH_KNIGHT_OR_NPC_SKIN = 0xC,
        DEATH_KNIGHT_VARIANTS = 0x14,
    };

    enum TEXTURE_INDEX : int32_t {
        SKIN_BODY = 0,
        SKIN_EXTRA = 1,
        FACE_LOWER = 0,
        FACE_UPPER = 1,
        FACIAL_HAIR_LOWER = 0,
        FACIAL_HAIR_UPPER = 1,
        HAIR_SCALP = 0,
        HAIR_LOWER = 1,
        HAIR_UPPER = 2,
        UNDERWEAR_LOWER = 0,
        UNDERWEAR_UPPER = 1,
        COUNT = 3,
    };

    int32_t m_id;
    int32_t m_raceID;
    int32_t m_sexID;
    COMPONENT_VARIATIONS m_baseSection;
    const char* m_textureName [TEXTURE_INDEX::COUNT]; // max 126 bytes: TextureCacheCreateTexture asserts on a longer name (128-byte buffer)
    SECTION_FLAGS m_flags;
    int32_t m_variationIndex;
    int32_t m_colorIndex;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\CharSections.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&CharSectionsRec::m_id),
            &CharSectionsRec::m_raceID,
            &CharSectionsRec::m_sexID,
            &CharSectionsRec::m_baseSection,
            &CharSectionsRec::m_textureName,
            &CharSectionsRec::m_flags,
            &CharSectionsRec::m_variationIndex,
            &CharSectionsRec::m_colorIndex);
    }
};
