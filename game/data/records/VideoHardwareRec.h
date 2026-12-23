#ifndef WOW_SOURCE_DB_REC_VIDEOHARDWAREREC_H
#define WOW_SOURCE_DB_REC_VIDEOHARDWAREREC_H

#include <cstddef>
#include <cstdint>
#include "engine/storm/storm.h"

class SFileImpl;

class VideoHardwareRec {
    public:
    int32_t m_id;
    int32_t m_vendorID;
    int32_t m_deviceID;
    int32_t m_farclipIdx;
    int32_t m_terrainLODDistIdx;
    int32_t m_terrainShadowLOD;
    int32_t m_detailDoodadDensityIdx;
    int32_t m_detailDoodadAlpha;
    int32_t m_animatingDoodadIdx;
    int32_t m_trilinear;
    int32_t m_numLights;
    int32_t m_specularity;
    int32_t m_waterLODIdx;
    int32_t m_particleDensityIdx;
    int32_t m_unitDrawDistIdx;
    int32_t m_smallCullDistIdx;
    int32_t m_resolutionIdx;
    int32_t m_baseMipLevel;
    const char* m_oglOverrides;
    const char* m_d3DOverrides;
    int32_t m_fixLag;
    int32_t m_multisample;
    int32_t m_atlasdisable;

    VideoHardwareRec();
    ~VideoHardwareRec();
    static const char* GetFilename();
    bool Read(SFileImpl* file, const char* stringBuffer);

    static int32_t GetNumColumns() {
        return 23;
    }

    static int32_t GetRowSize() {
        return 92;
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
