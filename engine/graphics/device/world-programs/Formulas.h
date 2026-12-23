#pragma once

// What our programs compute, by number. Read by C++ and by HLSL.

// The surface of a building with one texture:
//
//   colour = texture * light * 2, in the fog of the setting. The light comes from LightGpu::rule, for each vertex.
//   alpha  = texture * vertex colour; below MaterialGpu::alphaTest nothing is drawn.
//
//   MaterialGpu::textures[0]     the texture
//   InstanceGpu::parameters      a row: the light the surface gives by itself, added to the one it receives; 0 for none
#define GXVK_FORMULA_BUILDING_DIFFUSE 0

// Particles (Particle.hlsl), without a vertex format: the program makes their quads from a ParticleEmitterGpu.
//
//   colour = texture * what the style says at the age of the particle, * light if they are lit, in their fog.
//   alpha  = texture * what the style says; below ParticleEmitterGpu::alphaTest nothing is drawn.
#define GXVK_FORMULA_PARTICLES 1
#define GXVK_FORMULAS 2

// LightGpu::rule. The light is half of what it is on screen, so that it can brighten.
#define GXVK_LIGHT_NONE 0 // the vertex colour alone
#define GXVK_LIGHT_TINTED 1 // what the sun, the ambient and the local lights give, times the vertex colour
#define GXVK_LIGHT_ADDED 2 // half of it, added to the vertex colour: that one is a light too, made in advance

// The specialization constants.
#define GXVK_WORLD_CONSTANT_FORMULA 0
#define GXVK_WORLD_CONSTANT_INPUTS 1 // the inputs the vertex format has (GXVK_INPUT_*), a bit each
#define GXVK_WORLD_CONSTANTS 2
