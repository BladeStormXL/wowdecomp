// The light a surface of the world receives, and its fog. After Tables.hlsli.

float3 SafeNormalize(float3 value) {
    const float squared = dot(value, value);
    return squared > 0.0 ? value * rsqrt(squared) : value;
}

/// What is left of a colour in the fog, 1 for all of it.
/// @param depth  the distance along the view
float FogFactor(LightGpu light, float depth) {
    // Never 0: pow(0, 0) has no value.
    const float linearFactor = max(depth * light.fogScale + light.fogOffset, 1e-30);
    return min(pow(linearFactor, light.fogDensity), 1.0);
}

/// The local lights are points: none of the light settings has a spot yet.
float3 LocalLightReceived(LocalLightGpu light, float3 position, float3 normal) {
    const float3 toLight = light.position - position;
    const float squared = dot(toLight, toLight);
    const float distance = sqrt(squared);
    const float attenuation = light.attenuation.x + light.attenuation.y * distance + light.attenuation.z * squared;
    return light.color * (max(dot(toLight, normal), 0.0) / max(distance * attenuation, 1e-6));
}

/// The sun, the ambient light and the local lights on one point, 1 at most.
float3 LightReceived(LightGpu light, float3 position, float3 normal) {
    float3 sum = light.ambient[0].rgb + saturate(dot(-light.sunDirection, normal)) * light.sunColor;

    for (uint i = 0; i < light.localCount; i++) {
        sum += LocalLightReceived(GetLocalLight(light.firstLocal + i), position, normal);
    }

    return saturate(sum);
}
