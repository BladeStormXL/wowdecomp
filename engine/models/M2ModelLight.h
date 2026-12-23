#ifndef ENGINE_SOURCE_MODEL2_M2MODELLIGHT_H
#define ENGINE_SOURCE_MODEL2_M2MODELLIGHT_H

#include <cstddef>
#include <cstdint>
#include "engine/models/M2Light.h"
#include "engine/models/M2Model.h"
#include "engine/math/C3Vector.h"

class C3Vector;

class M2ModelLight {
    public:
    M2ModelTrack<C3Vector> m_ambientColorTrack;
    M2ModelTrack<float> m_ambientIntensityTrack;
    M2ModelTrack<C3Vector> m_diffuseColorTrack;
    M2ModelTrack<float> m_diffuseIntensityTrack;
    M2ModelTrack<float> m_attenuationStartTrack;
    M2ModelTrack<float> m_attenuationEndTrack;
    M2ModelTrack<uint8_t> m_visibilityTrack;
    uint32_t m_enabled;
    CM2Light m_light;

    M2ModelLight();
};

#endif
