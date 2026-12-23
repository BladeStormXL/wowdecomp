#include "engine/models/M2LightRecords.h"
#include <algorithm>
#include "engine/graphics/shader-effects/CShaderEffect.h"
#include "engine/models/M2Light.h"

static void Set(GxVk::float3& target, const C3Vector& value) {
    target[0] = value.x;
    target[1] = value.y;
    target[2] = value.z;
}

/// The fog's colour reaches the programs of the game on 8 bits.
/// What is not a number is 0.
static float RoundToByte(float value) {
    return value > 0.0f ? static_cast<float>(static_cast<uint8_t>(std::min(value, 1.0f) * 255.0f + 0.5f)) / 255.0f : 0.0f;
}

M2LightRecord MakeLightRecord(const CM2Lighting& lighting) {
    M2LightRecord record;
    GxVk::LightGpu& light = record.light;
    C3Vector direction = lighting.m_sunDir;
    direction.NormalizeSafe();
    Set(light.sunDirection, direction);
    Set(light.sunColor, C3Vector(std::min(lighting.m_sunDiffuse.x, 1.0f), std::min(lighting.m_sunDiffuse.y, 1.0f), std::min(lighting.m_sunDiffuse.z, 1.0f)));

    Set(light.ambient, lighting.m_sunAmbient);

    for (GxVk::float4& ambient : light.ambientBelow) {
        ambient[0] = lighting.m_sunAmbient.x;
        ambient[1] = lighting.m_sunAmbient.y;
        ambient[2] = lighting.m_sunAmbient.z;
    }

    const bool fog = lighting.m_fogScale > 0.0f;
    const float range = lighting.m_fogEnd - lighting.m_fogStart;
    Set(light.fogColor, C3Vector(RoundToByte(lighting.m_fogColor.x), RoundToByte(lighting.m_fogColor.y), RoundToByte(lighting.m_fogColor.z)));
    light.fogDensity = fog ? lighting.m_fogDensity : 1.0f;
    light.fogScale = fog ? -CShaderEffect::s_fogMul / range : 0.0f;
    light.fogOffset = fog ? lighting.m_fogEnd / range : 1.0f;

    for (uint32_t i = 0; i < lighting.m_lightCount; i++) {
        const CM2Light& from = *lighting.m_lights[i];

        // The programs of the game get black for any other kind.
        if (from.m_type == M2LIGHT_POINT) {
            GxVk::LocalLightGpu& local = record.locals[record.localCount++];
            Set(local.position, from.m_viewPos);
            Set(local.color, from.m_dirColor);
            Set(local.attenuation, C3Vector(from.m_constantAttenuation, from.m_linearAttenuation, from.m_quadraticAttenuation));
        }
    }

    return record;
}
