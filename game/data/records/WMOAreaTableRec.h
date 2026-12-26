#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

// WMOAreaTable.dbc flags tested by the client; names follow EnumeratedString WMOAreaTable::Flags.
enum WMO_AREA_FLAGS : int32_t {
    WMO_AREA_FLAG_NONE                           = 0x00000000,
    WMO_AREA_FLAG_RENDER_MINIMAP                 = 0x00000001,
    WMO_AREA_FLAG_FORCE_INDOORS                  = 0x00000002,
    // Tested before WMO_AREA_FLAG_FORCE_INDOORS.
    WMO_AREA_FLAG_FORCE_OUTDOORS                 = 0x00000004,
    WMO_AREA_FLAG_GENERATE_SINGLE_EXTERIOR_MAP   = 0x00000008,
    WMO_AREA_FLAG_STORMWIND                      = 0x00000010,
    WMO_AREA_FLAG_CHUNK_USES_TERRAIN_FOR_MINIMAP = 0x00000020,
};

// WMO group IDs (m_WMOGroupID) the client tests directly, named from their m_AreaName_lang.
enum WMO_GROUP_ID : int32_t {
    WMO_GROUP_ID_RAVENS_WATCH = 23015, // "Raven's Watch"
    WMO_GROUP_ID_EAGLES_EYE = 23016, // "Eagle's Eye"
};

class WMOAreaTableRec {
    public:
    int32_t m_ID;
    int32_t m_WMOID;
    int32_t m_NameSetID;
    int32_t m_WMOGroupID;
    int32_t m_SoundProviderPref;
    int32_t m_SoundProviderPrefUnderwater;
    int32_t m_ambienceID;
    int32_t m_ZoneMusic;
    int32_t m_IntroSound;
    int32_t m_Flags; // WMO_AREA_FLAGS
    int32_t m_areaTableID;
    const char* m_AreaName_lang; // the current locale's string

    static constexpr const char* STOCK_FILE = "DBFilesClient\\WMOAreaTable.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::Id(&WMOAreaTableRec::m_ID),
            &WMOAreaTableRec::m_WMOID,
            &WMOAreaTableRec::m_NameSetID,
            &WMOAreaTableRec::m_WMOGroupID,
            &WMOAreaTableRec::m_SoundProviderPref,
            &WMOAreaTableRec::m_SoundProviderPrefUnderwater,
            &WMOAreaTableRec::m_ambienceID,
            &WMOAreaTableRec::m_ZoneMusic,
            &WMOAreaTableRec::m_IntroSound,
            &WMOAreaTableRec::m_Flags,
            &WMOAreaTableRec::m_areaTableID,
            Formats::Localised(&WMOAreaTableRec::m_AreaName_lang));
    }
};
