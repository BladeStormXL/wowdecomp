// Shows the first channel of a picture of the screen, by the number of its slot (Grass.cpp). Drawn with LayerVs of Blends.hlsl.
[[vk::binding(0, 0)]] Texture2D g_images[];

/// @return 1 for 128 yards
float4 ReadDepthPs(float4 position : SV_Position, [[vk::location(0)]] nointerpolation uint slot : INSTANCE) : SV_Target {
    return float4(g_images[slot].Load(int3(position.xy, 0)).r / 128.0, 0.0, 0.0, 1.0);
}
