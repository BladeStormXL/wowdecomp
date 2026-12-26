#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class WorldStateZoneSoundsRec {
    public:
    int32_t m_worldStateID;
    int32_t m_worldStateValue;
    int32_t m_areaID;
    int32_t m_wmoareaID;
    int32_t m_zoneIntroMusicID;
    int32_t m_zoneMusicID;
    int32_t m_soundAmbienceID;
    int32_t m_soundProviderPreferencesID;
    int32_t m_generatedID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\WorldStateZoneSounds.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::RowNumber(&WorldStateZoneSoundsRec::m_generatedID),
            &WorldStateZoneSoundsRec::m_worldStateID,
            &WorldStateZoneSoundsRec::m_worldStateValue,
            &WorldStateZoneSoundsRec::m_areaID,
            &WorldStateZoneSoundsRec::m_wmoareaID,
            &WorldStateZoneSoundsRec::m_zoneIntroMusicID,
            &WorldStateZoneSoundsRec::m_zoneMusicID,
            &WorldStateZoneSoundsRec::m_soundAmbienceID,
            &WorldStateZoneSoundsRec::m_soundProviderPreferencesID);
    }
};
