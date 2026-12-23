#ifndef WOW_SOURCE_DB_REC_WORLDMAPOVERLAYREC_H
#define WOW_SOURCE_DB_REC_WORLDMAPOVERLAYREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

// Inferred name: areas of a WorldMapOverlay.dbc record.
constexpr int32_t NUM_WORLD_MAP_OVERLAY_AREAS = 4;

class WorldMapOverlayRec {
    public:
    int32_t m_id;
    int32_t m_mapAreaID;
    int32_t m_areaID [NUM_WORLD_MAP_OVERLAY_AREAS];
    int32_t m_mapPointX;
    int32_t m_mapPointY;
    const char* m_textureName;
    int32_t m_textureWidth;
    int32_t m_textureHeight;
    int32_t m_offsetX;
    int32_t m_offsetY;
    int32_t m_hitRectTop;
    int32_t m_hitRectLeft;
    int32_t m_hitRectBottom;
    int32_t m_hitRectRight;

    WorldMapOverlayRec();
    ~WorldMapOverlayRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 17;
    }

    static int32_t GetRowSize() {
        return 68;
    }

    static bool NeedIDAssigned() {
        return false;
    }

    int32_t GetID() const {
        return this->m_id;
    }

    void SetID(int32_t id) {
        STORM_ASSERT(0);
    }
};

#endif
