#ifndef WOW_SOURCE_DB_REC_TERRAINTYPEREC_H
#define WOW_SOURCE_DB_REC_TERRAINTYPEREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

// TerrainType.dbc flags tested by the client.
enum TERRAIN_TYPE_FLAGS : int32_t {
    TERRAIN_TYPE_FLAG_NONE = 0x0,
    // CMap::NewFootprint only places footprints on terrain types with this flag.
    TERRAIN_TYPE_FLAG_FOOTPRINTS = 0x1,
};

class TerrainTypeRec {
    public:
    int32_t m_TerrainID;
    const char* m_TerrainDesc;
    int32_t m_FootstepSprayRun;
    int32_t m_FootstepSprayWalk;
    int32_t m_SoundID;
    int32_t m_flags; // TERRAIN_TYPE_FLAGS
    int32_t m_generatedID;

    TerrainTypeRec();
    ~TerrainTypeRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 6;
    }

    static int32_t GetRowSize() {
        return 24;
    }

    static bool NeedIDAssigned() {
        return true;
    }

    int32_t GetID() const {
        return this->m_generatedID;
    }

    void SetID(int32_t id) {
        this->m_generatedID = id;
    }
};

#endif
