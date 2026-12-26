// Shows a picture of the screen at the place each pixel finds for itself from the clip space, as the programs of the water do (WaterPlaces.cpp).
struct ReadFromClip {
    /// From the clip space to the picture: x and y scale, z and w move.
    float4 toPicture;
    uint image;
    uint sampler;
};

[[vk::push_constant]] ReadFromClip g_push;
[[vk::binding(0, 0)]] Texture2D g_images[];
[[vk::binding(1, 0)]] SamplerState g_samplers[];

struct Varyings {
    float4 position : SV_Position;
    [[vk::location(0)]] float4 clip : CLIP;
};

/// A triangle larger than the target, not flat, so that the place is divided again in the pixel.
Varyings ReadFromClipVs(uint vertex : SV_VertexID) {
    const float away = 1.0 + float(vertex);
    Varyings output;
    output.clip = float4(vertex == 1 ? 3.5 : -1.5, vertex == 2 ? 3.5 : -1.5, 0.5, 1.0) * away;
    output.position = output.clip;
    return output;
}

float4 ReadFromClipPs(Varyings input) : SV_Target {
    const float2 at = input.clip.xy / input.clip.w * g_push.toPicture.xy + g_push.toPicture.zw;
    return g_images[g_push.image].SampleLevel(g_samplers[g_push.sampler], at, 0.0);
}
