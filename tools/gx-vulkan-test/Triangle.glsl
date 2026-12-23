// The programs of GxVulkanTest, compiled by hand into TriangleSpirv.h:
//   for s in vertex fragment compute; do glslc --target-env=vulkan1.3 -O -fshader-stage=$s -DSTAGE_$s -mfmt=num -o - Triangle.glsl; done
#version 460
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_scalar_block_layout : require
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_samplerless_texture_functions : require

layout(buffer_reference, scalar) buffer Registers {
    vec4 c[4];
};

layout(push_constant, scalar) uniform Push {
    Registers vertexRegisters;
    Registers pixelRegisters;
    uint stages[16];
    uint fixedState[12];
} push;

#ifdef STAGE_vertex
layout(location = 0) in vec3 position;
// The draw gives neither of these: both read zeros.
layout(location = 4) in vec4 color;
layout(location = 2) in uvec4 indices;
layout(location = 0) out vec4 outColor;

void main() {
    gl_Position = vec4(position + push.vertexRegisters.c[0].xyz, 1.0);
    outColor = push.vertexRegisters.c[1] + color + vec4(indices);
}
#endif

#ifdef STAGE_fragment
layout(set = 0, binding = 0) uniform texture2D images[];
layout(set = 0, binding = 1) uniform sampler samplers[];
layout(constant_id = 0) const uint HALVE = 0;
layout(location = 0) in vec4 color;
layout(location = 0) out vec4 result;

void main() {
    uint stage = push.stages[0];
    vec4 texel = texture(nonuniformEXT(sampler2D(images[stage & 0xFFFF], samplers[stage >> 16])), vec2(0.5));
    result = texel * color * push.pixelRegisters.c[0] * (HALVE != 0 ? 0.5 : 1.0);
}
#endif

#ifdef STAGE_compute
layout(local_size_x = 1) in;

void main() {
    push.vertexRegisters.c[0] = vec4(1.0, 2.0, 3.0, 4.0);
}
#endif
