#ifndef WOW_SOURCE_DB_REC_LIGHTREC_H
#define WOW_SOURCE_DB_REC_LIGHTREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"
#include "engine/math/CRange.h"

class SFileImpl;

// Inferred name: LightParams entries of a Light.dbc record.
constexpr int32_t NUM_LIGHT_PARAMS = 8;

// Light.dbc record IDs the client selects directly. The table has no name
// column; record 1 is the continent 0 light at the origin, used as the fallback
// when no default light is found (inferred name).
enum LIGHT_ID : int32_t {
    LIGHT_ID_DEFAULT = 1,
};

class LightRec {
    public:
    int32_t m_id;
    int32_t m_continentID;
    float m_gameCoords [3];
    CRange m_gameFalloff;
    int32_t m_lightParamsID [NUM_LIGHT_PARAMS];

    LightRec();
    ~LightRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 15;
    }

    static int32_t GetRowSize() {
        return 60;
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
