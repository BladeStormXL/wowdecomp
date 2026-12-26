#pragma once

#include <cstdint>
#include "engine/formats/tables/StockRows.h"

class WorldChunkSoundsRec {
    public:
    int32_t m_id;
    int32_t m_chunkX;
    int32_t m_chunkY;
    int32_t m_subchunkX;
    int32_t m_subchunkY;
    int32_t m_zoneIntroMusicID;
    int32_t m_zoneMusicID;
    int32_t m_soundAmbienceID;
    int32_t m_soundProviderPreferencesID;
    int32_t m_generatedID;

    static constexpr const char* STOCK_FILE = "DBFilesClient\\WorldChunkSounds.dbc";

    static consteval auto StockColumns() {
        return Formats::StockList(
            Formats::RowNumber(&WorldChunkSoundsRec::m_generatedID),
            &WorldChunkSoundsRec::m_id,
            &WorldChunkSoundsRec::m_chunkX,
            &WorldChunkSoundsRec::m_chunkY,
            &WorldChunkSoundsRec::m_subchunkX,
            &WorldChunkSoundsRec::m_subchunkY,
            &WorldChunkSoundsRec::m_zoneIntroMusicID,
            &WorldChunkSoundsRec::m_zoneMusicID,
            &WorldChunkSoundsRec::m_soundAmbienceID,
            &WorldChunkSoundsRec::m_soundProviderPreferencesID);
    }
};
