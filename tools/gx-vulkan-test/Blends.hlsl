// Layers over the whole target, each with a colour of its own for every pixel. Half of them hide what is below as their alpha
// says, the others add to it.

/// In what an instance is numbered by: the layer, and whether it adds.
static const uint ADDS = 0x10000;

struct Varyings {
    float4 position : SV_Position;
    [[vk::location(0)]] nointerpolation uint instance : INSTANCE;
};

Varyings LayerVs(uint vertex : SV_VertexID, uint instance : SV_InstanceID) {
    Varyings output;
    output.position = float4(vertex == 1 ? 3.0 : -1.0, vertex == 2 ? 3.0 : -1.0, 0.5, 1.0);
    output.instance = instance;
    return output;
}

uint Mix(uint value) {
    value = (value ^ (value >> 16)) * 0x7FEB352Du;
    value = (value ^ (value >> 15)) * 0x846CA68Bu;
    return value ^ (value >> 16);
}

/// Any value between two of the 8 bits of the target too. A layer that adds is dark, or white would be all that is left.
float4 GetColor(Varyings input) {
    uint seed = Mix(uint(input.position.x) | uint(input.position.y) << 12 | (input.instance & 0xFF) << 24);
    float4 color;

    for (uint i = 0; i < 4; i++) {
        seed = Mix(seed + 0x9E3779B9u);
        color[i] = float(seed >> 8) / float(0xFFFFFF);
    }

    return (input.instance & ADDS) != 0 ? color * float4(0.1, 0.1, 0.1, 1.0) : color;
}

float4 LayerPs(Varyings input) : SV_Target {
    return GetColor(input);
}

struct Both {
    [[vk::location(0), vk::index(0)]] float4 color : SV_Target0;
    /// What is taken from what is below.
    [[vk::location(0), vk::index(1)]] float4 hidden : SV_Target1;
};

Both LayerJoinedPs(Varyings input) {
    Both output;
    output.color = GetColor(input);
    const float hidden = (input.instance & ADDS) != 0 ? 0.0 : output.color.a;
    output.hidden = float4(hidden, hidden, hidden, hidden);
    return output;
}
