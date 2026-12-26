#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"
#include "game/data/records/LiquidTypeRec.h"

// AreaTable.dbc flags tested by the client. Names follow EnumeratedString AreaTable::Flags
// except FLYABLE and NO_FLYING, whose bits mean something else in that later table.
enum AREA_FLAGS : int32_t {
    AREA_FLAG_NONE                      = 0x00000000,
    AREA_FLAG_EMIT_BREATH_PARTICLES     = 0x00000001,
    // Use this area's own breath particle bit instead of the parent area's.
    AREA_FLAG_BREATH_PARTICLES_OVERRIDE_PARENT = 0x00000002,
    // City-only chat channels are listed here.
    AREA_FLAG_ALLOW_TRADE_CHANNEL       = 0x00000008,
    // Reports zone PvP info even on normal realms.
    AREA_FLAG_ENEMIES_PVP_FLAGGED       = 0x00000010,
    // GetZonePVPInfo reports "arena".
    AREA_FLAG_FREE_FOR_ALL_PVP          = 0x00000080,
    // Linked chat channels use the AREA_FLAG_LINKED_CHAT_SPECIAL_AREA area's name here.
    AREA_FLAG_LINKED_CHAT_SET_IN_CITIES = 0x00000100,
    AREA_FLAG_LINKED_CHAT_SPECIAL_AREA  = 0x00000200,
    AREA_FLAG_FLYABLE                   = 0x00000400,
    // GetZonePVPInfo reports "sanctuary".
    AREA_FLAG_NO_PVP                    = 0x00000800,
    // Keeps its own ambient multiplier instead of the parent area's.
    AREA_FLAG_SUBZONE_AMBIENT_MULTIPLIER = 0x00002000,
    AREA_FLAG_PVP_POI                   = 0x00008000,
    // GetZonePVPInfo reports "contested" instead of the faction-relative type.
    AREA_FLAG_CONTESTED                 = 0x00040000,
    // GetZonePVPInfo reports "combat".
    AREA_FLAG_COMBAT_ZONE               = 0x01000000,
    AREA_FLAG_FORCE_INDOORS             = 0x02000000,
    // Tested before AREA_FLAG_FORCE_INDOORS.
    AREA_FLAG_FORCE_OUTDOORS            = 0x04000000,
    AREA_FLAG_HEARTH_AND_RESURRECT      = 0x08000000,
    AREA_FLAG_NO_FLYING                 = 0x20000000,
};

class AreaTableRec {
    public:
    int32_t m_ID;
    int32_t m_ContinentID;
    int32_t m_parentAreaID;
    int32_t m_AreaBit;
    int32_t m_flags; // AREA_FLAGS
    int32_t m_SoundProviderPref;
    int32_t m_SoundProviderPrefUnderwater;
    int32_t m_ambienceID;
    int32_t m_ZoneMusic;
    int32_t m_IntroSound;
    int32_t m_explorationLevel;
    const char* m_AreaName_lang; // the current locale's string
    int32_t m_factionGroupMask;
    int32_t m_liquidTypeID[NUM_LIQUID_BASIC_TYPES]; // indexed by LIQUID_BASIC_TYPE
    float m_minElevation;
    float m_ambientMultiplier;
    int32_t m_lightID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\AreaTable.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&AreaTableRec::m_ID),
            &AreaTableRec::m_ContinentID,
            &AreaTableRec::m_parentAreaID,
            &AreaTableRec::m_AreaBit,
            &AreaTableRec::m_flags,
            &AreaTableRec::m_SoundProviderPref,
            &AreaTableRec::m_SoundProviderPrefUnderwater,
            &AreaTableRec::m_ambienceID,
            &AreaTableRec::m_ZoneMusic,
            &AreaTableRec::m_IntroSound,
            &AreaTableRec::m_explorationLevel,
            Formats::Localised(&AreaTableRec::m_AreaName_lang),
            &AreaTableRec::m_factionGroupMask,
            &AreaTableRec::m_liquidTypeID,
            &AreaTableRec::m_minElevation,
            &AreaTableRec::m_ambientMultiplier,
            &AreaTableRec::m_lightID);
    }
};
