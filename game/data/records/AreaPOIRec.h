#ifndef WOW_SOURCE_DB_REC_AREAPOIREC_H
#define WOW_SOURCE_DB_REC_AREAPOIREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

// Inferred name: icons of an AreaPOI.dbc record.
constexpr int32_t NUM_AREA_POI_ICONS = 9;

// AreaPOI.dbc flags tested by the client; names follow EnumeratedString AreaPOI::Flags.
enum AREA_POI_FLAGS : int32_t {
    AREA_POI_FLAG_NONE                      = 0x00000000,
    // Loaded into its continent's minimap POI list.
    AREA_POI_FLAG_SHOW_ON_MINIMAP           = 0x00000001,
    // Drawn on the minimap while in range.
    AREA_POI_FLAG_SHOW_MINIMAP_ICON         = 0x00000002,
    AREA_POI_FLAG_WORLDMAP_ZONE_ZOOM        = 0x00000004,
    AREA_POI_FLAG_WORLDMAP_CONTINENT_ZOOM   = 0x00000008,
    AREA_POI_FLAG_WORLDMAP_WORLD_ZOOM       = 0x00000010,
    // The map landmark uses the POI icon.
    AREA_POI_FLAG_ALWAYS_DRAW_ICON_WORLDMAP = 0x00000080,
    // The minimap direction arrow is kept while indoors.
    AREA_POI_FLAG_SHOW_WHEN_INDOORS         = 0x00000100,
    // GetMapLandmarkInfo showInBattleMap.
    AREA_POI_FLAG_SHOW_IN_BATTLEMAP         = 0x00000200,
    // Only shown on its own area's zone map.
    AREA_POI_FLAG_ONLY_SHOW_IN_CURRENT_AREA = 0x00000400,
};

class AreaPOIRec {
    public:
    int32_t m_ID;
    int32_t m_importance;
    int32_t m_icon [NUM_AREA_POI_ICONS];
    int32_t m_factionID;
    float m_pos [3];
    int32_t m_continentID;
    int32_t m_flags; // AREA_POI_FLAGS
    int32_t m_areaID;
    const char* m_name_lang;
    const char* m_description;
    int32_t m_worldStateID;
    int32_t m_worldMapLink;

    AreaPOIRec();
    ~AreaPOIRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 54;
    }

    static int32_t GetRowSize() {
        return 216;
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
