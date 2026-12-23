#ifndef ENGINE_SOURCE_GX_CGXLIGHT_H
#define ENGINE_SOURCE_GX_CGXLIGHT_H

#include <cstddef>
#include <cstdint>
#include <windows.h>
#include "engine/math/C3Vector.h"
#include "engine/math/c4vector.h"

class CGxLight {
    public:
    // The vector is a position for omni lights and a direction otherwise.
    enum FLAGS : uint32_t {
        F_ENABLED = 0x1,
        F_OMNI = 0x2,
        F_STATE_MASK = 0x3,
    };

    uint32_t m_flags;
    C3Vector m_dir;
    C3Vector m_ambientColor;
    C3Vector m_dirColor;
    C3Vector m_specularColor;
    float m_constantAttenuation;
    float m_linearAttenuation;
    float m_quadraticAttenuation;

    CGxLight();
};

class CGxApiLight {
    public:
    // The same bits mark changed fields and select which fields can be submitted.
    enum FIELD_MASK : uint16_t {
        FIELD_ENABLE = 0x01,
        FIELD_DIRECTION_OR_POSITION = 0x02,
        FIELD_AMBIENT = 0x04,
        FIELD_DIFFUSE = 0x08,
        FIELD_SPECULAR = 0x10,
        FIELD_CONSTANT_ATTENUATION = 0x20,
        FIELD_LINEAR_ATTENUATION = 0x40,
        FIELD_QUADRATIC_ATTENUATION = 0x80,
        FIELD_ATTENUATION = 0xE0,
        FIELD_ALL = 0xFF,
    };

    C4Vector m_dir;
    C3Vector m_ambColor;
    C3Vector m_dirColor;
    C3Vector m_specColor;
    float m_constantAttenuation;
    float m_linearAttenuation;
    float m_quadraticAttenuation;
    BOOL m_enable;
    uint16_t m_flags;
    uint16_t m_updateMask; // Applicable fields; attenuation is positional-light only.

    CGxApiLight();
    CGxApiLight& operator=(const CGxLight& light);
};

#endif
