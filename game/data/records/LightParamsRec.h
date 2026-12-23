#ifndef WOW_SOURCE_DB_REC_LIGHTPARAMSREC_H
#define WOW_SOURCE_DB_REC_LIGHTPARAMSREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

// LightParams.dbc record IDs the client selects directly. The table has no name
// column; the name is inferred from its use for ghosts at character select.
enum LIGHT_PARAMS_ID : int32_t {
    LIGHT_PARAMS_ID_GHOST = 3,
};

class LightParamsRec {
    public:
    int32_t m_id;
    int32_t m_highlightSky;
    int32_t m_lightSkyboxID;
    int32_t m_cloudTypeID;
    float m_glow;
    float m_waterShallowAlpha;
    float m_waterDeepAlpha;
    float m_oceanShallowAlpha;
    float m_oceanDeepAlpha;

    LightParamsRec();
    ~LightParamsRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 9;
    }

    static int32_t GetRowSize() {
        return 36;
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
